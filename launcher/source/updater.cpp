// SPDX-License-Identifier: GPL-2.0-only
#include "updater.hpp"
#include <switch/crypto/sha256.h>
#include <switch/runtime/devices/socket.h>
#include <switch/services/ssl.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace updater {
namespace {
constexpr char Host[] = "raw.githubusercontent.com";
constexpr char Root[] = "/JakeButf/ns2jb-gz-loader/main/updates/official/";
constexpr char Directory[] = "sdmc:/kaihen/sloperina-gz/";
constexpr char VersionPath[] = "sdmc:/kaihen/sloperina-gz/update-version.txt";
constexpr char LauncherPath[] = "sdmc:/switch/sloperina-gz.nro";
constexpr u64 BuiltVersion = 20261207030000ull;
constexpr size_t MaxManifest = 2048;
constexpr size_t MaxModule = 16 * 1024 * 1024;
constexpr size_t MaxPatch = 4096;
constexpr size_t MaxLauncher = 4 * 1024 * 1024;
bool sd_ready = false;

bool ensureSd() {
    if (sd_ready) return true;
    sd_ready = fsdevGetDeviceFileSystem("sdmc") || R_SUCCEEDED(fsdevMountSdmc());
    return sd_ready;
}

bool hex(const char* text, u8* out, size_t length) {
    if (std::strlen(text) != length * 2) return false;
    for (size_t i = 0; i < length; ++i) {
        const auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        };
        int a = digit(text[i * 2]), b = digit(text[i * 2 + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = static_cast<u8>((a << 4) | b);
    }
    return true;
}

bool hashMatches(const std::vector<u8>& bytes, const Artifact& artifact) {
    if (bytes.size() != artifact.size) return false;
    u8 actual[32];
    sha256CalculateHash(actual, bytes.data(), bytes.size());
    return std::memcmp(actual, artifact.sha256, sizeof(actual)) == 0;
}

bool parseNumber(const std::string& text, u64& value) {
    if (text.empty() || text.size() > 20) return false;
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9' || value > (UINT64_MAX - (c - '0')) / 10) return false;
        value = value * 10 + (c - '0');
    }
    return true;
}

bool parseManifest(const std::vector<u8>& bytes, Manifest& out) {
    if (bytes.empty() || bytes.size() > MaxManifest || bytes.back() != '\n') return false;
    const std::string data(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (data.find('\r') != std::string::npos || data.find('\0') != std::string::npos) return false;
    const char* names[] = {"SLOPERINA-OFFICIAL-1", "version", "module_size", "module_sha256",
                           "patch_100_size", "patch_100_sha256", "patch_111_size",
                           "patch_111_sha256", "launcher_size", "launcher_sha256"};
    std::string lines[10];
    size_t begin = 0;
    for (size_t i = 0; i < 10; ++i) {
        size_t end = data.find('\n', begin);
        if (end == std::string::npos) return false;
        lines[i] = data.substr(begin, end - begin);
        begin = end + 1;
    }
    if (begin != data.size() || lines[0] != names[0]) return false;
    for (size_t i = 1; i < 10; ++i) {
        const std::string prefix = std::string(names[i]) + "=";
        if (lines[i].compare(0, prefix.size(), prefix) != 0) return false;
        lines[i].erase(0, prefix.size());
    }
    Manifest value;
    if (!parseNumber(lines[1], value.version) ||
        !parseNumber(lines[2], value.module.size) || !hex(lines[3].c_str(), value.module.sha256, 32) ||
        !parseNumber(lines[4], value.patch_100.size) || !hex(lines[5].c_str(), value.patch_100.sha256, 32) ||
        !parseNumber(lines[6], value.patch_111.size) || !hex(lines[7].c_str(), value.patch_111.sha256, 32) ||
        !parseNumber(lines[8], value.launcher.size) || !hex(lines[9].c_str(), value.launcher.sha256, 32)) return false;
    if (value.version < BuiltVersion ||
        value.module.size < 0x100 || value.module.size > MaxModule ||
        value.patch_100.size < 9 || value.patch_100.size > MaxPatch ||
        value.patch_111.size < 9 || value.patch_111.size > MaxPatch ||
        value.launcher.size < 0x100 || value.launcher.size > MaxLauncher) return false;
    out = value;
    return true;
}

class TlsGet {
public:
    bool start() {
        if (R_FAILED(socketInitializeDefault())) return false;
        socket_ready_ = true;
        if (R_FAILED(sslInitialize(3))) return false;
        ssl_ready_ = true;
        return R_SUCCEEDED(sslCreateContext(&context_, SslVersion_TlsV12 | SslVersion_TlsV13));
    }
    ~TlsGet() {
        if (serviceIsActive(&context_.s)) sslContextClose(&context_);
        if (ssl_ready_) sslExit();
        if (socket_ready_) socketExit();
    }
    bool get(const char* path, size_t limit, std::vector<u8>& body) {
        struct addrinfo hints = {}, *addresses = nullptr;
        hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(Host, "443", &hints, &addresses)) return false;
        int fd = -1;
        for (auto* address = addresses; address; address = address->ai_next) {
            fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
            if (fd >= 0 && connect(fd, address->ai_addr, address->ai_addrlen) == 0) break;
            if (fd >= 0) close(fd);
            fd = -1;
        }
        freeaddrinfo(addresses);
        if (fd < 0) return false;
        SslConnection connection = {};
        bool connected = false;
        bool ok = R_SUCCEEDED(sslContextCreateConnection(&context_, &connection));
        if (ok) {
            connected = true;
            ok = R_SUCCEEDED(sslConnectionSetOption(&connection, SslOptionType_DoNotCloseSocket, true));
        }
        if (ok) ok = R_SUCCEEDED(sslConnectionSetHostName(&connection, Host, sizeof(Host)));
        int returned_fd = -1;
        if (ok) {
            const int returned = socketSslConnectionSetSocketDescriptor(&connection, fd);
            ok = returned >= 0 || errno == ENOENT;
            if (returned >= 0 && returned != fd) returned_fd = returned;
        }
        if (ok) ok = R_SUCCEEDED(sslConnectionSetIoTimeout(&connection, 10000));
        if (ok) ok = R_SUCCEEDED(sslConnectionDoHandshake(&connection, nullptr, nullptr, nullptr, 0));
        if (ok) {
            std::string request = std::string("GET ") + path + " HTTP/1.1\r\nHost: " + Host +
                "\r\nUser-Agent: sloperina-gz-updater\r\nAccept: application/octet-stream\r\n"
                "Accept-Encoding: identity\r\nConnection: close\r\n\r\n";
            for (size_t at = 0; ok && at < request.size();) {
                u32 sent = 0;
                ok = R_SUCCEEDED(sslConnectionWrite(&connection, request.data() + at,
                    static_cast<u32>(request.size() - at), &sent)) && sent;
                at += sent;
            }
        }
        std::vector<u8> response;
        u8 chunk[0x4000];
        while (ok) {
            u32 got = 0;
            if (R_FAILED(sslConnectionRead(&connection, chunk, sizeof(chunk), &got))) { ok = false; break; }
            if (!got) break;
            if (response.size() + got > limit + 0x20000) { ok = false; break; }
            response.insert(response.end(), chunk, chunk + got);
        }
        if (connected) sslConnectionClose(&connection);
        if (returned_fd >= 0) close(returned_fd);
        close(fd);
        if (!ok) return false;
        const std::string marker = "\r\n\r\n";
        auto it = std::search(response.begin(), response.end(), marker.begin(), marker.end());
        if (it == response.end()) return false;
        size_t head = static_cast<size_t>(it - response.begin());
        if (head > 0x4000) return false;
        std::string headers(reinterpret_cast<char*>(response.data()), head);
        if (headers.compare(0, 12, "HTTP/1.1 200") != 0 &&
            headers.compare(0, 12, "HTTP/2.0 200") != 0) return false;
        size_t start = head + marker.size();
        if (headers.find("Transfer-Encoding: chunked") != std::string::npos ||
            headers.find("transfer-encoding: chunked") != std::string::npos) {
            size_t at = start;
            for (;;) {
                auto line = std::search(response.begin()+at, response.end(),
                                        marker.begin(), marker.begin()+2);
                if (line == response.end()) return false;
                size_t end = static_cast<size_t>(line-response.begin());
                if (end-at > 16 || end == at) return false;
                size_t size = 0;
                for (size_t i = at; i < end; ++i) {
                    char c = static_cast<char>(response[i]);
                    unsigned digit = c >= '0' && c <= '9' ? c-'0' :
                                     c >= 'a' && c <= 'f' ? c-'a'+10 :
                                     c >= 'A' && c <= 'F' ? c-'A'+10 : 16;
                    if (digit == 16 || size > (limit-digit)/16) return false;
                    size = size*16+digit;
                }
                at = end+2;
                if (size == 0) break;
                if (size > limit-body.size() || at+size+2 > response.size() ||
                    response[at+size] != '\r' || response[at+size+1] != '\n') return false;
                body.insert(body.end(), response.begin()+at, response.begin()+at+size);
                at += size+2;
            }
            return true;
        }
        if (response.size() - start > limit) return false;
        body.assign(response.begin() + start, response.end());
        return true;
    }
private:
    bool socket_ready_ = false, ssl_ready_ = false;
    SslContext context_ = {};
};

bool readFile(const std::string& path, size_t limit, std::vector<u8>& bytes) {
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    bool ok = std::fseek(file, 0, SEEK_END) == 0;
    long size = ok ? std::ftell(file) : -1;
    ok = size >= 0 && static_cast<size_t>(size) <= limit && std::fseek(file, 0, SEEK_SET) == 0;
    if (ok) {
        bytes.resize(static_cast<size_t>(size));
        ok = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
    }
    std::fclose(file);
    return ok;
}

bool writeFile(const std::string& path, const std::vector<u8>& bytes) {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    ok = std::fflush(file) == 0 && ok;
    std::fclose(file);
    return ok;
}

bool download(TlsGet& net, const char* name, const Artifact& artifact,
              size_t limit, std::vector<u8>& bytes) {
    const std::string path = std::string(Root) + name;
    return net.get(path.c_str(), limit, bytes) && hashMatches(bytes, artifact);
}

bool atomicReplace(const std::string& path, const std::vector<u8>& bytes) {
    const std::string temp = path + ".new";
    const std::string backup = path + ".previous";
    if (!writeFile(temp, bytes)) return false;
    std::vector<u8> check;
    if (!readFile(temp, bytes.size(), check) || check != bytes) return false;
    std::remove(backup.c_str());
    const bool existed = std::rename(path.c_str(), backup.c_str()) == 0;
    if (!existed && errno != ENOENT) return false;
    if (std::rename(temp.c_str(), path.c_str()) == 0) return true;
    if (existed) std::rename(backup.c_str(), path.c_str());
    return false;
}

void restorePrevious(const char* path) {
    const std::string backup = std::string(path) + ".previous";
    std::remove(path);
    std::rename(backup.c_str(), path);
}

bool fileMatches(const char* path, const Artifact& artifact, size_t limit) {
    std::vector<u8> bytes;
    return readFile(path, limit, bytes) && hashMatches(bytes, artifact);
}
} // namespace

