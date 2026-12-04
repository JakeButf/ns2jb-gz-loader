// SPDX-License-Identifier: GPL-2.0-only
#include <cassert>
#include <initializer_list>
#include "../source/ui_policy.hpp"
using namespace test_ui;

int main() {
    SloperinaTestStatus status = {SloperinaTestMagic, SloperinaTestVersion,
        SloperinaTest_Idle, 0, 1, 42, 0, 100, ProgramId, 0, 0};
    const auto action = [&](uint32_t down, bool uncertain = false, uint64_t pid = 42) {
        return chooseAction(&status, down, pid, uncertain, 1000, 900);
    };
    assert(validStatus(status));
    assert(action(0) == Action::None);
    assert(action(A) == Action::Prepare);
    status.state = SloperinaTest_Ready;
    assert(action(0) == Action::None); // HEN arms after verification.
    assert(action(A) == Action::None);
    assert(action(A, false, 99) == Action::None);
    assert(action(A | B) == Action::Cancel); // Cancellation wins.
    assert(action(A, true) == Action::None);
    assert(action(Plus, true) == Action::None);
    assert(chooseAction(&status, A, 42, false, FreshStatusNs + 901, 900) == Action::None);
    assert(chooseAction(&status, A, 42, false, 899, 900) == Action::None);
    for (uint32_t state : {SloperinaTest_Preparing, SloperinaTest_Armed}) {
        status.state = state;
        assert(action(A) == Action::None);
        assert(action(B) == Action::Cancel);
        assert(action(B, false, 99) == (state == SloperinaTest_Armed ? Action::Cancel : Action::None));
    }
    for (uint32_t state : {SloperinaTest_Launching, SloperinaTest_Running,
                          SloperinaTest_RecoveryRequired}) {
        status.state = state;
        assert(action(A | B | Plus) == Action::None);
    }
    status.state = SloperinaTest_Ready;
    status.magic ^= 1;
    assert(!validStatus(status)); assert(action(A) == Action::None);
    status.magic ^= 1;
    status.program_id ^= 1;
    assert(!validStatus(status)); assert(action(A) == Action::None);
    status.program_id ^= 1;
    status.processed = 101;
    assert(!validStatus(status)); assert(action(A) == Action::None);
    assert(chooseAction(nullptr, Plus, 42, false, 0, 0) == Action::Exit);
    assert(chooseAction(nullptr, Plus, 42, true, 0, 0) == Action::None);
    assert(chooseAction(nullptr, A, 42, false, 0, 0) == Action::None);
}
