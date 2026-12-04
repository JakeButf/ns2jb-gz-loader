// SPDX-License-Identifier: GPL-2.0-only
#include "stage.hpp"
#include <switch.h>
#include <switch/crypto/sha256.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace sloperina_plugin {
namespace {
constexpr Result Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result IoError = MAKERESULT(Module_Libnx, LibnxError_IoError);
constexpr Result Conflict = MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized);
constexpr char PrivateDir[] = "sdmc:/kaihen/sloperina-test/";
constexpr char Current[] = "sdmc:/kaihen/sloperina-test/current.bin";
constexpr char Active[] = "sdmc:/kaihen/sloperina-test/layeredfs-active.bin";
constexpr char Destination[] = "sdmc:/kaihen/contents/0400486024dec000/exefs.nsp";
constexpr char Temp[] = "sdmc:/kaihen/contents/0400486024dec000/exefs.nsp.tmp";
constexpr char Backup[] = "sdmc:/kaihen/sloperina-test/layeredfs-previous.nsp";
constexpr u64 MaxPackage = 96ull * 1024 * 1024;
constexpr char BuildId[] = "33fa6c2c23848282a77e8b88a0a93f4887c55920000000000000000000000000";
struct FileSpec { const char* name; u64 size; const char* sha; };
constexpr FileSpec Pinned[] = {
    {"main", 40373353, "b35ae2153feceacda5e9072322324b9a93bac3283fa572955b84b5878ad790b9"},
    {"main.npdm", 1828, "1991747d18bc9f3cdc0e5dc9e63ff00a0a28e557b5771bc5b2f4d1b104226096"},
    {"rtld", 10521, "ecc7520952255e5749fe01d8726ecdec1e6ef69845cfd95f113109f79432d803"},
    {"sdk", 7834834, "133e67916e46792d24cb0b628a10a8df293387f23ea7ffbdb3d4582c57a61268"},
    {"subsdk0", 533397, "0b63d94da127456f7ecc9cf598f9896e235c3645386866348cdee05097ae0160"},
    {"subsdk1", 0, nullptr},
};
static_assert(sizeof(Pinned)/sizeof(Pinned[0]) == 6);
struct Descriptor {
    char magic[8];
    u32 version, size;
    u64 module_size;
    u8 module_sha[32], package_sha[32], build_id[32], reserved[40];
};
static_assert(sizeof(Descriptor) == 160);
struct Member { u64 begin, size; u8 expected[32]; };
alignas(16) u8 buffer[0x10000];

