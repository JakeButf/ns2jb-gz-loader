// SPDX-License-Identifier: GPL-2.0-only
// Host verification of the production incremental verifier with a fake,
// already-open filesystem. OpenSSL supplies SHA-256 for this host adapter;
// target builds use libounce's normal SHA-256 implementation.
#include "../source/sloperina_package.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
#include <openssl/sha.h>
extern "C" {
#include <switch/result.h>
}

namespace {
using sloperina::CandidateManifest;
using sloperina::CandidateVerifier;
using State = CandidateVerifier::State;
constexpr Result Injected = MAKERESULT(Module_Libnx, LibnxError_IoError);
constexpr std::array<const char*, 6> Names = {"main", "main.npdm", "rtld", "sdk", "subsdk0", "subsdk1"};

struct Fake {
    FsFileSystem filesystem = {};
    std::array<std::vector<u8>, 6> files;
    std::vector<FsDirectoryEntry> entries;
    CandidateManifest manifest = {};
    size_t directory_cursor = 0;
    size_t directory_page = 7;
    s64 declared_count = 6;
    int error_directory_open = 0;
    int error_directory_read = 0;
    int error_directory_count = 0;
    int error_file_open = -1;
    int error_file_read = -1;
    int error_file_size = -1;
    int short_file_read = -1;
    int resize_after_read = -1;
    bool directory_active = false;
    std::array<bool, 6> file_active = {};
    unsigned directory_opens = 0, directory_closes = 0, file_opens = 0, file_closes = 0;
    unsigned reads = 0, writes = 0, filesystem_closes = 0, requests = 0;
    size_t largest_read = 0;

    Fake() {
        const size_t sizes[] = {2 * sloperina::ReadChunk + 7, 512, 53, 901, 31, 77};
        manifest.program_id = sloperina::ProgramId;
        manifest.main_build_id[0] = 0x12;
        manifest.original_main_header_sha256[0] = 0x34;
        manifest.package_path = "@Sdcard:/kaihen/sloperina-test/fixture.pfs0";
        for (size_t index = 0; index < files.size(); ++index) {
            auto& bytes = files[index];
            bytes.resize(sizes[index]);
            for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<u8>(index * 23 + at * 17);
            auto& entry = manifest.files[index];
            entry.name = Names[index]; entry.size = bytes.size();
            SHA256(bytes.data(), bytes.size(), entry.sha256);
            FsDirectoryEntry row = {};
            std::strcpy(row.name, Names[index]);
            row.type = FsDirEntryType_File; row.file_size = bytes.size();
            entries.push_back(row);
        }
        manifest.original_npdm_size = files[1].size();
        std::memcpy(manifest.original_npdm_sha256, manifest.files[1].sha256, SHA256_DIGEST_LENGTH);
    }

    void noHandles() const {
        assert(!directory_active);
        for (bool open : file_active) assert(!open);
        assert(directory_opens == directory_closes);
        assert(file_opens == file_closes);
        assert(!writes && !filesystem_closes);
    }
};
Fake* current = nullptr;

size_t fileIndex(FsFile* file) {
    assert(file->s.object_id >= 10 && file->s.object_id < 16);
    const size_t index = file->s.object_id - 10;
    assert(current->file_active[index]);
    return index;
}

void finish(CandidateVerifier& verifier) {
    for (unsigned attempts = 0; attempts < 32 && verifier.state() == State::Busy; ++attempts) {
        const auto bytes = verifier.processed();
        const auto reads = current->reads;
        verifier.step();
        assert(verifier.processed() - bytes <= sloperina::ReadChunk);
        assert(current->reads - reads <= 1);
    }
    assert(verifier.state() != State::Busy);
}

unsigned cases = 0;
template <typename Function>
void test(const char* name, Function function) {
    Fake fake; current = &fake;
    function(fake);
    fake.noHandles();
    ++cases;
    std::cout << "PASS " << name << '\n';
    current = nullptr;
}

} // namespace

