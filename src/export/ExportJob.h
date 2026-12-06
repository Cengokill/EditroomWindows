#pragma once

#include "audio/Mixer.h"
#include "core/Project.h"
#include "render/CpuCompositor.h"

#include <functional>
#include <string>

namespace editroom {

struct ExportSettings {
    enum class Codec { h264, hevc };
    enum class Quality { high, web };
    enum class Shape { original, vertical, square, portrait };
    enum class Format { mp4, wav, fcpxml };
    Format format = Format::mp4;
    Codec codec = Codec::h264;
    Quality quality = Quality::high;
    Shape shape = Shape::original;
    std::optional<int> height;
    bool rangeOnly = false;
    bool includeAudio = true;
    std::optional<double> loudness;  // LUFS target; empty keeps the mix as is
    // Supplied by the caller: audio sources, text drawing and progress/cancel (return false to cancel).
    PcmLookup pcm;
    std::function<void(const Clip&, int, int, Frame&)> textRenderer;
    std::function<bool(double)> progress;
    int videoBitrate(int width, int height, double fps) const;
    void renderSize(const Project& project, int& width, int& height) const;
};

bool exportSequence(const Project& project, const ExportSettings& settings, const std::string& path, const FrameLookup& frames, std::string* error = nullptr);
std::string exportFcpxml(const Project& project, const std::string& title);

}  // namespace editroom
