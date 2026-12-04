// SPDX-License-Identifier: GPL-2.0-only
#include <cstring>
#include <new>
extern "C" {
#include <switch/result.h>
}
#include "sloperina_package.hpp"

namespace sloperina {
namespace {

constexpr Result InvalidPackage = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result OutOfMemory = MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
constexpr u64 MaximumFileSize = 128ull * 1024 * 1024;
constexpr u64 MaximumTotalSize = 256ull * 1024 * 1024;
constexpr const char* Names[FileCount] = {
    "main", "main.npdm", "rtld", "sdk", "subsdk0", "subsdk1",
};

bool nonzero(const u8* bytes, size_t size) {
    u8 value = 0;
    for (size_t index = 0; index < size; ++index) value |= bytes[index];
    return value != 0;
}

} // namespace

struct alignas(FsDirectoryEntry) CandidateVerifier::Buffer {
    u8 bytes[ReadChunk];
};
static_assert((FileCount + 1) * sizeof(FsDirectoryEntry) <= ReadChunk);

CandidateVerifier::CandidateVerifier() = default;
CandidateVerifier::~CandidateVerifier() { releaseResources(); }

void CandidateVerifier::releaseResources() {
    if (file_open_) {
        fsFileClose(&file_);
        file_open_ = false;
    }
    if (directory_open_) {
        fsDirClose(&directory_);
        directory_open_ = false;
    }
    file_ = {};
    directory_ = {};
    buffer_.reset();
    filesystem_ = nullptr;
    manifest_ = nullptr;
}

void CandidateVerifier::reset() {
    releaseResources();
    hash_ = {};
    state_ = State::Idle;
    result_ = 0;
    processed_ = 0;
    total_ = 0;
    file_offset_ = 0;
    file_index_ = 0;
}

CandidateVerifier::State CandidateVerifier::fail(Result result) {
    releaseResources();
    result_ = R_FAILED(result) ? result : InvalidPackage;
    state_ = State::Failed;
    return state_;
}

Result CandidateVerifier::validateManifest(const CandidateManifest& manifest) {
    if (manifest.program_id != ProgramId || !manifest.package_path ||
        !nonzero(manifest.main_build_id, sizeof(manifest.main_build_id)) ||
        !nonzero(manifest.original_main_header_sha256, SHA256_HASH_SIZE) ||
        !nonzero(manifest.original_npdm_sha256, SHA256_HASH_SIZE) ||
        !manifest.original_npdm_size || manifest.original_npdm_size > 0x2000) {
        return InvalidPackage;
    }
    u64 sum = 0;
    for (size_t index = 0; index < FileCount; ++index) {
        const CandidateFile& entry = manifest.files[index];
        if (!entry.name || std::strcmp(entry.name, Names[index]) ||
            !entry.size || entry.size > MaximumFileSize ||
            !nonzero(entry.sha256, SHA256_HASH_SIZE) ||
            sum > MaximumTotalSize - entry.size) {
            return InvalidPackage;
        }
        sum += entry.size;
    }
    const CandidateFile& policy = manifest.files[1];
    if (policy.size != manifest.original_npdm_size ||
        std::memcmp(policy.sha256, manifest.original_npdm_sha256, SHA256_HASH_SIZE)) {
        return InvalidPackage;
    }
    total_ = sum;
    return 0;
}

Result CandidateVerifier::validateDirectory() {
    Result rc = fsFsOpenDirectory(filesystem_, "/",
        FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles, &directory_);
    if (R_FAILED(rc)) return rc;
    directory_open_ = true;
    s64 declared_count = 0;
    rc = fsDirGetEntryCount(&directory_, &declared_count);
    if (R_FAILED(rc)) return rc;
    if (declared_count != static_cast<s64>(FileCount)) return InvalidPackage;

    bool seen[FileCount] = {};
    size_t total = 0;
    auto* entries = reinterpret_cast<FsDirectoryEntry*>(buffer_->bytes);
    // A service may paginate even with a larger destination. Six nonempty
    // reads plus one EOF read is the maximum useful sequence for this package.
    for (size_t request = 0; request <= FileCount; ++request) {
        s64 count = 0;
        rc = fsDirRead(&directory_, &count, FileCount + 1, entries);
        if (R_FAILED(rc)) return rc;
        if (count < 0 || count > static_cast<s64>(FileCount + 1)) return InvalidPackage;
        if (!count) {
            if (total != FileCount) return InvalidPackage;
            fsDirClose(&directory_);
            directory_open_ = false;
            return 0;
        }
        if (static_cast<u64>(count) > FileCount - total) return InvalidPackage;
        for (s64 entry = 0; entry < count; ++entry) {
            const FsDirectoryEntry& row = entries[entry];
            if (!std::memchr(row.name, '\0', sizeof(row.name)) ||
                row.type != FsDirEntryType_File || row.file_size <= 0) return InvalidPackage;
            size_t index = 0;
            for (; index < FileCount; ++index) {
                if (!std::strcmp(row.name, Names[index])) break;
            }
            if (index == FileCount || seen[index] ||
                static_cast<u64>(row.file_size) != manifest_->files[index].size) return InvalidPackage;
            seen[index] = true;
            ++total;
        }
    }
    return InvalidPackage;
}

Result CandidateVerifier::start(FsFileSystem* filesystem, const CandidateManifest& manifest) {
    // Failed or completed attempts require an explicit reset. A duplicate
    // start cannot discard a currently owned read or silently retry a failure.
    if (state_ != State::Idle) return InvalidPackage;
    if (!filesystem) {
        fail(InvalidPackage);
        return result_;
    }
    Result rc = validateManifest(manifest);
    if (R_FAILED(rc)) {
        fail(rc);
        return result_;
    }
    buffer_.reset(new (std::nothrow) Buffer);
    if (!buffer_) {
        fail(OutOfMemory);
        return result_;
    }
    filesystem_ = filesystem;
    manifest_ = &manifest;
    rc = validateDirectory();
    if (R_FAILED(rc)) {
        fail(rc);
        return result_;
    }
    state_ = State::Busy;
    return 0;
}

Result CandidateVerifier::openCurrentFile() {
    char filename[sizeof("/main.npdm")] = {};
    filename[0] = '/';
    std::strcpy(filename + 1, Names[file_index_]);
    Result rc = fsFsOpenFile(filesystem_, filename, FsOpenMode_Read, &file_);
    if (R_FAILED(rc)) return rc;
    file_open_ = true;
    s64 size = 0;
    rc = fsFileGetSize(&file_, &size);
    if (R_FAILED(rc)) return rc;
    if (size <= 0 || static_cast<u64>(size) != manifest_->files[file_index_].size) return InvalidPackage;
    file_offset_ = 0;
    sha256ContextCreate(&hash_);
    return 0;
}

CandidateVerifier::State CandidateVerifier::step() {
    if (state_ != State::Busy) return state_;
    if (!file_open_) {
        const Result rc = openCurrentFile();
        if (R_FAILED(rc)) return fail(rc);
    }
    const CandidateFile& expected = manifest_->files[file_index_];
    const u64 remaining = expected.size - file_offset_;
    const size_t requested = remaining < ReadChunk ? static_cast<size_t>(remaining) : ReadChunk;
    u64 read = 0;
    Result rc = fsFileRead(&file_, file_offset_, buffer_->bytes, requested, FsReadOption_None, &read);
    if (R_FAILED(rc)) return fail(rc);
    if (read != requested) return fail(InvalidPackage);
    sha256ContextUpdate(&hash_, buffer_->bytes, requested);
    file_offset_ += requested;
    processed_ += requested;
    if (file_offset_ != expected.size) return state_;

    // Catch size changes during this read as well as truncated initial files.
    s64 final_size = 0;
    rc = fsFileGetSize(&file_, &final_size);
    if (R_FAILED(rc)) return fail(rc);
    if (final_size <= 0 || static_cast<u64>(final_size) != expected.size) return fail(InvalidPackage);
    u8 digest[SHA256_HASH_SIZE];
    sha256ContextGetHash(&hash_, digest);
    if (std::memcmp(digest, expected.sha256, sizeof(digest))) return fail(InvalidPackage);
    fsFileClose(&file_);
    file_open_ = false;
    file_ = {};
    file_offset_ = 0;
    ++file_index_;
    if (file_index_ == FileCount) {
        releaseResources();
        result_ = 0;
        state_ = State::Ready;
    }
    return state_;
}

} // namespace sloperina
