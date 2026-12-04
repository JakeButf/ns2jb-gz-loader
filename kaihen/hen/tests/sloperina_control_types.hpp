// Fake dependency behavior; GameArm class and methods are production code.
#pragma once
namespace ounce {
enum class MemoryWriter { RoProcess };
struct RetainedMemoryConfig { Handle storage; s64 data_offset; s64 pointer_offset; };
inline void closeHandle(Handle* h) { *h = INVALID_HANDLE; }
template <MemoryWriter W> struct RetainedMemory {
    RetainedMemory(const RetainedMemoryConfig&, Handle, Handle) {}
    Result begin() { return 0; }
    Result restore() { return 0; }
};
template <MemoryWriter W> struct LoaderGate {
    LoaderGate(RetainedMemory<W>&, const LoaderGateConfig&) {}
    Result park() { host::state.parked = true; return host::state.park_result; }
    Result pending(bool& ready) { ready = host::state.ready; return host::state.pending_result; }
    Result beginStep() { host::state.in_flight = true; return host::state.begin_result; }
    Result pollStep(void* request, bool& complete) {
        ++host::state.polls; complete = host::state.complete;
        if (complete && !host::state.poll_result) {
            std::memcpy(request, host::state.request.data(), host::state.request.size());
            host::state.in_flight = false;
        }
        return host::state.poll_result;
    }
    Result restore(u32 observations) {
        assert(observations == 1); ++host::state.restores;
        if (!host::state.restore_result) { host::state.parked = false; host::state.in_flight = false; }
        return host::state.restore_result;
    }
    u32 diagnosticStep() const { return 123; }
    u32 failureStep() const { return 124; }
    void adoptPendingReceipt() { host::state.parked = true; }
};
template <MemoryWriter W> struct NativePackage {
    FsFileSystem fs = {};
    bool opened = false;
    NativePackage(RetainedMemory<W>&, Handle) {}
    Result open(const char*, DomainMountConfig& mount) {
        ++host::state.opens; opened = true;
        mount.donor_entry = 0xd0; mount.donor_object = 0xd1;
        return 0;
    }
    void close() { assert(!host::state.parked); if (opened) ++host::state.closes; opened = false; }
    FsFileSystem* filesystem() { return opened ? &fs : nullptr; }
};
inline std::deque<std::vector<DomainEntry>> snapshot_queue;
template <MemoryWriter W> struct DomainMount {
    DomainMount(RetainedMemory<W>&, const DomainMountConfig&) {}
    Result snapshot(DomainEntry* out, u32& count) {
        ++host::state.snapshots;
        if (host::state.snapshot_result) return host::state.snapshot_result;
        assert(!snapshot_queue.empty());
        const auto entries = snapshot_queue.front(); snapshot_queue.pop_front();
        count = static_cast<u32>(entries.size());
        std::copy(entries.begin(), entries.end(), out);
        return 0;
    }
    Result added(const DomainEntry*, u32, const DomainEntry* after, u32 count, DomainEntry& out) {
        if (host::state.added_result) return host::state.added_result;
        assert(count); out = after[count - 1]; return 0;
    }
    Result exchange(const DomainEntry&) { ++host::state.exchanges; return host::state.exchange_result; }
};
}
namespace sloperina {
class CandidateVerifier {
public:
    enum class State : u32 { Idle, Busy, Ready, Failed };
    State value = State::Ready;
    Result start(FsFileSystem*, const CandidateManifest&) { value = State::Busy; return 0; }
    State step() { return value = State::Ready; }
    void reset() { value = State::Idle; }
    State state() const { return value; }
    Result result() const { return 0; }
    u64 processed() const { return 1; }
    u64 total() const { return 1; }
    size_t fileIndex() const { return 6; }
};
}
class SdWriter {
public:
    Result begin(Handle, const char*, size_t) { assert(!host::state.parked); return 0; }
    Result write(const void*, size_t) { assert(!host::state.parked); ++host::state.writes; return 0; }
    Result finish() { return 0; }
};
class SdReader {
public:
    Result begin(Handle, const char* path, u64* size) {
        assert(!host::state.parked && !std::strcmp(path, sloperina::UpdatePath));
        ++host::state.update_reads; *size = host::state.update_bytes.size();
        return host::state.update_result;
    }
    Result read(void* out, size_t capacity, u64* count) {
        assert(!host::state.parked);
        *count = std::min(capacity, host::state.update_bytes.size());
        if (host::state.update_short_read && *count) --*count;
        std::memcpy(out, host::state.update_bytes.data(), *count); return 0;
    }
};
