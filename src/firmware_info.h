#pragma once

#include "build_info.h"  // written by scripts/embed_page.py

// The version number of this firmware. Raise it for every release.
#define FW_VERSION "1.3.0"

namespace firmware {

constexpr const char* kVersion = FW_VERSION;
constexpr const char* kBuild = FW_BUILD;  // differs whenever the source code differs, even with the same version number

}  // namespace firmware
