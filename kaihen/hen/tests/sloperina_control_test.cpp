// Included after the unchanged production GameArm/Sloperina control bodies.
// Gate/memory/PM/HID/FS are deterministic mocks, not hardware emulation.
extern "C" {
Result svcCloseHandle(Handle) { return 0; }
void svcSleepThread(s64) {}
Result hidInitialize() { return 0; }
void hidExit() {}
Result hidActivateNpadWithRevision(u32) { return 0; }
Result hidSetSupportedNpadStyleSet(u32) { return 0; }
Result hidSetSupportedNpadIdType(const HidNpadIdType*, size_t) { return 0; }
size_t hidGetNpadStatesSystemExt(HidNpadIdType id, HidNpadSystemExtState* out, size_t count) {
    assert(count == 1); *out = {};
    if (id == HidNpadIdType_No1) {
        out->sampling_number = ++host::state.sample;
        out->attributes = HidNpadAttribute_IsConnected;
        out->buttons = host::state.buttons;
    }
    return 1;
}
Service* pmdmntGetServiceSession() { static Service service = {}; return &service; }
Result pmdmntGetApplicationProcessId(u64* out) {
    assert(!host::state.parked); *out = host::state.pid; return host::state.application_result;
}
Result pmdmntGetProcessId(u64* out, u64) {
    assert(!host::state.parked); *out = host::state.pid; return host::state.pid_result;
}
Result pmdmntGetProgramId(u64* out, u64) {
    assert(!host::state.parked); *out = host::state.program; return host::state.program_result;
}
Result fsFsOpenFile(FsFileSystem*, const char* name, u32 mode, FsFile* out) {
    assert(!host::state.parked && mode == FsOpenMode_Read);
    out->s.object_id = !std::strcmp(name, "/main") ? 1 : 2; return 0;
}
Result fsFileGetSize(FsFile* file, s64* out) {
    *out = file->s.object_id == 1 ? 0x100 : sloperina::Profile.original_npdm_size; return 0;
}
Result fsFileRead(FsFile* file, s64 offset, void* out, u64 size, u32, u64* received) {
    assert(!host::state.parked && offset == 0);
    std::memset(out, 0, size); *received = size;
    if (file->s.object_id == 1) {
        assert(size == 0x100); std::memcpy(out, "NSO0", 4);
        std::memcpy(static_cast<u8*>(out)+0x40, sloperina::Profile.main_build_id, 32);
    }
    return 0;
}
void fsFileClose(FsFile*) { assert(!host::state.parked); }
void fsFsClose(FsFileSystem*) { assert(!host::state.parked); }
void sha256CalculateHash(void* out, const void*, size_t size) {
    // Original-title validation is an explicit mocked dependency here; the
    // separate package suite tests SHA-256 and the real incremental verifier.
    const u8* digest = size == 0x100 ? sloperina::Profile.original_main_header_sha256
                                   : sloperina::Profile.original_npdm_sha256;
    std::memcpy(out, digest, 32);
    if ((size == 0x100 && host::state.original_hash_mismatch == 1) ||
        (size != 0x100 && host::state.original_hash_mismatch == 2)) {
        static_cast<u8*>(out)[0] ^= 1;
    }
}
}
Result readSavedPolicy(Handle, const char*, SignedPolicy*) { return MAKERESULT(2,1); }
Result readSignedPolicy(Handle, u64, u8, u8, SignedPolicy*) { return host::IoError; }
Result saveSignedPolicy(Handle, const char*, const SignedPolicy&) { return 0; }
Result writeExeFsPackage(Handle, const char*, const char*, const SignedPolicy&) { return 0; }