extern "C" {
Result fsFsOpenDirectory(FsFileSystem* filesystem, const char* name, u32 mode, FsDir* directory) {
    ++current->requests;
    assert(filesystem == &current->filesystem && !std::strcmp(name, "/"));
    assert(mode == (FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles));
    if (current->error_directory_open) return Injected;
    assert(!current->directory_active);
    current->directory_active = true; current->directory_cursor = 0; current->directory_opens++;
    directory->s.object_id = 1;
    return 0;
}
Result fsDirGetEntryCount(FsDir* directory, s64* count) {
    ++current->requests;
    assert(directory->s.object_id == 1 && current->directory_active);
    if (current->error_directory_count) return Injected;
    *count = current->declared_count;
    return 0;
}
Result fsDirRead(FsDir* directory, s64* count, size_t maximum, FsDirectoryEntry* rows) {
    ++current->requests;
    assert(directory->s.object_id == 1 && current->directory_active);
    assert(maximum == 7);
    if (current->error_directory_read) return Injected;
    const size_t amount = std::min({maximum, current->directory_page,
        current->entries.size() - current->directory_cursor});
    for (size_t index = 0; index < amount; ++index) rows[index] = current->entries[current->directory_cursor++];
    *count = amount;
    return 0;
}
void fsDirClose(FsDir* directory) {
    ++current->requests;
    assert(directory->s.object_id == 1 && current->directory_active);
    current->directory_active = false; current->directory_closes++;
}
Result fsFsOpenFile(FsFileSystem* filesystem, const char* name, u32 mode, FsFile* file) {
    ++current->requests;
    assert(filesystem == &current->filesystem && mode == FsOpenMode_Read && name[0] == '/');
    size_t index = 0;
    for (; index < Names.size(); ++index) if (!std::strcmp(name + 1, Names[index])) break;
    assert(index < Names.size());
    if (static_cast<int>(index) == current->error_file_open) return Injected;
    assert(!current->file_active[index]);
    current->file_active[index] = true; current->file_opens++;
    file->s.object_id = static_cast<u32>(index + 10);
    return 0;
}
Result fsFileGetSize(FsFile* file, s64* size) {
    ++current->requests;
    const size_t index = fileIndex(file);
    if (static_cast<int>(index) == current->error_file_size) return Injected;
    *size = current->files[index].size();
    return 0;
}
Result fsFileRead(FsFile* file, s64 offset, void* output, u64 size, u32 option, u64* count) {
    ++current->requests; current->reads++;
    const size_t index = fileIndex(file);
    assert(option == FsReadOption_None && offset >= 0 && size <= sloperina::ReadChunk);
    current->largest_read = std::max(current->largest_read, static_cast<size_t>(size));
    if (static_cast<int>(index) == current->error_file_read) return Injected;
    assert(static_cast<u64>(offset) + size <= current->files[index].size());
    *count = size - (static_cast<int>(index) == current->short_file_read ? 1 : 0);
    std::memcpy(output, current->files[index].data() + offset, *count);
    if (static_cast<int>(index) == current->resize_after_read) current->files[index].push_back(0);
    return 0;
}
void fsFileClose(FsFile* file) {
    ++current->requests;
    const size_t index = fileIndex(file);
    current->file_active[index] = false; current->file_closes++;
}
void fsFsClose(FsFileSystem*) { current->filesystem_closes++; assert(false && "borrowed FS closed"); }
Result fsFileWrite(FsFile*, s64, const void*, u64, u32) {
    current->writes++; assert(false && "verifier wrote data"); return Injected;
}

// OpenSSL's host context fits within libounce's value context. memcpy avoids
// treating the two distinct struct types as aliasing objects.
void sha256ContextCreate(Sha256Context* context) {
    static_assert(sizeof(SHA256_CTX) <= sizeof(Sha256Context));
    SHA256_CTX reference;
    assert(SHA256_Init(&reference) == 1);
    std::memset(context, 0, sizeof(*context));
    std::memcpy(context, &reference, sizeof(reference));
}
void sha256ContextUpdate(Sha256Context* context, const void* bytes, size_t size) {
    SHA256_CTX reference;
    std::memcpy(&reference, context, sizeof(reference));
    assert(SHA256_Update(&reference, bytes, size) == 1);
    std::memcpy(context, &reference, sizeof(reference));
}
void sha256ContextGetHash(Sha256Context* context, void* digest) {
    SHA256_CTX reference;
    std::memcpy(&reference, context, sizeof(reference));
    assert(SHA256_Final(static_cast<unsigned char*>(digest), &reference) == 1);
    std::memcpy(context, &reference, sizeof(reference));
}
}

