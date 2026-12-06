#pragma once

#include "core/ColorMath.h"
#include "schedule/TimelineSchedule.h"

#include <functional>

namespace editroom {

using FrameLookup = std::function<Frame(const MediaAsset&, double time)>;

class CpuCompositor {
public:
    // Draws a text clip into an RGBA frame (alpha = coverage). Set by the UI layer, which owns font rendering.
    std::function<void(const Clip&, int, int, Frame&)> textRenderer;
    Frame render(const Project& project, double t, int width, int height, const FrameLookup& frames) const;
};

Frame fitContain(const Frame& src, int width, int height, uint8_t br, uint8_t bg, uint8_t bb);

}  // namespace editroom