namespace {
using State = GameArm::State;
constexpr ounce::DomainEntry First = {0x100, 0x200, 1};
constexpr ounce::DomainEntry Code = {0x130, 0x230, 1};
constexpr u8 Storage = NcmStorageId_SdCard;
unsigned tests_run = 0;

void makeRequest(u64 title = sloperina::Profile.program_id, u8 storage = Storage) {
    auto& message = host::state.request;
    message.fill(0);
    HipcRequest request = hipcMakeRequestInline(message.data(),
        .type = CmifCommandType_Request, .num_data_words = 16);
    auto* data = static_cast<u8*>(cmifGetAlignedDataStart(request.data_words, message.data()));
    CmifDomainInHeader domain = {}; domain.type = CmifDomainRequestType_SendMessage; domain.object_id = 0x31;
    CmifInHeader header = {}; header.magic = CMIF_IN_HEADER_MAGIC;
    ounce::CodeMountArguments arguments = {}; arguments.content_attributes = 1;
    arguments.storage_id = storage; arguments.program_id = title;
    std::memcpy(data, &domain, sizeof(domain));
    std::memcpy(data+16, &header, sizeof(header));
    std::memcpy(data+32, &arguments, sizeof(arguments));
}

void setup(GameArm& arm, State state = State::WaitRequest) {
    arm.memory_.emplace(arm.memory_config_, 1, 2);
    arm.gate_.emplace(*arm.memory_, arm.gate_config_);
    arm.mount_config_.root_id = 0x31;
    arm.mount_config_.title = sloperina::Profile.program_id;
    arm.current_mount_ = arm.mount_config_;
    arm.mount_.emplace(*arm.memory_, arm.current_mount_);
    arm.test_mount_ = arm.mount_config_;
    arm.test_package_.emplace(*arm.memory_, 3);
    assert(!arm.test_package_->open("fixture", arm.test_mount_));
    arm.test_verifier_.value = sloperina::CandidateVerifier::State::Ready;
    arm.test_status_.state = SloperinaTest_Launching;
    arm.test_status_.owner_pid = 777;
    arm.test_storage_mask_ = 1u << Storage;
    arm.test_selected_ = true;
    arm.test_launch_tick_ = host::state.now;
    arm.state_ = state;
    arm.started_ = true;
    host::state.parked = state == State::WaitRequest;
    makeRequest();
}
void firstMount(GameArm& arm) {
    ounce::snapshot_queue.push_back({}); ounce::snapshot_queue.push_back({First});
    arm.step();
    assert(arm.status_.mounts == 1 && !host::state.exchanges);
}
void secondMount(GameArm& arm) {
    ounce::snapshot_queue.push_back({First}); ounce::snapshot_queue.push_back({Code});
    arm.step();
}
template<typename Function> void test(const char* name, Function body) {
    host::state = {}; ounce::snapshot_queue.clear();
    { GameArm arm; body(arm); }
    ++tests_run; std::cout << "PASS " << name << '\n';
}
}

