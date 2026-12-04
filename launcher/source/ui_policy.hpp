// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>
#include "../../kaihen/common/sloperina_test.h"

namespace test_ui {
constexpr uint64_t ProgramId = 0x0400486024dec000ull;
constexpr uint64_t FreshStatusNs = 1000000000ull;
enum Buttons : uint32_t { A = 1, B = 2, Plus = 4 };
enum class Action { None, Prepare, Arm, Cancel, Exit };

inline bool validStatus(const SloperinaTestStatus& status) {
    return status.magic == SloperinaTestMagic &&
           status.version == SloperinaTestVersion &&
           status.program_id == ProgramId &&
           status.state <= SloperinaTest_RecoveryRequired &&
           status.processed <= status.total;
}

inline bool safeExit(const SloperinaTestStatus* status, bool uncertain) {
    return !uncertain && (!status || (status->state != SloperinaTest_Launching &&
           status->state != SloperinaTest_Running &&
           status->state != SloperinaTest_RecoveryRequired));
}

// down contains newly pressed buttons only, never the held-button mask.
inline Action chooseAction(const SloperinaTestStatus* status, uint32_t down,
                           uint64_t callerPid, bool uncertain,
                           uint64_t nowNs, uint64_t lastStatusNs) {
    if ((down & Plus) && safeExit(status, uncertain)) return Action::Exit;
    if (!status || !validStatus(*status) || uncertain || nowNs < lastStatusNs ||
        nowNs - lastStatusNs > FreshStatusNs) return Action::None;
    const bool owned = status->owner_pid == callerPid && callerPid != 0;
    if (down & B) {
        return owned && (status->state == SloperinaTest_Preparing ||
                        status->state == SloperinaTest_Ready ||
                        status->state == SloperinaTest_Armed)
                   ? Action::Cancel : Action::None;
    }
    if (!(down & A)) return Action::None;
    switch (status->state) {
    case SloperinaTest_Idle:
    case SloperinaTest_Completed:
    case SloperinaTest_Failed:
        return Action::Prepare;
    case SloperinaTest_Ready:
        return owned ? Action::Arm : Action::None;
    default:
        return Action::None;
    }
}
} // namespace test_ui
