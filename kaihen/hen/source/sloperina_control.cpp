// SPDX-License-Identifier: GPL-2.0-only
#include <cstdio>
#include <cstring>
#include "game_arm.hpp"
#include <switch/crypto/sha256.h>
#include <switch/arm/counter.h>
#include "sloperina_profile.hpp"
#include "sloperina_update.hpp"
#include "../../common/sd_writer.hpp"
#include "../../common/policy_package.hpp"

namespace {
constexpr Result BadTest = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result ExpiredTest = KERNELRESULT(TimedOut);
constexpr u64 PrepareTimeoutNs = 120000000000ull;
constexpr u64 ReadyTimeoutNs = 300000000000ull;
constexpr u64 ArmTimeoutNs = 60000000000ull;
constexpr char TestLog[] = "/kaihen/sloperina-test/last-status.txt";

bool expired(u64 since, u64 duration) {
    return since && armGetSystemTick() - since > armNsToTicks(duration);
}

Result readExact(FsFileSystem* filesystem, const char* name, void* bytes,
                 u64 length, u64 expected_size = 0) {
    FsFile file = {};
    Result rc = fsFsOpenFile(filesystem, name, FsOpenMode_Read, &file);
    if (R_FAILED(rc)) return rc;
    s64 size = 0;
    rc = fsFileGetSize(&file, &size);
    if (R_SUCCEEDED(rc) && (size < 0 || static_cast<u64>(size) < length ||
        (expected_size && static_cast<u64>(size) != expected_size))) rc = BadTest;
    u64 received = 0;
    if (R_SUCCEEDED(rc)) rc = fsFileRead(&file, 0, bytes, length, FsReadOption_None, &received);
    if (R_SUCCEEDED(rc) && received != length) rc = BadTest;
    fsFileClose(&file);
    return rc;
}

Result inspectOriginal(Handle root, u8 storage) {
    Service loader = {};
    serviceCreate(&loader, root);
    loader.own_handle = false;
    const struct { u8 attributes; u8 storage; u64 program; } request = {
        1, storage, sloperina::Profile.program_id
    };
    u8 code_info[0x1a4] = {};
    FsFileSystem filesystem = {};
    Result rc = serviceDispatchIn(&loader, 0, request,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
        .buffers = {{code_info, sizeof(code_info)}},
        .out_num_objects = 1, .out_objects = &filesystem.s);
    if (R_FAILED(rc)) return rc;
    u8 header[0x100] = {}, digest[SHA256_HASH_SIZE] = {};
    rc = readExact(&filesystem, "/main", header, sizeof(header));
    if (R_SUCCEEDED(rc)) {
        sha256CalculateHash(digest, header, sizeof(header));
        if (std::memcmp(header, "NSO0", 4) ||
            std::memcmp(header + 0x40, sloperina::Profile.main_build_id, 32) ||
            std::memcmp(digest, sloperina::Profile.original_main_header_sha256, sizeof(digest))) rc = BadTest;
    }
    u8 policy[SignedPolicy::Capacity] = {};
    if (R_SUCCEEDED(rc)) {
        if (sloperina::Profile.original_npdm_size > sizeof(policy)) rc = BadTest;
        else rc = readExact(&filesystem, "/main.npdm", policy,
                            sloperina::Profile.original_npdm_size, sloperina::Profile.original_npdm_size);
    }
    if (R_SUCCEEDED(rc)) {
        sha256CalculateHash(digest, policy, sloperina::Profile.original_npdm_size);
        if (std::memcmp(digest, sloperina::Profile.original_npdm_sha256, sizeof(digest))) rc = BadTest;
    }
    fsFsClose(&filesystem);
    return rc;
}
}

SloperinaTestStatus GameArm::testStatus() const {
    SloperinaTestStatus value = test_status_;
    value.program_id = sloperina::Profile.program_id;
    value.game_phase = status_.phase;
    return value;
}

bool GameArm::testRequest(u64 caller_pid, const SloperinaTestRequest& request) const {
    return caller_pid && request.magic == SloperinaTestMagic &&
           request.version == SloperinaTestVersion && request.generation == test_status_.generation;
}

