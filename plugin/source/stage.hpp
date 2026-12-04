// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch/types.h>

namespace sloperina_plugin {
Result prepare(u64& processed, u64& total);
Result cancel();
bool armed();
} // namespace sloperina_plugin