bool newer(const Manifest& manifest) {
    ensureSd();
    u64 local = BuiltVersion;
    FILE* file = std::fopen(VersionPath, "rb");
    if (file) {
        char text[32] = {};
        if (std::fgets(text, sizeof(text), file)) {
            u64 stored = 0;
            if (parseNumber(std::string(text).substr(0, std::strcspn(text, "\r\n")), stored) &&
                stored > local) local = stored;
        }
        std::fclose(file);
    }
    if (manifest.version < local) return false;
    if (manifest.version > local) return true;
    const std::string module = std::string(Directory) + "subsdk1";
    const std::string patch_100 = std::string(Directory) + "oot-1.0.0.ips";
    const std::string patch_111 = std::string(Directory) + "oot-1.1.1.ips";
    return !fileMatches(module.c_str(), manifest.module, MaxModule) ||
           !fileMatches(patch_100.c_str(), manifest.patch_100, MaxPatch) ||
           !fileMatches(patch_111.c_str(), manifest.patch_111, MaxPatch) ||
           !fileMatches(LauncherPath, manifest.launcher, MaxLauncher);
}

bool check(Manifest& manifest, const char*& error) {
    error = "Could not reach the update manifest over HTTPS.";
    TlsGet net;
    if (!net.start()) return false;
    std::vector<u8> bytes;
    const std::string path = std::string(Root) + "stable.txt";
    if (!net.get(path.c_str(), MaxManifest, bytes)) return false;
    error = "The update manifest is invalid or incompatible.";
    return parseManifest(bytes, manifest);
}

