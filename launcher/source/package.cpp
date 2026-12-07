// SPDX-License-Identifier: GPL-2.0-only
#include "package.hpp"
#include "nso_transform.hpp"
#include <kaihen.h>
#include <switch/crypto/sha256.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

namespace package {
namespace {
constexpr u64 Program = 0x0400486024dec000ull;
constexpr char Directory[] = "sdmc:/kaihen/sloperina-gz/";
constexpr char ModulePath[] = "sdmc:/kaihen/sloperina-gz/subsdk1";
constexpr char CurrentPath[] = "sdmc:/kaihen/sloperina-gz/current.bin";
constexpr char TempPath[] = "sdmc:/kaihen/sloperina-gz/package.tmp";
constexpr char DescriptorTemp[] = "sdmc:/kaihen/sloperina-gz/current.bin.tmp";
constexpr char PatchPath[] = "sdmc:/kaihen/sloperina-gz/oot-1.0.0.ips";
constexpr char OriginalMainHash[] = "efe7b93dfacb091fa0948a92152fd014962a498e463114a924c265522397d990";
constexpr char OriginalSdkHash[] = "f9286045ed905d2dccb5f13323f0312b4fd108766bc61ecf4cea73b4207f218e";
constexpr char PatchHash[] = "32ea32ea443932602645930ee398b68d023eb21ba34f003fd7c5ef515ace3b3a";
constexpr char SdkMarker[] = "58bf36f4e28c82e1635d9f65c2aba4800bdac9ebdd2e130cfebd7f9c7fbe7fc7";
constexpr size_t HeaderSize = 208;
constexpr size_t MaxModule = 16 * 1024 * 1024;
constexpr size_t MaxPackage = 96 * 1024 * 1024;
constexpr char HeaderHash[] = "9f611e9d0f11c30289fc439a83b895347e48b1739693ab1c26685bb515af313d";
constexpr char ModuleHash[] = "790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3";
constexpr char BuildId[] = "33fa6c2c23848282a77e8b88a0a93f4887c55920000000000000000000000000";
struct Member {
    const char* name;
    u64 size;
    const char* hash;
};
constexpr Member Members[] = {
    {"main", 40373353, "b35ae2153feceacda5e9072322324b9a93bac3283fa572955b84b5878ad790b9"},
    {"main.npdm", 1828, "1991747d18bc9f3cdc0e5dc9e63ff00a0a28e557b5771bc5b2f4d1b104226096"},
    {"rtld", 10521, "ecc7520952255e5749fe01d8726ecdec1e6ef69845cfd95f113109f79432d803"},
    {"sdk", 7834834, "133e67916e46792d24cb0b628a10a8df293387f23ea7ffbdb3d4582c57a61268"},
    {"subsdk0", 533397, "0b63d94da127456f7ecc9cf598f9896e235c3645386866348cdee05097ae0160"},
    {"subsdk1", 0, ModuleHash},
};
static_assert(sizeof(Members) / sizeof(Members[0]) == 6);
struct Descriptor {
    char magic[8];
    u32 version, size;
    u64 module_size;
    u8 module_sha[32], package_sha[32], build_id[32], reserved[40];
};
static_assert(sizeof(Descriptor) == 160);
u8 buffer[0x10000];

bool decodeHex(const char* text, u8 (&out)[32]) {
    if (std::strlen(text) != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        };
        int hi = digit(text[2*i]), lo = digit(text[2*i+1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<u8>((hi << 4) | lo);
    }
    return true;
}

std::string hexString(const u8 (&digest)[32]) {
    constexpr char digits[] = "0123456789abcdef";
    std::string value(64, '0');
    for (size_t i = 0; i < 32; ++i) {
        value[2*i] = digits[digest[i] >> 4];
        value[2*i+1] = digits[digest[i] & 15];
    }
    return value;
}

void put32(u8* bytes, u32 value) { std::memcpy(bytes, &value, 4); }
void put64(u8* bytes, u64 value) { std::memcpy(bytes, &value, 8); }

bool readExact(FsFileSystem* fs, const char* name, void* out, u64 size) {
    FsFile file = {};
    if (R_FAILED(fsFsOpenFile(fs, name, FsOpenMode_Read, &file))) return false;
    s64 actual = 0;
    u64 got = 0;
    const bool ok = R_SUCCEEDED(fsFileGetSize(&file, &actual)) &&
        actual >= static_cast<s64>(size) &&
        R_SUCCEEDED(fsFileRead(&file, 0, out, size, FsReadOption_None, &got)) && got == size;
    fsFileClose(&file);
    return ok;
}

bool matchesGame(FsFileSystem* fs) {
    u8 main_header[0x100] = {}, npdm[1828] = {}, digest[32] = {}, expected[32] = {};
    if (!readExact(fs, "/main", main_header, sizeof(main_header)) ||
        std::memcmp(main_header, "NSO0", 4) ||
        !decodeHex(BuildId, expected) || std::memcmp(main_header+0x40, expected, 32)) return false;
    sha256CalculateHash(digest, main_header, sizeof(main_header));
    if (!decodeHex(HeaderHash, expected) || std::memcmp(digest, expected, 32) ||
        !readExact(fs, "/main.npdm", npdm, sizeof(npdm))) return false;
    sha256CalculateHash(digest, npdm, sizeof(npdm));
    return decodeHex(Members[1].hash, expected) && !std::memcmp(digest, expected, 32);
}

bool openGame(Service* hen, FsFileSystem& out) {
    Handle root = INVALID_HANDLE;
    if (R_FAILED(henGetLoaderRoot(hen, &root))) return false;
    Service loader = {};
    serviceCreate(&loader, root);
    loader.own_handle = false;
    bool found = false;
    for (u8 storage : {u8(NcmStorageId_BuiltInUser), u8(NcmStorageId_SdCard), u8(NcmStorageId_GameCard)}) {
        const struct { u8 attributes; u8 storage; u64 program; } request = {1, storage, Program};
        u8 info[0x1a4] = {};
        FsFileSystem fs = {};
        Result rc = serviceDispatchIn(&loader, 0, request,
            .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
            .buffers = {{info, sizeof(info)}},
            .out_num_objects = 1, .out_objects = &fs.s);
        if (R_FAILED(rc)) continue;
        if (matchesGame(&fs)) { out = fs; found = true; break; }
        fsFsClose(&fs);
    }
    svcCloseHandle(root);
    return found;
}

bool writePart(FILE* out, Sha256Context& whole, const void* bytes, size_t size) {
    if (std::fwrite(bytes, 1, size, out) != size) return false;
    sha256ContextUpdate(&whole, bytes, size);
    return true;
}

bool readSd(const char* path, size_t limit, std::vector<u8>& out) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    bool ok = std::fseek(file, 0, SEEK_END) == 0;
    const long length = ok ? std::ftell(file) : -1;
    ok = length > 0 && static_cast<size_t>(length) <= limit &&
         std::fseek(file, 0, SEEK_SET) == 0;
    if (ok) {
        out.resize(static_cast<size_t>(length));
        ok = std::fread(out.data(), 1, out.size(), file) == out.size();
    }
    std::fclose(file);
    return ok;
}

bool copyMain(FsFileSystem* fs, FILE* out, Sha256Context& whole) {
    FsFile file = {};
    if (R_FAILED(fsFsOpenFile(fs, "/main", FsOpenMode_Read, &file))) return false;
    s64 length = 0;
    bool ok = R_SUCCEEDED(fsFileGetSize(&file, &length)) && length == 29840183;
    std::vector<u8> original;
    if (ok) {
        original.resize(static_cast<size_t>(length));
        for (u64 at = 0; ok && at < original.size();) {
            const size_t want = static_cast<size_t>(original.size() - at < sizeof(buffer)
                ? original.size() - at : sizeof(buffer));
            u64 got = 0;
            ok = R_SUCCEEDED(fsFileRead(&file, at, original.data() + at, want,
                                       FsReadOption_None, &got)) && got == want;
            at += want;
        }
    }
    fsFileClose(&file);
    if (!ok) return false;
    u8 digest[32] = {}, expected[32] = {};
    sha256CalculateHash(digest, original.data(), original.size());
    if (!decodeHex(OriginalMainHash, expected) || std::memcmp(digest, expected, 32)) return false;
    std::vector<u8> patch;
    if (!readSd(PatchPath, 4096, patch)) return false;
    sha256CalculateHash(digest, patch.data(), patch.size());
    if (!decodeHex(PatchHash, expected) || std::memcmp(digest, expected, 32)) return false;
    std::vector<u8> result;
    if (!nso_transform::main(original, patch, result,
        [](u8 output[32], const void* data, size_t size) {
            sha256CalculateHash(output, data, size);
        })) return false;
    original.clear(); original.shrink_to_fit();
    if (result.size() != Members[0].size) return false;
    sha256CalculateHash(digest, result.data(), result.size());
    return decodeHex(Members[0].hash, expected) && !std::memcmp(digest, expected, 32) &&
           writePart(out, whole, result.data(), result.size());
}

bool copyGameFile(FsFileSystem* fs, const Member& member, FILE* out,
                  Sha256Context& whole) {
    if (!std::strcmp(member.name, "main")) return copyMain(fs, out, whole);
    FsFile file = {};
    const std::string name = std::string("/") + member.name;
    if (R_FAILED(fsFsOpenFile(fs, name.c_str(), FsOpenMode_Read, &file))) return false;
    s64 actual = 0;
    bool ok = R_SUCCEEDED(fsFileGetSize(&file, &actual)) && actual == static_cast<s64>(member.size);
    Sha256Context member_hash, original_hash;
    sha256ContextCreate(&member_hash);
    sha256ContextCreate(&original_hash);
    const bool sdk = !std::strcmp(member.name, "sdk");
    u8 marker[32] = {};
    if (sdk && !decodeHex(SdkMarker, marker)) ok = false;
    for (u64 at = 0; ok && at < member.size;) {
        const size_t want = static_cast<size_t>(member.size - at < sizeof(buffer)
            ? member.size - at : sizeof(buffer));
        u64 got = 0;
        ok = R_SUCCEEDED(fsFileRead(&file, at, buffer, want, FsReadOption_None, &got)) && got == want;
        if (ok) {
            sha256ContextUpdate(&original_hash, buffer, want);
            if (sdk && at == 0) std::memcpy(buffer + 0x40, marker, 32);
            ok = writePart(out, whole, buffer, want);
        }
        if (ok) { sha256ContextUpdate(&member_hash, buffer, want); at += want; }
    }
    fsFileClose(&file);
    u8 digest[32] = {}, expected[32] = {}, original_digest[32] = {};
    if (ok) {
        sha256ContextGetHash(&member_hash, digest);
        sha256ContextGetHash(&original_hash, original_digest);
    }
    const char* original_pin = sdk ? OriginalSdkHash : member.hash;
    return ok && decodeHex(original_pin, expected) &&
        !std::memcmp(original_digest, expected, 32) &&
        decodeHex(member.hash, expected) && !std::memcmp(digest, expected, 32);
}

bool copyModule(FILE* module, u64 size, FILE* out, Sha256Context& whole, u8 (&digest)[32]) {
    Sha256Context member_hash; sha256ContextCreate(&member_hash);
    bool ok = std::fseek(module, 0, SEEK_SET) == 0;
    for (u64 at = 0; ok && at < size;) {
        const size_t want = static_cast<size_t>(size - at < sizeof(buffer) ? size - at : sizeof(buffer));
        ok = std::fread(buffer, 1, want, module) == want && writePart(out, whole, buffer, want);
        if (ok) { sha256ContextUpdate(&member_hash, buffer, want); at += want; }
    }
    if (ok) sha256ContextGetHash(&member_hash, digest);
    u8 expected[32] = {};
    return ok && decodeHex(ModuleHash, expected) && !std::memcmp(digest, expected, 32);
}

bool hashFile(const char* path, u8 (&digest)[32], u64& size) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    Sha256Context sha; sha256ContextCreate(&sha);
    size = 0;
    bool ok = true;
    for (;;) {
        const size_t got = std::fread(buffer, 1, sizeof(buffer), file);
        if (got) { size += got; sha256ContextUpdate(&sha, buffer, got); }
        if (got < sizeof(buffer)) { if (std::ferror(file)) ok = false; break; }
    }
    std::fclose(file);
    if (ok) sha256ContextGetHash(&sha, digest);
    return ok && size <= MaxPackage;
}

bool buildPackage(FsFileSystem* fs, FILE* module, u64 module_size,
                  u8 (&package_sha)[32], u8 (&module_sha)[32], const char*& error) {
    u8 header[HeaderSize] = {};
    std::memcpy(header, "PFS0", 4);
    put32(header+4, 6);
    put32(header+8, HeaderSize-160);
    u64 cursor = HeaderSize;
    u32 name_offset = 0;
    for (size_t i = 0; i < 6; ++i) {
        cursor = (cursor + 15) & ~u64(15);
        const u64 size = i == 5 ? module_size : Members[i].size;
        put64(header+16+24*i, cursor-HeaderSize);
        put64(header+16+24*i+8, size);
        put32(header+16+24*i+16, name_offset);
        const size_t name_size = std::strlen(Members[i].name)+1;
        std::memcpy(header+160+name_offset, Members[i].name, name_size);
        name_offset += static_cast<u32>(name_size);
        cursor += size;
    }
    if (name_offset > HeaderSize-160 || cursor > MaxPackage) {
        error = "The private package would exceed its size limit.";
        return false;
    }
    std::remove(TempPath);
    FILE* out = std::fopen(TempPath, "wb");
    if (!out) { error = "Could not create the private package on SD."; return false; }
    Sha256Context whole; sha256ContextCreate(&whole);
    bool ok = writePart(out, whole, header, sizeof(header));
    u64 at = HeaderSize;
    for (size_t i = 0; ok && i < 6; ++i) {
        const u64 begin = HeaderSize + [header, i] {
            u64 value; std::memcpy(&value, header+16+24*i, 8); return value;
        }();
        const u8 zeros[16] = {};
        if (begin < at || begin-at > 15) { ok = false; break; }
        if (begin > at) ok = writePart(out, whole, zeros, static_cast<size_t>(begin-at));
        if (!ok) break;
        ok = i == 5 ? copyModule(module, module_size, out, whole, module_sha)
                    : copyGameFile(fs, Members[i], out, whole);
        at = begin + (i == 5 ? module_size : Members[i].size);
    }
    if (ok) { ok = std::fflush(out) == 0 && fsync(fileno(out)) == 0; }
    if (std::fclose(out)) ok = false;
    if (ok) sha256ContextGetHash(&whole, package_sha);
    u8 readback[32] = {};
    u64 readback_size = 0;
    if (ok) ok = hashFile(TempPath, readback, readback_size) &&
        readback_size == cursor && !std::memcmp(readback, package_sha, 32);
    if (!ok) {
        std::remove(TempPath);
        error = "The installed game, module, or SD package failed verification.";
    }
    return ok;
}

bool selectPackage(const u8 (&package_sha)[32], const u8 (&module_sha)[32],
                   u64 module_size, const char*& error) {
    const std::string path = std::string(Directory) + hexString(package_sha) + ".nsp";
    u8 existing_sha[32] = {};
    u64 existing_size = 0;
    FILE* existing = std::fopen(path.c_str(), "rb");
    if (existing) {
        std::fclose(existing);
        if (!hashFile(path.c_str(), existing_sha, existing_size) ||
            std::memcmp(existing_sha, package_sha, 32)) {
            std::remove(TempPath);
            error = "An existing private package has an unexpected hash.";
            return false;
        }
        std::remove(TempPath);
    } else if (std::rename(TempPath, path.c_str())) {
        std::remove(TempPath);
        error = "Could not publish the private package on SD.";
        return false;
    }
    Descriptor value = {};
    std::memcpy(value.magic, "SLPUPD1", 8);
    value.version = 1; value.size = sizeof(value); value.module_size = module_size;
    std::memcpy(value.module_sha, module_sha, 32);
    std::memcpy(value.package_sha, package_sha, 32);
    if (!decodeHex(BuildId, value.build_id)) return false;
    std::remove(DescriptorTemp);
    FILE* out = std::fopen(DescriptorTemp, "wb");
    if (!out) { error = "Could not create the private package selection."; return false; }
    bool ok = std::fwrite(&value, 1, sizeof(value), out) == sizeof(value) &&
        std::fflush(out) == 0 && fsync(fileno(out)) == 0;
    if (std::fclose(out)) ok = false;
    if (!ok || std::rename(DescriptorTemp, CurrentPath)) {
        std::remove(DescriptorTemp);
        error = "Could not select the private package on SD.";
        return false;
    }
    return true;
}
} // namespace