int main() {
    test("known SHA-256 vector passes through the production verifier", [](Fake& f) {
        const u8 abc_sha256[32] = {
            0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
            0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
            0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
            0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
        };
        f.files[0] = {'a', 'b', 'c'};
        f.manifest.files[0].size = f.entries[0].file_size = 3;
        std::memcpy(f.manifest.files[0].sha256, abc_sha256, sizeof(abc_sha256));
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
        assert(verifier.state() == State::Ready);
    });
    test("complete package, bounded streaming and inert Ready state", [](Fake& f) {
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest));
        assert(verifier.state() == State::Busy && verifier.processed() == 0);
        assert(R_FAILED(verifier.start(&f.filesystem, f.manifest)));
        finish(verifier);
        assert(verifier.state() == State::Ready && !verifier.result());
        assert(verifier.processed() == verifier.total() && verifier.fileIndex() == 6);
        assert(f.largest_read == sloperina::ReadChunk && f.file_opens == 6);
        const unsigned requests = f.requests;
        assert(verifier.step() == State::Ready && f.requests == requests);
    });
    test("directory pagination down to one entry", [](Fake& f) {
        f.directory_page = 1;
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
        assert(verifier.state() == State::Ready);
    });
    test("directory order does not affect the exact file set", [](Fake& f) {
        std::reverse(f.entries.begin(), f.entries.end());
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
        assert(verifier.state() == State::Ready);
    });
    test("cancel partial hash closes only owned handles and requires fresh start", [](Fake& f) {
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest));
        assert(verifier.step() == State::Busy && f.file_active[0]);
        verifier.reset(); f.noHandles();
        assert(verifier.state() == State::Idle && verifier.processed() == 0 && verifier.total() == 0);
        const auto requests = f.requests; assert(verifier.step() == State::Idle && f.requests == requests);
        assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
        assert(verifier.state() == State::Ready);
    });
    test("destructor cancels a live read", [](Fake& f) {
        { CandidateVerifier verifier; assert(!verifier.start(&f.filesystem, f.manifest)); verifier.step(); }
    });
    for (size_t file = 0; file < sloperina::FileCount; ++file) {
        test("each file digest mismatch latches failure without retry", [file](Fake& f) {
            f.files[file].back() ^= 1;
            CandidateVerifier verifier;
            assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
            assert(verifier.state() == State::Failed && verifier.fileIndex() == file && R_FAILED(verifier.result()));
            const auto requests = f.requests;
            assert(verifier.step() == State::Failed && f.requests == requests);
            assert(R_FAILED(verifier.start(&f.filesystem, f.manifest)) && f.requests == requests);
        });
    }
    test("short file read fails without hashing partial data", [](Fake& f) {
        f.short_file_read = 0;
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest)); verifier.step();
        assert(verifier.state() == State::Failed && verifier.processed() == 0);
    });
    test("file changes size during read", [](Fake& f) {
        f.resize_after_read = 2;
        CandidateVerifier verifier;
        assert(!verifier.start(&f.filesystem, f.manifest)); finish(verifier);
        assert(verifier.state() == State::Failed && verifier.fileIndex() == 2);
    });
    for (int failure = 0; failure < 6; ++failure) {
        test("native IO failures preserve the original result", [failure](Fake& f) {
            if (failure == 0) f.error_directory_open = 1;
            if (failure == 1) f.error_directory_count = 1;
            if (failure == 2) f.error_directory_read = 1;
            if (failure == 3) f.error_file_open = 2;
            if (failure == 4) f.error_file_size = 2;
            if (failure == 5) f.error_file_read = 2;
            CandidateVerifier verifier;
            verifier.start(&f.filesystem, f.manifest); finish(verifier);
            assert(verifier.state() == State::Failed && verifier.result() == Injected);
        });
    }
    for (int malformed = 0; malformed < 8; ++malformed) {
        test("malformed directory cannot select a partial or different package", [malformed](Fake& f) {
            if (malformed == 0) f.declared_count = 7;
            if (malformed == 1) f.declared_count = -1;
            if (malformed == 2) f.entries.pop_back();
            if (malformed == 3) f.entries[5] = f.entries[0];
            if (malformed == 4) f.entries[5].type = FsDirEntryType_Dir;
            if (malformed == 5) std::strcpy(f.entries[5].name, "../subsdk1");
            if (malformed == 6) std::memset(f.entries[5].name, 'A', sizeof(f.entries[5].name));
            if (malformed == 7) f.entries[5].file_size++;
            CandidateVerifier verifier;
            assert(R_FAILED(verifier.start(&f.filesystem, f.manifest)));
            assert(verifier.state() == State::Failed && f.file_opens == 0);
        });
    }
    for (int malformed = 0; malformed < 6; ++malformed) {
        test("invalid compiled manifest rejected before filesystem IO", [malformed](Fake& f) {
            if (malformed == 0) f.manifest.program_id++;
            if (malformed == 1) f.manifest.files[5].size = ~u64(0);
            if (malformed == 2) f.manifest.files[5].name = "main";
            if (malformed == 3) f.manifest.original_npdm_sha256[0] ^= 1;
            if (malformed == 4) std::memset(f.manifest.files[5].sha256, 0, SHA256_DIGEST_LENGTH);
            if (malformed == 5) f.manifest.original_npdm_size++;
            CandidateVerifier verifier;
            assert(R_FAILED(verifier.start(&f.filesystem, f.manifest)) && !f.requests);
        });
    }
    std::cout << cases << " host cases passed; no console, no writes, no borrowed FS close.\n";
}
