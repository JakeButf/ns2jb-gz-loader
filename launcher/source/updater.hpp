// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch.h>
#include <cstddef>
#include <cstdint>

namespace updater {
struct Artifact {
    u64 size = 0;
    u8 sha256[32] = {};
};
struct Manifest {
    u64 version = 0;
    Artifact module, patch_100, patch_111, launcher;
};

// Network and filesystem errors are shown as short, stable messages. A check
// never changes local files; install is called only after a fresh prompt.
bool check(Manifest& manifest, const char*& error);
bool install(Service* hen, const Manifest& manifest, const char*& error);
bool newer(Service* hen, const Manifest& manifest);
} // namespace updater
