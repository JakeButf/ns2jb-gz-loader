// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <switch.h>
#include "../../plugin/source/profiles.hpp"

namespace package {
// Builds the private package from the detected OoT CodeFS and public module
// on SD when the existing selection is for another build. Never uploads it.
bool ensure(Service* hen, const sloperina_profile::Profile& profile, const char*& error);
}
