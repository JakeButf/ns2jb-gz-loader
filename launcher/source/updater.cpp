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
constexpr char Root[] = "/JakeButf/ns2jb-gz-loader/main/updates/";
constexpr char Directory[] = "sdmc:/kaihen/sloperina-test/";
constexpr char VersionPath[] = "sdmc:/kaihen/sloperina-test/update-version.txt";
constexpr char PluginPath[] = "sdmc:/kaihen/plugins/sloperina-loader.nso";
constexpr char LauncherPath[] = "sdmc:/switch/sloperina-test.nro";
constexpr u64 BuiltVersion = 2026120400ull;
constexpr size_t MaxManifest = 1024;
constexpr size_t MaxPlugin = 4 * 1024 * 1024;
constexpr size_t MaxModule = 16 * 1024 * 1024;
constexpr size_t MaxLauncher = 4 * 1024 * 1024;
constexpr size_t MaxPackage = 96 * 1024 * 1024;
bool sd_ready = false;

bool ensureSd() {
    if (sd_ready) return true;
    sd_ready = R_SUCCEEDED(fsdevMountSdmc());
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

std::string hexString(const u8* digest) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result(64, '0');
    for (size_t i = 0; i < 32; ++i) {
        result[i * 2] = digits[digest[i] >> 4];
        result[i * 2 + 1] = digits[digest[i] & 15];
    }
    return result;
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
    const char* names[] = {"SLOPERINA-UPDATE-2", "version", "plugin_size", "plugin_sha256",
                           "module_size", "module_sha256", "launcher_size", "launcher_sha256"};
    std::string lines[8];
    size_t begin = 0;
    for (size_t i = 0; i < 8; ++i) {
        size_t end = data.find('\n', begin);
        if (end == std::string::npos) return false;
        lines[i] = data.substr(begin, end - begin);
        begin = end + 1;
    }
    if (begin != data.size() || lines[0] != names[0]) return false;
    for (size_t i = 1; i < 8; ++i) {
        const std::string prefix = std::string(names[i]) + "=";
        if (lines[i].compare(0, prefix.size(), prefix) != 0) return false;
        lines[i].erase(0, prefix.size());
    }
    Manifest value;
    if (!parseNumber(lines[1], value.version) ||
        !parseNumber(lines[2], value.plugin.size) || !hex(lines[3].c_str(), value.plugin.sha256, 32) ||
        !parseNumber(lines[4], value.module.size) || !hex(lines[5].c_str(), value.module.sha256, 32) ||
        !parseNumber(lines[6], value.launcher.size) || !hex(lines[7].c_str(), value.launcher.sha256, 32)) return false;
    if (value.version < BuiltVersion || value.plugin.size < 0x100 || value.plugin.size > MaxPlugin ||
        value.module.size < 0x100 || value.module.size > MaxModule ||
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

u32 get32(const u8* p) { u32 n; std::memcpy(&n, p, 4); return n; }
u64 get64(const u8* p) { u64 n; std::memcpy(&n, p, 8); return n; }
void put64(u8* p, u64 n) { std::memcpy(p, &n, 8); }

bool packageUpdate(const std::vector<u8>& old, const std::vector<u8>& module,
                   std::vector<u8>& next, u8 digest[32]) {
    if (old.size() < 160 || std::memcmp(old.data(), "PFS0", 4) || get32(old.data()+4) != 6 ||
        module.size() < 0x100 || std::memcmp(module.data(), "NSO0", 4)) return false;
    size_t data = 160ull + get32(old.data()+8);
    if (data > old.size()) return false;
    constexpr const char* names[] = {"main", "main.npdm", "rtld", "sdk", "subsdk0", "subsdk1"};
    size_t end = data;
    size_t module_start = 0;
    for (size_t i = 0; i < 6; ++i) {
        const u8* entry = old.data() + 16 + 24*i;
        u64 offset = get64(entry), size = get64(entry+8);
        u32 name_offset = get32(entry+16);
        if (get32(entry+20) || name_offset >= data-160 ||
            offset > old.size()-data || size > old.size()-data-offset ||
            std::strlen(names[i]) + 1 > data-160-name_offset ||
            std::memcmp(old.data()+160+name_offset, names[i], std::strlen(names[i])+1)) return false;
        const size_t begin = data + static_cast<size_t>(offset);
        if (begin < end || begin-end > 15 || begin%16) return false;
        for (size_t gap=end; gap<begin; ++gap) if (old[gap]) return false;
        end = begin + static_cast<size_t>(size);
        if (i == 5) module_start = data + static_cast<size_t>(offset);
    }
    if (end != old.size() || module_start + module.size() > MaxPackage) return false;
    next.assign(old.begin(), old.begin()+module_start);
    next.insert(next.end(), module.begin(), module.end());
    put64(next.data()+16+5*24+8, module.size());
    sha256CalculateHash(digest, next.data(), next.size());
    return true;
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
    return manifest.version > local;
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
    std::vector<u8> plugin, module, launcher;
    error = "Loader download failed its SHA-256 check.";
    if (!download(net, "sloperina-loader.nso", manifest.plugin, MaxPlugin, plugin) || std::memcmp(plugin.data(), "NSO0", 4)) return false;
    error = "Sloperina download failed its SHA-256 check.";
    if (!download(net, "subsdk1", manifest.module, MaxModule, module) ||
        std::memcmp(module.data(), "NSO0", 4)) return false;
    error = "Launcher download failed its SHA-256 check.";
    if (!download(net, "sloperina-test.nro", manifest.launcher, MaxLauncher, launcher) ||
        launcher.size() < 0x20 || std::memcmp(launcher.data()+0x10, "NRO0", 4)) return false;
    // The current selection is a private archive assembled from the user's
    // game. Keep it on the console; only the public module is downloaded.
    std::vector<u8> descriptor;
    error = "No current local package selection was found.";
    if (!readFile(std::string(Directory)+"current.bin", 160, descriptor) || descriptor.size() != 160 ||
        std::memcmp(descriptor.data(), "SLPUPD1", 8)) return false;
    std::string old_path = std::string(Directory) + hexString(descriptor.data()+56) + ".nsp";
    std::vector<u8> old_package;
    error = "The current private game package could not be read.";
    if (!readFile(old_path, MaxPackage, old_package)) return false;
    u8 old_digest[32]; sha256CalculateHash(old_digest, old_package.data(), old_package.size());
    error = "The current private game package did not match its selection.";
    if (std::memcmp(old_digest, descriptor.data()+56, 32)) return false;
    std::vector<u8> next_package;
    u8 next_digest[32];
    error = "The local package could not be updated safely.";
    if (!packageUpdate(old_package, module, next_package, next_digest)) return false;
    old_package.clear(); old_package.shrink_to_fit();
    std::string next_path = std::string(Directory) + hexString(next_digest) + ".nsp";
    error = "Could not stage the updated private package.";
    std::vector<u8> check_package;
    FILE* existing = std::fopen(next_path.c_str(), "rb");
    if (existing) {
        std::fclose(existing);
        if (!readFile(next_path, MaxPackage, check_package) || check_package != next_package) return false;
    } else if (!writeFile(next_path, next_package)) return false;
    check_package.clear(); check_package.shrink_to_fit();
    if (!readFile(next_path, MaxPackage, check_package) || check_package != next_package) return false;
    check_package.clear(); check_package.shrink_to_fit();
    put64(descriptor.data()+16, module.size());
    std::memcpy(descriptor.data()+24, manifest.module.sha256, 32);
    std::memcpy(descriptor.data()+56, next_digest, 32);
    error = "Could not stage the updated loader.";
    if (!atomicReplace(PluginPath, plugin)) return false;
    error = "Could not select the updated Sloperina package.";
    if (!atomicReplace(std::string(Directory)+"current.bin", descriptor)) {
        restorePrevious(PluginPath);
        return false;
    }
    error = "Could not stage the updated launcher.";
    if (!atomicReplace(LauncherPath, launcher)) {
        restorePrevious("sdmc:/kaihen/sloperina-test/current.bin");
        restorePrevious(PluginPath);
        return false;
    }
    const std::string version = std::to_string(manifest.version) + "\n";
    std::vector<u8> version_bytes(version.begin(), version.end());
    error = "Could not record the update version.";
    if (!atomicReplace(VersionPath, version_bytes)) {
        restorePrevious(LauncherPath);
        restorePrevious("sdmc:/kaihen/sloperina-test/current.bin");
        restorePrevious(PluginPath);
        return false;
    }
    error = nullptr;
    return true;
}
} // namespace updater