void GameArm::testEvent(u32 state, Result result) {
    test_status_.state = state;
    test_status_.result = result;
    test_log_pending_ = true;
    trace_.write(GameTracePoint_TestState, result, state);
}

void GameArm::resetTestPackage() {
    // Call only before exchange or after confirmed process/CodeFS retirement.
    test_verifier_.reset();
    if (test_package_) test_package_->close();
    test_package_.reset();
    test_storage_mask_ = 0;
    test_selected_ = false;
    test_exchange_attempted_ = false;
    test_exchange_succeeded_ = false;
    test_drop_after_restore_ = false;
}

void GameArm::failTest(Result result, bool uncertain) {
    testEvent(uncertain ? SloperinaTest_RecoveryRequired : SloperinaTest_Failed, result);
    if (!uncertain && !test_selected_ && !test_exchange_attempted_) resetTestPackage();
}

Result GameArm::verifyTestOriginal(u32& storage_mask) {
    // This function must never be called with Loader parked.
    if (state_ != State::WaitExit && state_ != State::WaitForInput) return BadTest;
    storage_mask = 0;
    Result last = BadTest;
    for (u8 storage : {u8(NcmStorageId_BuiltInUser), u8(NcmStorageId_SdCard), u8(NcmStorageId_GameCard)}) {
        const Result rc = inspectOriginal(loader_root_, storage);
        if (R_SUCCEEDED(rc)) storage_mask |= 1u << storage;
        else last = rc;
    }
    return storage_mask ? 0 : last;
}

Result GameArm::prepareTest(u64 caller_pid, const SloperinaTestRequest& request) {
    if (!testRequest(caller_pid, request) || !started_ || !memory_ || state_ != State::WaitExit ||
        caller_pid != status_.process_id || test_selected_ || test_exchange_attempted_ ||
        test_status_.state == SloperinaTest_Preparing || test_status_.state == SloperinaTest_Armed ||
        test_status_.state == SloperinaTest_RecoveryRequired) return BadTest;
    resetTestPackage();
    test_status_.generation++;
    test_status_.owner_pid = caller_pid;
    test_status_.processed = 0;
    test_status_.total = 0;
    test_status_.file_index = 0;
    test_ready_tick_ = armGetSystemTick();
    testEvent(SloperinaTest_Preparing);
    Result rc = verifyTestOriginal(test_storage_mask_);
    if (R_SUCCEEDED(rc)) {
        // Read anew for each preparation, before mounting or parking Loader.
        // Missing, truncated or malformed descriptors fail closed; never
        // silently launch an old build when the user requested an update.
        SdReader reader;
        u64 size = 0, received = 0;
        sloperina::UpdateDescriptor update = {};
        rc = reader.begin(filesystem_root_, sloperina::UpdatePath, &size);
        if (R_SUCCEEDED(rc) && size != sizeof(update)) rc = BadTest;
        if (R_SUCCEEDED(rc)) rc = reader.read(&update, sizeof(update), &received);
        if (R_SUCCEEDED(rc) && (received != sizeof(update) ||
            !sloperina::selectUpdate(update, sloperina::Profile, test_profile_, test_package_path_))) rc = BadTest;
    }
    if (R_SUCCEEDED(rc)) {
        test_mount_ = mount_config_;
        test_mount_.title = sloperina::Profile.program_id;
        test_package_.emplace(*memory_, filesystem_root_);
        rc = test_package_->open(test_profile_.package_path, test_mount_);
    }
    if (R_SUCCEEDED(rc)) rc = test_verifier_.start(test_package_->filesystem(), test_profile_);
    if (R_FAILED(rc)) failTest(rc);
    return rc;
}

