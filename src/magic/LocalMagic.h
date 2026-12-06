#pragma once

#include "core/History.h"

#include <string>

namespace editroom {

struct MagicResult {
    bool changed = false;
    std::string note;
};

MagicResult applyLocalMagic(Project& project, const std::string& request, double playhead);
const char* localBrainUnavailable();

}  // namespace editroom
