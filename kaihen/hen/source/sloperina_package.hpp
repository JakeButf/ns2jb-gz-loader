// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <memory>
extern "C" {
#include <switch/services/fs.h>
#include <switch/crypto/sha256.h>
}

namespace sloperina {

constexpr size_t FileCount = 6;
constexpr size_t ReadChunk = 0x10000;
constexpr u64 ProgramId = 0x0400486024dec000ull;

struct CandidateFile {
    const char* name;
    u64 size;
    u8 sha256[SHA256_HASH_SIZE];
};

// Generated locally from an independently verified private package. This is
// trusted, compiled-in metadata, not a format accepted from an IPC caller.
struct CandidateManifest {
    u64 program_id;
    u8 main_build_id[32];
    u8 original_main_header_sha256[SHA256_HASH_SIZE];
    u8 original_npdm_sha256[SHA256_HASH_SIZE];
    u64 original_npdm_size;
    const char* package_path;
    CandidateFile files[FileCount];
};

class CandidateVerifier {
  public:
    enum class State : u32 { Idle, Busy, Ready, Failed };

    CandidateVerifier();
    ~CandidateVerifier();
    CandidateVerifier(const CandidateVerifier&) = delete;
    CandidateVerifier& operator=(const CandidateVerifier&) = delete;
    CandidateVerifier(CandidateVerifier&&) = delete;
    CandidateVerifier& operator=(CandidateVerifier&&) = delete;

    // The caller keeps both the already-open package filesystem and manifest
    // alive. No path is reopened and the borrowed filesystem is never closed.
    // start validates exactly six directory records plus EOF using at most
    // seven bounded reads; step reads at most 64 KiB.
    Result start(FsFileSystem* filesystem, const CandidateManifest& manifest);
    State step();
    void reset();
    void close() { reset(); }

    State state() const { return state_; }
    Result result() const { return result_; }
    u64 processed() const { return processed_; }
    u64 total() const { return total_; }
    size_t fileIndex() const { return file_index_; }

  private:
    struct Buffer;
    Result validateManifest(const CandidateManifest& manifest);
    Result validateDirectory();
    Result openCurrentFile();
    State fail(Result result);
    void releaseResources();

    FsFileSystem* filesystem_ = nullptr;
    const CandidateManifest* manifest_ = nullptr;
    std::unique_ptr<Buffer> buffer_;
    FsDir directory_ = {};
    FsFile file_ = {};
    Sha256Context hash_ = {};
    State state_ = State::Idle;
    Result result_ = 0;
    u64 processed_ = 0;
    u64 total_ = 0;
    u64 file_offset_ = 0;
    size_t file_index_ = 0;
    bool directory_open_ = false;
    bool file_open_ = false;
};

} // namespace sloperina
