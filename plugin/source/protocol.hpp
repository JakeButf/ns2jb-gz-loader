// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch/types.h>

namespace sloperina_plugin {
constexpr u32 Magic = 0x31504c53; // SLP1
constexpr u32 Version = 1;
enum Command : u32 { Status = 0, Prepare = 1, Cancel = 2 };
enum State : u32 { Idle = 0, Armed = 1, Failed = 2 };
struct Reply {
    u32 magic;
    u32 version;
    u32 state;
    Result result;
    u64 processed;
    u64 total;
};
static_assert(sizeof(Reply) == 32);
} // namespace sloperina_plugin