Result GameArm::armTest(u64 caller_pid, const SloperinaTestRequest& request) {
    if (!testRequest(caller_pid, request) || state_ != State::WaitExit ||
        caller_pid != status_.process_id || caller_pid != test_status_.owner_pid ||
        test_status_.state != SloperinaTest_Ready || !test_package_ ||
        expired(test_ready_tick_, ReadyTimeoutNs)) return BadTest;
    const Result rc = verifyTestOriginal(test_storage_mask_);
    if (R_FAILED(rc)) { failTest(rc); return rc; }
    test_arm_tick_ = armGetSystemTick();
    test_chord_released_ = false;
    testEvent(SloperinaTest_Armed);
    return 0;
}

Result GameArm::cancelTest(u64 caller_pid, const SloperinaTestRequest& request) {
    if (!testRequest(caller_pid, request) || caller_pid != test_status_.owner_pid ||
        test_selected_ || test_exchange_attempted_ || state_ != State::WaitExit ||
        (test_status_.state != SloperinaTest_Preparing && test_status_.state != SloperinaTest_Ready &&
         test_status_.state != SloperinaTest_Armed)) return BadTest;
    resetTestPackage();
    testEvent(SloperinaTest_Idle);
    return 0;
}

void GameArm::stepTest() {
    if (test_status_.state == SloperinaTest_Preparing) {
        if (state_ != State::WaitExit || !processExists(test_status_.owner_pid) || expired(test_ready_tick_, PrepareTimeoutNs)) {
            failTest(ExpiredTest); return;
        }
        const auto progress = test_verifier_.step();
        test_status_.processed = test_verifier_.processed();
        test_status_.total = test_verifier_.total();
        test_status_.file_index = test_verifier_.fileIndex();
        if (progress == sloperina::CandidateVerifier::State::Failed) failTest(test_verifier_.result());
        else if (progress == sloperina::CandidateVerifier::State::Ready) {
            test_ready_tick_ = armGetSystemTick();
            testEvent(SloperinaTest_Ready);
        }
    } else if (test_status_.state == SloperinaTest_Ready) {
        if (!processExists(test_status_.owner_pid) || expired(test_ready_tick_, ReadyTimeoutNs)) failTest(ExpiredTest);
    } else if (test_status_.state == SloperinaTest_Armed && expired(test_arm_tick_, ArmTimeoutNs)) {
        failTest(ExpiredTest);
    }
}

void GameArm::afterTestRestore() {
    if (!test_selected_) return;
    if (test_drop_after_restore_ && !test_exchange_attempted_) {
        testEvent(SloperinaTest_Failed, test_status_.result ? test_status_.result : BadTest);
        resetTestPackage();
    } else if (test_exchange_succeeded_) {
        testEvent(SloperinaTest_Running);
    } else if (test_exchange_attempted_) {
        failTest(test_status_.result ? test_status_.result : BadTest, true);
    }
}

void GameArm::flushTestLog() {
    if (!test_log_pending_ || test_status_.state == SloperinaTest_RecoveryRequired ||
        state_ == State::ParkGate || state_ == State::WaitRequest ||
        state_ == State::RecoveringGate || state_ == State::Fault) return;
    test_log_pending_ = false;
    char text[640];
    const int size = std::snprintf(text, sizeof(text),
        "Sloperina experimental launcher v1\nTitle: %016llx\nGame: 1.0.0\nGeneration: %llu\n"
        "State: %u\nResult: 0x%08x\nBytes checked: %llu/%llu\nFile index: %u\n"
        "Native game phase: %u\nA state of Running means package handoff, not successful Sloperina initialization.\n",
        static_cast<unsigned long long>(sloperina::Profile.program_id),
        static_cast<unsigned long long>(test_status_.generation), test_status_.state, test_status_.result,
        static_cast<unsigned long long>(test_status_.processed), static_cast<unsigned long long>(test_status_.total),
        test_status_.file_index, status_.phase);
    if (size <= 0 || size >= static_cast<int>(sizeof(text))) return;
    SdWriter writer;
    Result rc = writer.begin(filesystem_root_, TestLog, size);
    if (R_SUCCEEDED(rc)) rc = writer.write(text, size);
    if (R_SUCCEEDED(rc)) rc = writer.finish();
    if (R_FAILED(rc)) trace_.write(GameTracePoint_TestLogFailed, rc);
}
