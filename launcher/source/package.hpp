// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch.h>

namespace package {
// Builds the private package from the console's installed OoT 1.0.0 CodeFS
// and the public module on SD, if no selection exists yet. Never uploads it.
bool ensure(Service* hen, const char*& error);
}