int main() {
    auto descriptor = [] {
        sloperina::UpdateDescriptor d = {};
        std::memcpy(d.magic, "SLPUPD1", 8); d.version = 1; d.size = sizeof(d);
        d.module_size = 0x1000; d.module_sha256[0] = 1; d.package_sha256[0] = 2;
        std::memcpy(d.main_build_id, sloperina::Profile.main_build_id, 32);
        return d;
    };
    test("hotfix selection changes only module size/hash and content-addressed path", [&](GameArm&) {
        const auto d = descriptor();
        sloperina::CandidateManifest selected = {}; char path[sloperina::UpdatePathCapacity] = {};
        assert(sloperina::selectUpdate(d, sloperina::Profile, selected, path));
        assert(selected.program_id == sloperina::Profile.program_id);
        assert(!std::memcmp(selected.main_build_id, sloperina::Profile.main_build_id, 32));
        assert(!std::memcmp(selected.original_main_header_sha256, sloperina::Profile.original_main_header_sha256, 32));
        assert(!std::memcmp(selected.original_npdm_sha256, sloperina::Profile.original_npdm_sha256, 32));
        assert(selected.original_npdm_size == sloperina::Profile.original_npdm_size);
        for (size_t i=0; i<5; ++i) assert(!std::memcmp(&selected.files[i], &sloperina::Profile.files[i], sizeof(selected.files[i])));
        assert(selected.files[5].size == d.module_size && !std::memcmp(selected.files[5].sha256,d.module_sha256,32));
        assert(selected.files[5].name == sloperina::Profile.files[5].name);
        assert(!std::strcmp(path,"@Sdcard:/kaihen/sloperina-test/0200000000000000000000000000000000000000000000000000000000000000.nsp"));
    });
    for (int invalid=0; invalid<10; ++invalid) test("malformed hotfix descriptor leaves selection untouched", [&](GameArm&) {
        auto d = descriptor();
        if(invalid==0) d.magic[0]^=1;
        if(invalid==1) d.version++;
        if(invalid==2) d.size--;
        if(invalid==3) d.module_size=0xff;
        if(invalid==4) d.module_size=16ull*1024*1024+1;
        if(invalid==5) d.module_size=UINT64_MAX;
        if(invalid==6) std::memset(d.module_sha256,0,32);
        if(invalid==7) std::memset(d.package_sha256,0,32);
        if(invalid==8) d.main_build_id[0]^=1;
        if(invalid==9) d.reserved[39]=1;
        sloperina::CandidateManifest selected=sloperina::Profile; char path[sloperina::UpdatePathCapacity]="untouched";
        assert(!sloperina::selectUpdate(d,sloperina::Profile,selected,path));
        assert(!std::memcmp(&selected,&sloperina::Profile,sizeof(selected)) && !std::strcmp(path,"untouched"));
    });
    test("two preparations in one HEN session reread updates while active snapshot stays owned", [&](GameArm& arm) {
        setup(arm,State::WaitExit); arm.test_selected_=false; arm.test_status_.state=SloperinaTest_Idle;
        arm.status_.process_id=777;
        for(int revision=0; revision<2; ++revision) {
            auto d=descriptor(); d.module_size+=revision; d.package_sha256[0]+=revision;
            host::state.update_bytes.assign(reinterpret_cast<u8*>(&d),reinterpret_cast<u8*>(&d)+sizeof(d));
            SloperinaTestRequest request={SloperinaTestMagic,SloperinaTestVersion,arm.test_status_.generation};
            assert(!arm.prepareTest(777,request));
            assert(arm.test_status_.state==SloperinaTest_Preparing && arm.test_profile_.files[5].size==d.module_size);
            assert(arm.test_profile_.package_path==arm.test_package_path_);
            const auto saved=arm.test_profile_; const unsigned reads=host::state.update_reads;
            request.generation=arm.test_status_.generation;
            assert(R_FAILED(arm.prepareTest(777,request)) && host::state.update_reads==reads);
            assert(!std::memcmp(&saved,&arm.test_profile_,sizeof(saved)));
            host::state.update_bytes.clear(); // SD descriptor no longer backs the owned snapshot
            assert(arm.test_profile_.files[5].size==d.module_size);
            assert(!arm.cancelTest(777,request));
        }
        assert(host::state.update_reads==2 && !host::state.parked && !host::state.exchanges);
    });
    for(int bad=0; bad<4; ++bad) test("missing/truncated/oversized/short-read update cannot mount or park", [&](GameArm& arm) {
        setup(arm,State::WaitExit); arm.test_selected_=false; arm.test_status_.state=SloperinaTest_Idle;
        arm.status_.process_id=777; auto d=descriptor();
        host::state.update_bytes.assign(reinterpret_cast<u8*>(&d),reinterpret_cast<u8*>(&d)+sizeof(d));
        if(bad==0) host::state.update_result=host::IoError;
        if(bad==1) host::state.update_bytes.pop_back();
        if(bad==2) host::state.update_bytes.push_back(0);
        if(bad==3) host::state.update_short_read=true;
        const auto opens=host::state.opens;
        SloperinaTestRequest request={SloperinaTestMagic,SloperinaTestVersion,arm.test_status_.generation};
        assert(R_FAILED(arm.prepareTest(777,request)));
        assert(arm.test_status_.state==SloperinaTest_Failed && !arm.test_package_);
        assert(host::state.opens==opens && !host::state.exchanges && !host::state.parked);
    });
    for (unsigned mismatch = 0; mismatch < 3; ++mismatch) {
        test("wrong title or storage restores without exchange", [mismatch](GameArm& arm) {
            setup(arm);
            makeRequest(sloperina::Profile.program_id + (mismatch == 0 ? 1 : 0),
                        mismatch == 1 ? NcmStorageId_GameCard : mismatch == 2 ? 255 : Storage);
            ounce::snapshot_queue.push_back({}); ounce::snapshot_queue.push_back({First});
            arm.step();
            assert(arm.state_ == State::WaitProcess);
            assert(!host::state.exchanges);
            if (mismatch == 0) {
                assert(arm.test_status_.state == SloperinaTest_Armed && arm.test_package_);
                assert(!host::state.closes);
            } else {
                assert(arm.test_status_.state == SloperinaTest_Failed && !arm.test_package_);
                assert(host::state.closes == 1);
            }
        });
    }
    for (bool in_flight : {false, true}) {
        test("timeout before exchange retains donor until recovery completes", [in_flight](GameArm& arm) {
            setup(arm); arm.step_started_ = in_flight; host::state.in_flight = in_flight;
            host::state.now += TestLaunchTimeoutNs;
            host::state.restore_result = KERNELRESULT(TimedOut);
            arm.step();
            assert(arm.state_ == State::RecoveringGate && arm.test_package_);
            assert(arm.test_status_.state == SloperinaTest_RecoveryRequired);
            assert(!host::state.closes && !host::state.exchanges && !host::state.polls && !arm.step_started_);
            assert(host::state.in_flight == in_flight);
            arm.step(); assert(arm.test_package_ && !host::state.closes);
            host::state.restore_result = 0; arm.step();
            assert(arm.state_ == State::WaitProcess && !arm.test_package_ && host::state.closes == 1);
            assert(arm.test_status_.state == SloperinaTest_Failed && !host::state.in_flight);
        });
    }
    test("armed selection has no deadline before the next request", [](GameArm& arm) {
        setup(arm); arm.test_launch_tick_ = 0; host::state.ready = false;
        host::state.now += 24ull * 60 * 60 * 1000000000ull;
        arm.step();
        assert(arm.state_ == State::WaitRequest && arm.test_status_.state == SloperinaTest_Launching);
        assert(arm.test_package_ && !host::state.closes && !host::state.exchanges);
        assert(!arm.test_launch_tick_);
        host::state.ready = true;
        ounce::snapshot_queue.push_back({}); ounce::snapshot_queue.push_back({First});
        arm.step();
        assert(arm.status_.mounts == 1 && arm.test_launch_tick_ == host::state.now);
    });
    test("R launch keeps Sloperina armed for a later normal launch", [](GameArm& arm) {
        setup(arm); host::state.buttons = HidNpadButton_R;
        ounce::snapshot_queue.push_back({}); ounce::snapshot_queue.push_back({First});
        arm.step();
        assert(arm.state_ == State::WaitProcess && !arm.test_selected_);
        assert(arm.test_status_.state == SloperinaTest_Armed && arm.test_package_);
        assert(!host::state.exchanges && !host::state.closes);
    });
    for (unsigned failure = 0; failure < 5; ++failure) {
        test("pre-exchange native failure closes donor after confirmed recovery", [failure](GameArm& arm) {
            setup(arm);
            if (failure == 0) host::state.pending_result = host::IoError;
            if (failure == 1) host::state.snapshot_result = host::IoError;
            if (failure == 2) host::state.begin_result = host::IoError;
            if (failure == 3) host::state.poll_result = host::IoError;
            if (failure == 4) host::state.added_result = host::IoError;
            ounce::snapshot_queue.push_back({}); ounce::snapshot_queue.push_back({First});
            arm.step();
            assert(arm.state_ == State::WaitProcess && arm.test_status_.state == SloperinaTest_Failed);
            assert(!host::state.exchanges && host::state.closes == 1 && !arm.test_package_);
        });
    }
    for (bool incomplete_restore : {false, true}) {
        test("exchange failure never drops a possibly published donor", [incomplete_restore](GameArm& arm) {
            setup(arm); firstMount(arm);
            host::state.exchange_result = host::IoError;
            if (incomplete_restore) host::state.restore_result = KERNELRESULT(TimedOut);
            secondMount(arm);
            assert(host::state.exchanges == 1 && !host::state.closes && arm.test_package_);
            assert(arm.test_exchange_attempted_ && !arm.test_exchange_succeeded_);
            assert(arm.test_status_.state == SloperinaTest_RecoveryRequired);
            if (incomplete_restore) {
                assert(arm.state_ == State::RecoveringGate);
                host::state.restore_result = 0; arm.step();
            }
            assert(arm.state_ == State::Fault && arm.test_package_ && !host::state.closes);
        });
    }
    test("successful handoff retains donor through process and CodeFS retirement", [](GameArm& arm) {
        setup(arm); firstMount(arm); secondMount(arm);
        assert(arm.state_ == State::WaitProcess && arm.test_status_.state == SloperinaTest_Running);
        assert(host::state.exchanges == 1 && host::state.opens == 1 && !host::state.closes);
        host::state.pid_result = 0; arm.step(); assert(arm.state_ == State::WaitExit);
        host::state.program_result = 0; host::state.program = sloperina::Profile.program_id;
        arm.step(); assert(arm.test_package_ && !host::state.closes);
        host::state.program_result = host::NoProcess; ounce::snapshot_queue.push_back({Code});
        arm.step(); assert(arm.test_package_ && !host::state.closes && arm.state_ == State::WaitExit);
        ounce::snapshot_queue.push_back({}); arm.step();
        assert(arm.state_ == State::OpenPackage && !arm.test_package_ && host::state.closes == 1);
        assert(arm.test_status_.state == SloperinaTest_Completed);
    });
    test("successful exchange still retains donor during incomplete restoration", [](GameArm& arm) {
        setup(arm); firstMount(arm); host::state.restore_result = KERNELRESULT(TimedOut); secondMount(arm);
        assert(arm.state_ == State::RecoveringGate && arm.test_package_ && !host::state.closes);
        assert(arm.test_status_.state == SloperinaTest_RecoveryRequired);
        host::state.restore_result = 0; arm.step();
        assert(arm.state_ == State::WaitProcess && arm.test_status_.state == SloperinaTest_Running);
        assert(arm.test_package_ && !host::state.closes);
    });
    test("generic post-handoff fault marks recovery and retains donor", [](GameArm& arm) {
        setup(arm); firstMount(arm); secondMount(arm);
        host::state.pid_result = host::IoError; arm.step();
        assert(arm.state_ == State::Fault && arm.test_status_.state == SloperinaTest_RecoveryRequired);
        assert(arm.test_package_ && !host::state.closes);
    });
    for (bool policy_ready : {false, true}) {
        test("armed selection needs no button at idle", [policy_ready](GameArm& arm) {
            setup(arm, State::WaitForInput); arm.test_selected_ = false;
            arm.test_status_.state = SloperinaTest_Armed; arm.policy_ready_ = policy_ready;
            arm.step();
            assert(arm.state_ == State::ParkGate && arm.test_selected_);
            assert(arm.test_package_ && !host::state.closes && !arm.test_launch_tick_);
        });
    }
    for (u64 buttons : {u64(HidNpadButton_L), u64(HidNpadButton_L | HidNpadButton_R)}) {
        for (u32 state : {u32(SloperinaTest_Idle), u32(SloperinaTest_Ready)}) {
            test("unarmed L, including L plus R, never selects a launch", [buttons, state](GameArm& arm) {
                setup(arm, State::WaitForInput); arm.test_selected_ = false;
                arm.test_status_.state = state; arm.policy_ready_ = true;
                arm.test_status_.owner_pid = 99; host::state.program_result = 0;
                arm.test_ready_tick_ = host::state.now;
                host::state.buttons = buttons; arm.step();
                assert(arm.state_ == State::WaitForInput && !host::state.restores && !host::state.exchanges);
                assert(!arm.test_selected_ && !host::state.parked);
            });
        }
    }
    test("held buttons are not needed to park the checked launch", [](GameArm& arm) {
        setup(arm, State::WaitForInput); arm.test_selected_ = false;
        arm.test_status_.state = SloperinaTest_Armed; arm.policy_ready_ = true;
        host::state.buttons = HidNpadButton_ZL | HidNpadButton_R; arm.step();
        assert(arm.state_ == State::ParkGate && arm.test_selected_);
        assert(arm.test_package_ && !host::state.closes && host::state.original_reads == 3);
    });
    test("verified selection parks automatically with no button transition", [](GameArm& arm) {
        setup(arm, State::WaitForInput); arm.test_selected_ = false;
        arm.test_status_.state = SloperinaTest_Armed;
        arm.step();
        assert(arm.state_ == State::ParkGate && arm.test_selected_ && !host::state.parked);
        assert(host::state.original_reads == 3 && !host::state.closes && host::state.opens == 1);
        assert(!arm.test_launch_tick_);
    });
    test("original identity recheck failure leaves Loader unparked", [](GameArm& arm) {
        setup(arm, State::WaitForInput); arm.test_selected_ = false;
        arm.test_status_.state = SloperinaTest_Armed;
        host::state.original_result = host::IoError;
        arm.step();
        assert(arm.state_ == State::WaitForInput && arm.test_status_.state == SloperinaTest_Failed);
        assert(!host::state.parked && !host::state.exchanges && host::state.closes == 1);
    });
    for (unsigned mismatch : {1u, 2u}) {
        test("original main/NPDM digest mismatch prevents parking", [mismatch](GameArm& arm) {
            setup(arm, State::WaitForInput); arm.test_selected_ = false;
            arm.test_status_.state = SloperinaTest_Armed;
            host::state.original_hash_mismatch = mismatch;
            arm.step();
            assert(arm.state_ == State::WaitForInput && arm.test_status_.state == SloperinaTest_Failed);
            assert(!host::state.parked && !host::state.exchanges && host::state.closes == 1);
        });
    }
    test("stale generation and different caller cannot cancel or arm", [](GameArm& arm) {
        setup(arm, State::WaitExit); arm.test_selected_ = false;
        arm.test_status_.state = SloperinaTest_Ready; arm.test_ready_tick_ = host::state.now;
        arm.status_.process_id = arm.test_status_.owner_pid;
        SloperinaTestRequest request = {SloperinaTestMagic, SloperinaTestVersion, arm.test_status_.generation+1};
        assert(R_FAILED(arm.armTest(arm.status_.process_id, request)));
        assert(R_FAILED(arm.cancelTest(arm.status_.process_id, request)));
        request.generation--;
        assert(R_FAILED(arm.armTest(arm.status_.process_id+1, request)));
        assert(R_FAILED(arm.cancelTest(arm.status_.process_id+1, request)));
        assert(arm.test_status_.state == SloperinaTest_Ready && arm.test_package_ && !host::state.closes);
    });
    std::cout << tests_run << " production-control host cases passed. Gate, PM, HID, FS and hashes are mocked; no hardware claim.\n";
}
