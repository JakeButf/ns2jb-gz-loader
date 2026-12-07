// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nso_transform {
using Hash = void (*)(unsigned char out[32], const void* data, size_t size);
bool main(const std::vector<unsigned char>& original,
          const std::vector<unsigned char>& patch,
          std::vector<unsigned char>& output, Hash hash);
}
