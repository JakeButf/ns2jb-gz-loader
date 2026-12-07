// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch.h>
#include <cstring>

namespace sloperina_profile {
struct FileSpec { const char* name; u64 size; const char* sha; };
struct Profile {
    const char* version;
    const char* build_id;
    const char* header_sha;
    u64 original_main_size;
    const char* original_main_sha;
    const char* original_sdk_sha;
    const char* patch_file;
    const char* patch_sha;
    FileSpec members[6];
};
constexpr char ModuleHash[] = "790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3";
constexpr char SdkMarker[] = "58bf36f4e28c82e1635d9f65c2aba4800bdac9ebdd2e130cfebd7f9c7fbe7fc7";
constexpr Profile Profiles[] = {
    {"1.0.0",
     "33fa6c2c23848282a77e8b88a0a93f4887c55920000000000000000000000000",
     "9f611e9d0f11c30289fc439a83b895347e48b1739693ab1c26685bb515af313d",
     29840183, "efe7b93dfacb091fa0948a92152fd014962a498e463114a924c265522397d990",
     "f9286045ed905d2dccb5f13323f0312b4fd108766bc61ecf4cea73b4207f218e",
     "oot-1.0.0.ips", "32ea32ea443932602645930ee398b68d023eb21ba34f003fd7c5ef515ace3b3a",
     {{"main", 40373353, "b35ae2153feceacda5e9072322324b9a93bac3283fa572955b84b5878ad790b9"},
      {"main.npdm", 1828, "1991747d18bc9f3cdc0e5dc9e63ff00a0a28e557b5771bc5b2f4d1b104226096"},
      {"rtld", 10521, "ecc7520952255e5749fe01d8726ecdec1e6ef69845cfd95f113109f79432d803"},
      {"sdk", 7834834, "133e67916e46792d24cb0b628a10a8df293387f23ea7ffbdb3d4582c57a61268"},
      {"subsdk0", 533397, "0b63d94da127456f7ecc9cf598f9896e235c3645386866348cdee05097ae0160"},
      {"subsdk1", 0, ModuleHash}}},
    {"1.1.1",
     "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348000000000000000000000000",
     "461114eb813f7c6faf73c15721f3ccaa57c6bec27855bf89accbe9d6c430f643",
     29953289, "7db9ddfda088c22d219ef13496decd7077c68cd67d4b37f53f4ac46a082768f2",
     "3ae3cd4cf340d72bdaba9e6f66016a74c1eae13737a5f7299375ed6654b9b1c5",
     "oot-1.1.1.ips", "45592265b2e5c834228b784f64150d0fad38c1315bd2f36c50f9f8e3e1f4a3de",
     {{"main", 40534332, "84e4c5e0b067116a6f5cb68dc4a53a61e9107a797fd86cfe5f927468c997fd56"},
      {"main.npdm", 1828, "94c154d83cbaca00d092958cc2b3a0494d7308fe49de8cb33ece7e9e67303ea7"},
      {"rtld", 10524, "219f25ef4a64a704e86dacfeb25d9e8977045f2145e629268b94baf34d5e0bbe"},
      {"sdk", 7833714, "d25b868a051fedd4c8d5f1055a4330586d36e82fbe49587ab1ed2350a7a43ce2"},
      {"subsdk0", 533396, "0d32c4bdbcfcfa1c4110c37eff18eaf70061a55090b7fedc741a2e37224065ba"},
      {"subsdk1", 0, ModuleHash}}},
};
static_assert(sizeof(Profiles) / sizeof(Profiles[0]) == 2);

inline bool decodeHex(const char* text, u8* out, size_t size) {
    if (!text || std::strlen(text) != size * 2) return false;
    for (size_t i = 0; i < size; ++i) {
        auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        };
        const int hi = digit(text[2*i]), lo = digit(text[2*i+1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<u8>((hi << 4) | lo);
    }
    return true;
}
inline const Profile* forBuild(const u8* build_id) {
    u8 expected[32];
    for (const Profile& profile : Profiles)
        if (decodeHex(profile.build_id, expected, sizeof(expected)) &&
            !std::memcmp(build_id, expected, sizeof(expected))) return &profile;
    return nullptr;
}
} // namespace sloperina_profile
