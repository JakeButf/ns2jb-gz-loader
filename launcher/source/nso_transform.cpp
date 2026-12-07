// SPDX-License-Identifier: GPL-2.0-only
#include "nso_transform.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

extern "C" size_t ZSTD_decompress(void*, size_t, const void*, size_t);
extern "C" unsigned ZSTD_isError(size_t);

namespace nso_transform {
namespace {
using Bytes = std::vector<unsigned char>;
constexpr size_t Header = 0x100;
constexpr size_t MaxSegment = 128 * 1024 * 1024;
constexpr size_t MaxOutput = 96 * 1024 * 1024;
struct Segment {
    uint32_t offset, address, size, packed;
};
struct Record { uint32_t offset; Bytes data; };
uint32_t get32(const unsigned char* p) {
    uint32_t n; std::memcpy(&n, p, sizeof(n)); return n;
}
void put32(unsigned char* p, uint32_t n) { std::memcpy(p, &n, sizeof(n)); }
uint32_t be32(const unsigned char* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | p[3];
}
uint16_t be16(const unsigned char* p) { return (uint16_t(p[0]) << 8) | p[1]; }

bool records(const Bytes& patch, std::vector<Record>& out) {
    if (patch.size() < 9 || std::memcmp(patch.data(), "IPS32", 5)) return false;
    size_t at = 5;
    while (at + 4 <= patch.size()) {
        if (!std::memcmp(patch.data() + at, "EEOF", 4)) return at + 4 == patch.size();
        if (at + 6 > patch.size()) return false;
        Record row = {be32(patch.data() + at), {}};
        const size_t length = be16(patch.data() + at + 4);
        at += 6;
        if (length) {
            if (length > patch.size() - at) return false;
            row.data.assign(patch.begin() + at, patch.begin() + at + length);
            at += length;
        } else {
            if (at + 3 > patch.size()) return false;
            row.data.assign(be16(patch.data() + at), patch[at + 2]);
            at += 3;
        }
        if (row.offset < Header || row.data.empty() ||
            uint64_t(row.offset) + row.data.size() > 512ull * 1024 * 1024)
            return false;
        out.push_back(std::move(row));
    }
    return false;
}

bool decodeLz4(const unsigned char* input, size_t packed, Bytes& output) {
    size_t at = 0, written = 0;
    while (at < packed) {
        const unsigned char token = input[at++];
        auto length = [&](size_t n) -> size_t {
            if (n == 15) {
                unsigned char v;
                do {
                    if (at >= packed || n > MaxSegment - 255) return MaxSegment + 1;
                    v = input[at++]; n += v;
                } while (v == 255);
            }
            return n;
        };
        const size_t literal = length(token >> 4);
        if (literal > output.size() - written || literal > packed - at) return false;
        std::memcpy(output.data() + written, input + at, literal);
        at += literal; written += literal;
        if (at == packed) break;
        if (packed - at < 2) return false;
        const size_t distance = input[at] | (size_t(input[at + 1]) << 8);
        at += 2;
        const size_t match = length(token & 15) + 4;
        if (!distance || distance > written || match > output.size() - written) return false;
        for (size_t i = 0; i < match; ++i) output[written + i] = output[written + i - distance];
        written += match;
    }
    return written == output.size();
}

bool decode(const Bytes& raw, const Segment& segment, bool zbic, bool compressed,
            Bytes& decoded) {
    if (segment.size > MaxSegment || segment.offset < Header ||
        segment.offset > raw.size() || segment.packed > raw.size() - segment.offset)
        return false;
    decoded.resize(segment.size);
    const unsigned char* input = raw.data() + segment.offset;
    if (!compressed) {
        std::memcpy(decoded.data(), input, segment.size);
        return true;
    }
    if (!zbic) return decodeLz4(input, segment.packed, decoded);
    const size_t size = ZSTD_decompress(decoded.data(), decoded.size(), input, segment.packed);
    return !ZSTD_isError(size) && size == decoded.size();
}

void encodeLength(Bytes& out, size_t n) {
    while (n >= 255) { out.push_back(255); n -= 255; }
    out.push_back(static_cast<unsigned char>(n));
}
bool encodeLz4(const Bytes& input, Bytes& out) {
    constexpr uint32_t Empty = 0xffffffffu;
    std::array<uint32_t, 65536> table;
    table.fill(Empty);
    auto slot = [](uint32_t word) { return (word * 0x9e3779b1u) >> 16; };
    size_t at = 0, anchor = 0;
    while (input.size() >= 12 && at <= input.size() - 12) {
        const uint32_t word = get32(input.data() + at);
        const uint32_t key = slot(word), prior = table[key];
        table[key] = static_cast<uint32_t>(at);
        if (prior == Empty || at - prior > 65535 ||
            get32(input.data() + prior) != word) { ++at; continue; }
        size_t end = at + 4;
        while (end < input.size() - 5 && input[end] == input[prior + end - at]) ++end;
        const size_t literals = at - anchor, match = end - at - 4;
        const size_t token_at = out.size(); out.push_back(0);
        out[token_at] = static_cast<unsigned char>((std::min(literals, size_t(15)) << 4) |
                            std::min(match, size_t(15)));
        if (literals >= 15) encodeLength(out, literals - 15);
        out.insert(out.end(), input.begin() + anchor, input.begin() + at);
        const uint16_t distance = static_cast<uint16_t>(at - prior);
        out.push_back(distance & 0xff); out.push_back(distance >> 8);
        if (match >= 15) encodeLength(out, match - 15);
        at = end; anchor = at;
        if (at >= 2) table[slot(get32(input.data() + at - 2))] = static_cast<uint32_t>(at - 2);
    }
    const size_t literals = input.size() - anchor;
    out.push_back(static_cast<unsigned char>(std::min(literals, size_t(15)) << 4));
    if (literals >= 15) encodeLength(out, literals - 15);
    out.insert(out.end(), input.begin() + anchor, input.end());
    return out.size() <= MaxOutput;
}
} // namespace

bool main(const Bytes& original, const Bytes& patch, Bytes& output, Hash hash) {
    if (original.size() < Header || std::memcmp(original.data(), "NSO0", 4) ||
        get32(original.data() + 4) || get32(original.data() + 12) != 0xff)
        return false;
    std::vector<Record> changes;
    if (!records(patch, changes) || changes.empty()) return false;
    Segment parts[3] = {};
    for (size_t i = 0; i < 3; ++i) {
        const unsigned char* h = original.data() + 0x10 + i * 0x10;
        parts[i] = {get32(h), get32(h + 4), get32(h + 8),
                    get32(original.data() + 0x60 + i * 4)};
        if (parts[i].size > MaxSegment || parts[i].address > 512 * 1024 * 1024 ||
            (i && uint64_t(parts[i-1].address) + parts[i-1].size > parts[i].address))
            return false;
    }
    output.reserve(original.size() + 12 * 1024 * 1024);
    output.assign(original.begin(), original.begin() + Header);
    put32(output.data() + 12, (get32(output.data() + 12) & ~0x87u) | 0x38u);
    put32(output.data() + 12, get32(output.data() + 12) & ~0x40u);
    size_t offset = Header;
    for (size_t i = 0; i < 3; ++i) {
        Bytes decoded;
        if (!decode(original, parts[i], true, true, decoded)) return false;
        unsigned char digest[32];
        hash(digest, decoded.data(), decoded.size());
        if (std::memcmp(digest, original.data() + 0xa0 + i * 32, 32)) return false;
        const uint64_t end = i < 2 ? parts[i+1].address :
            uint64_t(parts[i].address) + parts[i].size + get32(original.data() + 0x3c);
        for (const Record& row : changes) {
            const uint64_t begin = uint64_t(row.offset) - Header;
            const uint64_t stop = begin + row.data.size();
            if (begin < parts[i].address && stop > parts[i].address) return false;
            if (begin >= parts[i].address && begin < end) {
                if (stop > end) return false;
                const size_t local = static_cast<size_t>(begin - parts[i].address);
                if (local + row.data.size() > MaxSegment) return false;
                if (local + row.data.size() > decoded.size())
                    decoded.resize(local + row.data.size(), 0);
                std::memcpy(decoded.data() + local, row.data.data(), row.data.size());
            }
        }
        hash(digest, decoded.data(), decoded.size());
        std::memcpy(output.data() + 0xa0 + i * 32, digest, 32);
        offset = (offset + 15) & ~size_t(15);
        if (output.size() < offset) output.resize(offset, 0);
        const size_t begin = output.size();
        if (!encodeLz4(decoded, output)) return false;
        const size_t encoded = output.size() - begin;
        const bool compressed = encoded < decoded.size();
        if (!compressed) {
            output.resize(begin);
            output.insert(output.end(), decoded.begin(), decoded.end());
        }
        if (output.size() > MaxOutput) return false;
        put32(output.data() + 0x10 + i * 0x10, static_cast<uint32_t>(begin));
        put32(output.data() + 0x18 + i * 0x10, static_cast<uint32_t>(decoded.size()));
        put32(output.data() + 0x60 + i * 4,
              static_cast<uint32_t>(compressed ? encoded : decoded.size()));
        if (compressed) put32(output.data() + 12, get32(output.data() + 12) | (1u << i));
        offset = output.size();
    }
    const uint32_t name_at = get32(original.data() + 0x1c);
    const uint32_t name_size = get32(original.data() + 0x2c);
    if (name_size && (name_at < Header || name_at > original.size() ||
                      name_size > original.size() - name_at)) return false;
    put32(output.data() + 0x1c, name_size ? static_cast<uint32_t>(output.size()) : 0);
    if (name_size) output.insert(output.end(), original.begin() + name_at,
                                 original.begin() + name_at + name_size);
    return output.size() <= MaxOutput;
}
} // namespace nso_transform