bool ensure(Service* hen, const char*& error) {
    error = "Could not mount the SD card.";
    if (!fsdevGetDeviceFileSystem("sdmc") && R_FAILED(fsdevMountSdmc())) return false;
    FsFileSystem game = {};
    error = "This loader requires an installed OoT 1.0.0 game.";
    if (!openGame(hen, game)) return false;
    FILE* selected = std::fopen(CurrentPath, "rb");
    if (selected) { std::fclose(selected); fsFsClose(&game); return true; }
    error = "Could not create the Sloperina directory on SD.";
    if (mkdir(Directory, 0777) != 0 && errno != EEXIST) { fsFsClose(&game); return false; }
    FILE* module = std::fopen(ModulePath, "rb");
    error = "The ZIP's Sloperina module is missing from SD.";
    if (!module) { fsFsClose(&game); return false; }
    bool ok = std::fseek(module, 0, SEEK_END) == 0;
    long length = ok ? std::ftell(module) : -1;
    ok = length >= 0x100 && static_cast<size_t>(length) <= MaxModule &&
        std::fseek(module, 0, SEEK_SET) == 0 && std::fread(buffer, 1, 4, module) == 4 &&
        std::memcmp(buffer, "NSO0", 4) == 0;
    if (!ok) {
        std::fclose(module); fsFsClose(&game);
        error = "The ZIP's Sloperina module is invalid.";
        return false;
    }
    u8 package_sha[32] = {}, module_sha[32] = {};
    ok = buildPackage(&game, module, static_cast<u64>(length), package_sha, module_sha, error);
    std::fclose(module);
    fsFsClose(&game);
    return ok && selectPackage(package_sha, module_sha, static_cast<u64>(length), error);
}
} // namespace package
