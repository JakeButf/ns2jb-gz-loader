// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstring>
#include "sloperina_package.hpp"

namespace sloperina {
inline constexpr char UpdatePath[] = "/kaihen/sloperina-test/current.bin";
inline constexpr size_t UpdatePathCapacity = 112;
// Little endian, fixed length. The PC publishes this only after verifying the
// immutable archive. No filesystem path, code address or game policy is accepted.
struct UpdateDescriptor {
    char magic[8]; // "SLPUPD1\0"
    u32 version;
    u32 size;
    u64 module_size;
    u8 module_sha256[32];
    u8 package_sha256[32];
    u8 main_build_id[32];
    u8 reserved[40];
};
static_assert(sizeof(UpdateDescriptor) == 160);

inline bool updateNonzero(const u8* p, size_t n) {
    u8 any = 0;
    for (size_t i = 0; i < n; ++i) any |= p[i];
    return any != 0;
}

inline bool selectUpdate(const UpdateDescriptor& update, const CandidateManifest& pinned,
                         CandidateManifest& selected, char (&path)[UpdatePathCapacity]) {
    if (std::memcmp(update.magic, "SLPUPD1", 8) || update.version != 1 ||
        update.size != sizeof(update) || update.module_size < 0x100 ||
        update.module_size > 16ull * 1024 * 1024 ||
        !updateNonzero(update.module_sha256, 32) || !updateNonzero(update.package_sha256, 32) ||
        std::memcmp(update.main_build_id, pinned.main_build_id, 32) ||
        updateNonzero(update.reserved, sizeof(update.reserved))) return false;
    constexpr char prefix[] = "@Sdcard:/kaihen/sloperina-test/";
    constexpr char digits[] = "0123456789abcdef";
    static_assert(sizeof(prefix) - 1 + 64 + sizeof(".nsp") <= UpdatePathCapacity);
    std::memcpy(path, prefix, sizeof(prefix) - 1);
    size_t at = sizeof(prefix) - 1;
    for (u8 byte : update.package_sha256) {
        path[at++] = digits[byte >> 4]; path[at++] = digits[byte & 15];
    }
    std::memcpy(path + at, ".nsp", sizeof(".nsp"));
    selected = pinned;
    selected.package_path = path;
    selected.files[5].size = update.module_size;
    std::memcpy(selected.files[5].sha256, update.module_sha256, 32);
    return true;
}
} // namespace sloperina
