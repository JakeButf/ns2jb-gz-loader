// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>

// Private, fixed-purpose test protocol. It accepts no paths, code or addresses.
enum {
    SloperinaTestMagic = 0x534c5031,
    SloperinaTestVersion = 1,
    SloperinaTestCommand_Status = 0x534c0001,
    SloperinaTestCommand_Prepare = 0x534c0002,
    SloperinaTestCommand_Arm = 0x534c0003,
    SloperinaTestCommand_Cancel = 0x534c0004,
};
enum SloperinaTestState {
    SloperinaTest_Idle = 0,
    SloperinaTest_Preparing = 1,
    SloperinaTest_Ready = 2,
    SloperinaTest_Armed = 3,
    SloperinaTest_Launching = 4,
    SloperinaTest_Running = 5,
    SloperinaTest_Completed = 6,
    SloperinaTest_Failed = 7,
    SloperinaTest_RecoveryRequired = 8,
};
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint64_t generation;
} SloperinaTestRequest;
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t state;
    uint32_t result;
    uint64_t generation;
    uint64_t owner_pid;
    uint64_t processed;
    uint64_t total;
    uint64_t program_id;
    uint32_t file_index;
    uint32_t game_phase;
} SloperinaTestStatus;
#if defined(__cplusplus)
static_assert(sizeof(SloperinaTestRequest) == 16);
static_assert(sizeof(SloperinaTestStatus) == 64);
#endif