bool parseHex(const char* value, u8 (&out)[32]) {
    if (!value || std::strlen(value) != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        const auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c-'0';
            if (c >= 'a' && c <= 'f') return c-'a'+10;
            return -1;
        };
        int hi = digit(value[2*i]), lo = digit(value[2*i+1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<u8>((hi << 4) | lo);
    }
    return true;
}
std::string hexString(const u8 (&digest)[32]) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result(64, '0');
    for (size_t i = 0; i < 32; ++i) {
        result[2*i] = digits[digest[i] >> 4];
        result[2*i+1] = digits[digest[i] & 15];
    }
    return result;
}
u32 read32(const u8* p) { u32 v; std::memcpy(&v,p,4); return v; }
u64 read64(const u8* p) { u64 v; std::memcpy(&v,p,8); return v; }
bool exists(const char* path) { FILE* f = std::fopen(path,"rb"); if (!f) return false; std::fclose(f); return true; }
bool makeDir(const char* path) { return mkdir(path,0777) == 0 || errno == EEXIST; }
bool hashFile(const char* path, u64 limit, u8 (&out)[32], u64* length = nullptr) {
    FILE* f = std::fopen(path,"rb");
    if (!f) return false;
    Sha256Context sha; sha256ContextCreate(&sha);
    u64 size = 0; bool ok = true;
    for (;;) {
        size_t count = std::fread(buffer,1,sizeof(buffer),f);
        if (count) { size += count; if (size > limit) { ok = false; break; } sha256ContextUpdate(&sha,buffer,count); }
        if (count < sizeof(buffer)) { if (std::ferror(f)) ok = false; break; }
    }
    std::fclose(f);
    if (ok) { sha256ContextGetHash(&sha,out); if (length) *length = size; }
    return ok;
}
bool readDescriptor(Descriptor& value) {
    FILE* f = std::fopen(Current,"rb");
    if (!f) return false;
    bool ok = std::fread(&value,1,sizeof(value),f) == sizeof(value) && std::fgetc(f) == EOF;
    std::fclose(f);
    u8 build[32];
    if (!parseHex(BuildId,build)) return false;
    if (!ok || std::memcmp(value.magic,"SLPUPD1",8) || value.version != 1 ||
        value.size != sizeof(value) || value.module_size < 0x100 ||
        value.module_size > 16ull*1024*1024 || std::memcmp(value.build_id,build,32)) return false;
    for (u8 byte : value.reserved) if (byte) return false;
    return true;
}
bool parsePackage(FILE* source, u64 total, const Descriptor& descriptor, Member (&members)[6]) {
    if (total < 160 || std::fseek(source,0,SEEK_SET) || std::fread(buffer,1,160,source) != 160 ||
        std::memcmp(buffer,"PFS0",4) || read32(buffer+4) != 6) return false;
    const u32 string_size = read32(buffer+8);
    if (string_size == 0 || string_size > 4096 || 160ull+string_size > total) return false;
    u8 names[4096];
    if (std::fread(names,1,string_size,source) != string_size) return false;
    const u64 data = 160ull+string_size;
    u64 end = data;
    for (size_t i = 0; i < 6; ++i) {
        const u8* entry = buffer+16+24*i;
        const u64 offset = read64(entry), size = read64(entry+8);
        const u32 name_offset = read32(entry+16);
        const size_t name_size = std::strlen(Pinned[i].name)+1;
        const u64 begin = data+offset;
        if (read32(entry+20) || name_offset > string_size || name_size > string_size-name_offset ||
            std::memcmp(names+name_offset,Pinned[i].name,name_size) ||
            offset > total-data || begin < end || begin-end > 15 || begin%16 || size > total-begin) return false;
        u8 gap[16] = {};
        if (std::fseek(source,static_cast<long>(end),SEEK_SET) ||
            std::fread(gap,1,static_cast<size_t>(begin-end),source) != begin-end) return false;
        for (size_t j=0; j<begin-end; ++j) if (gap[j]) return false;
        if (i < 5 && size != Pinned[i].size) return false;
        if (i == 5 && size != descriptor.module_size) return false;
        members[i].begin = begin;
        members[i].size = size;
        if (i < 5) {
            if (!parseHex(Pinned[i].sha,members[i].expected)) return false;
        } else std::memcpy(members[i].expected,descriptor.module_sha,32);
        end = begin+size;
    }
    return end == total;
}
Result stage(const Descriptor& descriptor, u64& processed, u64& total) {
    const std::string source_path = std::string(PrivateDir)+hexString(descriptor.package_sha)+".nsp";
    FILE* source = std::fopen(source_path.c_str(),"rb");
    if (!source) return IoError;
    bool ok = std::fseek(source,0,SEEK_END) == 0;
    long length = ok ? std::ftell(source) : -1;
    if (length < 160 || static_cast<u64>(length) > MaxPackage) ok = false;
    Member members[6] = {};
    if (ok) ok = parsePackage(source,static_cast<u64>(length),descriptor,members);
    if (!ok || std::fseek(source,0,SEEK_SET)) { std::fclose(source); return Invalid; }
    total = static_cast<u64>(length);
    if (!makeDir("sdmc:/kaihen/contents") ||
        !makeDir("sdmc:/kaihen/contents/0400486024dec000")) {
        std::fclose(source); return IoError;
    }
    std::remove(Temp);
    FILE* target = std::fopen(Temp,"wb");
    if (!target) { std::fclose(source); return IoError; }
    Sha256Context whole, files[6]; sha256ContextCreate(&whole);
    for (auto& file : files) sha256ContextCreate(&file);
    u64 at = 0;
    while (at < total) {
        size_t want = static_cast<size_t>(total-at < sizeof(buffer) ? total-at : sizeof(buffer));
        if (std::fread(buffer,1,want,source) != want || std::fwrite(buffer,1,want,target) != want) {
            ok = false; break;
        }
        sha256ContextUpdate(&whole,buffer,want);
        for (size_t i = 0; i < 6; ++i) {
            const u64 begin = members[i].begin, end = begin+members[i].size;
            const u64 first = at > begin ? at : begin;
            const u64 last = at+want < end ? at+want : end;
            if (first < last) sha256ContextUpdate(&files[i],buffer+(first-at),last-first);
        }
        at += want; processed = at;
    }
    if (std::fflush(target) || fsync(fileno(target))) ok = false;
    if (std::fclose(target)) ok = false;
    std::fclose(source);
    if (!ok) { std::remove(Temp); return IoError; }
    u8 digest[32]; sha256ContextGetHash(&whole,digest);
    if (std::memcmp(digest,descriptor.package_sha,32)) ok = false;
    for (size_t i=0; i<6; ++i) {
        sha256ContextGetHash(&files[i],digest);
        if (std::memcmp(digest,members[i].expected,32)) ok = false;
    }
    u64 readback_size = 0;
    if (!hashFile(Temp,MaxPackage,digest,&readback_size) || readback_size != total ||
        std::memcmp(digest,descriptor.package_sha,32)) ok = false;
    if (!ok) { std::remove(Temp); return Invalid; }
    return 0;
}
bool marker(u8 (&digest)[32]) {
    FILE* f = std::fopen(Active,"rb");
    if (!f) return false;
    bool ok = std::fread(digest,1,32,f) == 32 && std::fgetc(f) == EOF;
    std::fclose(f);
    return ok;
}
Result publish(const Descriptor& descriptor) {
    const std::string marker_tmp = std::string(Active)+".tmp";
    const std::string marker_backup = std::string(Active)+".previous";
    FILE* f = std::fopen(marker_tmp.c_str(),"wb");
    bool ok = f && std::fwrite(descriptor.package_sha,1,32,f) == 32;
    if (f) {
        if (std::fflush(f)) ok = false;
        if (fsync(fileno(f))) ok = false;
        if (std::fclose(f)) ok = false;
    }
    if (!ok) { std::remove(marker_tmp.c_str()); return IoError; }
    const bool had_target = exists(Destination);
    if (had_target) {
        u8 expected[32], actual[32];
        if (!marker(expected) || !hashFile(Destination,MaxPackage,actual) ||
            std::memcmp(expected,actual,32)) { std::remove(marker_tmp.c_str()); return Conflict; }
        std::remove(Backup);
        if (std::rename(Destination,Backup)) { std::remove(marker_tmp.c_str()); return IoError; }
    }
    if (std::rename(Temp,Destination)) {
        if (had_target) std::rename(Backup,Destination);
        std::remove(marker_tmp.c_str());
        return IoError;
    }
    std::remove(marker_backup.c_str());
    const bool had_marker = std::rename(Active,marker_backup.c_str()) == 0;
    ok = (had_marker || errno == ENOENT) && std::rename(marker_tmp.c_str(),Active) == 0;
    if (!ok) {
        std::remove(Destination);
        if (had_target) std::rename(Backup,Destination);
        if (had_marker) std::rename(marker_backup.c_str(),Active);
        std::remove(marker_tmp.c_str());
        return IoError;
    }
    std::remove(marker_backup.c_str());
    return 0;
}
} // namespace

Result prepare(u64& processed, u64& total) {
    processed = total = 0;
    Descriptor descriptor = {};
    if (!readDescriptor(descriptor)) return Invalid;
    Result rc = stage(descriptor,processed,total);
    if (R_FAILED(rc)) return rc;
    rc = publish(descriptor);
    if (R_FAILED(rc)) std::remove(Temp);
    return rc;
}
Result cancel() {
    u8 expected[32], actual[32];
    if (!marker(expected)) return Invalid;
    if (!hashFile(Destination,MaxPackage,actual) || std::memcmp(expected,actual,32)) return Conflict;
    if (std::remove(Destination) || std::remove(Active)) return IoError;
    return 0;
}
bool armed() {
    u8 digest[32];
    return marker(digest) && exists(Destination);
}
} // namespace sloperina_plugin
