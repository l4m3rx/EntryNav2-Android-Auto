// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The menu's boxes kept as files by hmiapp/app_guards.cpp: "Guidance on the cluster" (kombi-off, there only while the
// box is unticked, the file the service reads) and, the other way round, "Start automatically" (autostart, there while
// ticked). The files live in /var/local/data/AA on the car: here the file calls are wrapped (--wrap) and sent to a
// temporary folder instead.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../hmiapp/app_guards.hpp"
#include "../hmiapp/service_state.hpp"
#include "../platform/service_contract.hpp"
#include "kombi_test_util.hpp"

namespace {

std::string g_dir;  // stands for /var/local/data/AA

std::string mapped(const char* path) {
    const std::string prefix = std::string(evo::contract::kDataDir) + "/";
    if (strncmp(path, prefix.c_str(), prefix.size()) == 0) {
        return g_dir + "/" + (path + prefix.size());
    }
    return path;
}

}  // namespace

extern "C" {
int __real_stat(const char* path, struct stat* st);
int __real_open(const char* path, int flags, ...);
int __real_unlink(const char* path);

int __wrap_stat(const char* path, struct stat* st) {
    const std::string p = mapped(path);
    return __real_stat(p.c_str(), st);
}
int __wrap_open(const char* path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = static_cast<mode_t>(va_arg(ap, int));
        va_end(ap);
    }
    const std::string p = mapped(path);
    return __real_open(p.c_str(), flags, mode);
}
int __wrap_unlink(const char* path) {
    const std::string p = mapped(path);
    return __real_unlink(p.c_str());
}
}

// The app's log and the service's start, which the boxes don't use.
namespace evo {
namespace app {
void alog(const char*, ...) {}
void launchService() {}
ServiceState readServiceState() {
    return ServiceState();
}
}  // namespace app
}  // namespace evo

namespace {

using evo::app::autostartOn;
using evo::app::clusterGuidanceOn;
using evo::app::toggleAutostart;
using evo::app::toggleClusterGuidance;

bool there(const char* name) {
    struct stat st;
    return stat((g_dir + "/" + name).c_str(), &st) == 0;
}

std::string contents(const char* name) {
    char text[32] = "";
    FILE* f = fopen((g_dir + "/" + name).c_str(), "r");
    CHECK(f);
    const size_t n = fread(text, 1, sizeof(text), f);
    fclose(f);
    return std::string(text, n);
}

void touch(const char* name) {
    FILE* f = fopen((g_dir + "/" + name).c_str(), "w");
    CHECK(f);
    fclose(f);
}

}  // namespace

int main() {
    char dir[] = "/tmp/app-guardsXXXXXX";
    CHECK(mkdtemp(dir));
    g_dir = dir;
    CHECK(mapped(evo::contract::kKombiOff) == g_dir + "/kombi-off");  // the file the service reads

    // Ticked by default: no file.
    CHECK(clusterGuidanceOn() && !there("kombi-off"));
    // Unticked: the file is written, empty as `touch` leaves it, and is still there when read again (the next start of
    // iDrive). Ticked: removed.
    toggleClusterGuidance();
    CHECK(!clusterGuidanceOn() && there("kombi-off") && contents("kombi-off").empty());
    toggleClusterGuidance();
    CHECK(clusterGuidanceOn() && !there("kombi-off"));
    // The file made over SSH is the same switch: the box shows it unticked, and ticking it removes the file.
    touch("kombi-off");
    CHECK(!clusterGuidanceOn());
    toggleClusterGuidance();
    CHECK(clusterGuidanceOn() && !there("kombi-off"));

    // Neither box touches the other's file.
    CHECK(!autostartOn());
    toggleAutostart();
    CHECK(autostartOn() && there("autostart") && clusterGuidanceOn());
    toggleClusterGuidance();
    CHECK(!clusterGuidanceOn() && autostartOn());
    toggleAutostart();
    CHECK(!autostartOn() && !there("autostart") && !clusterGuidanceOn());

    unlink((g_dir + "/kombi-off").c_str());
    rmdir(dir);
    puts(
        "PASS app guards: guidance on the cluster on by default, kombi-off written when unticked and removed when "
        "ticked, whoever made it; start automatically the other way round");
    return 0;
}
