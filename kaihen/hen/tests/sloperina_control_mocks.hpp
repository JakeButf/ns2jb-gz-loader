// Test-only OS declarations and deterministic external results.
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iostream>
#include <optional>
#include <vector>
extern "C" {
#include <switch/services/fs.h>
// AArch64's unsigned long is 64-bit; MinGW's is 32-bit. Preserve the SDK's
// intended 64-bit button constants for this host ABI.
#undef BITL
#define BITL(n) (1ULL << (n))
#include <switch/services/hid.h>
#include <switch/services/pm.h>
#include <switch/services/ncm_types.h>
#include <switch/crypto/sha256.h>
}
#include "../../common/code_mount_request.hpp"
namespace host {
inline constexpr Result IoError = MAKERESULT(Module_Libnx, LibnxError_IoError);
inline constexpr Result NoProcess = MAKERESULT(15,1);
struct State {
    u64 now = 1, buttons = 0, sample = 1;
    Result park_result = 0, pending_result = 0, begin_result = 0, poll_result = 0;
    Result restore_result = 0, exchange_result = 0, snapshot_result = 0, added_result = 0;
    Result program_result = NoProcess, application_result = NoProcess, pid_result = NoProcess;
    Result original_result = 0;
    unsigned original_hash_mismatch = 0;
    u64 program = 0, pid = 888;
    bool ready = true, complete = true, parked = false, in_flight = false;
    bool retain_code = false;
    unsigned restores = 0, polls = 0, exchanges = 0, closes = 0, opens = 0;
    unsigned writes = 0, original_reads = 0, snapshots = 0;
    std::vector<u8> update_bytes;
    Result update_result = 0;
    bool update_short_read = false;
    unsigned update_reads = 0;
    std::array<u8, ounce::LoaderRequestSize> request = {};
} inline state;
inline u64 tick() { return state.now; }
inline u64 ticks(u64 ns) { return ns; }
inline Result inspect() { ++state.original_reads; assert(!state.parked); return state.original_result; }
inline void create(Service* service, Handle handle) { *service = {}; service->session = handle; }
}
#define armGetSystemTick host::tick
#define armNsToTicks host::ticks
#undef serviceDispatchIn
#define serviceDispatchIn(...) host::inspect()
#define serviceCreate host::create