bool install(const Manifest& manifest, const char*& error) {
    error = "Could not mount the SD card.";
    if (!ensureSd()) return false;
    TlsGet net;
    error = "Could not start HTTPS.";
    if (!net.start()) return false;
    std::vector<u8> module, patch_100, patch_111, launcher;
    error = "Sloperina download failed its SHA-256 check.";
    if (!download(net, "subsdk1", manifest.module, MaxModule, module) ||
        std::memcmp(module.data(), "NSO0", 4)) return false;
    error = "OoT 1.0.0 patch download failed its SHA-256 check.";
    if (!download(net, "oot-1.0.0.ips", manifest.patch_100, MaxPatch, patch_100) ||
        std::memcmp(patch_100.data(), "IPS32", 5)) return false;
    error = "OoT 1.1.1 patch download failed its SHA-256 check.";
    if (!download(net, "oot-1.1.1.ips", manifest.patch_111, MaxPatch, patch_111) ||
        std::memcmp(patch_111.data(), "IPS32", 5)) return false;
    error = "Launcher download failed its SHA-256 check.";
    if (!download(net, "sloperina-gz.nro", manifest.launcher, MaxLauncher, launcher) ||
        launcher.size() < 0x20 || std::memcmp(launcher.data()+0x10, "NRO0", 4)) return false;
    // The old private package remains on SD. package::ensure checks its
    // recorded module and patch hashes and rebuilds it on the next A press.
    const std::string module_path = std::string(Directory) + "subsdk1";
    const std::string patch_100_path = std::string(Directory) + "oot-1.0.0.ips";
    const std::string patch_111_path = std::string(Directory) + "oot-1.1.1.ips";
    struct Item { const char* path; const std::vector<u8>* bytes; };
    const Item items[] = {{module_path.c_str(), &module},
                          {patch_100_path.c_str(), &patch_100},
                          {patch_111_path.c_str(), &patch_111},
                          {LauncherPath, &launcher}};
    size_t replaced = 0;
    error = "Could not stage the official Sloperina files on SD.";
    for (; replaced < sizeof(items)/sizeof(items[0]); ++replaced) {
        if (!atomicReplace(items[replaced].path, *items[replaced].bytes)) {
            while (replaced) restorePrevious(items[--replaced].path);
            return false;
        }
    }
    const std::string version = std::to_string(manifest.version) + "\n";
    std::vector<u8> version_bytes(version.begin(), version.end());
    error = "Could not record the update version.";
    if (!atomicReplace(VersionPath, version_bytes)) {
        while (replaced) restorePrevious(items[--replaced].path);
        return false;
    }
    error = nullptr;
    return true;
}
} // namespace updater
