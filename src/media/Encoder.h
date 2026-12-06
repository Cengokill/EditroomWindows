#pragma once

#include "core/ColorMath.h"

#include <functional>
#include <string>

namespace editroom {

struct EncodeRequest {
    int width = 0, height = 0, fpsNum = 25, fpsDen = 1;
    int videoBitrate = 2'000'000;
    bool hevc = false;
    std::vector<float> audio;  // stereo
    int audioRate = 48000;
};

// Streams frames to the encoder so a long export never holds every picture in memory.
// `frame(i, out)` fills picture i. `progress` returns false to cancel.
struct EncodeStream {
    int frameCount = 0;
    std::function<bool(int, Frame&)> frame;
    std::function<bool(double)> progress;
};

bool encodeMp4Stream(const std::string& path, const EncodeRequest& request, const EncodeStream& stream, std::string* error = nullptr);
bool encodeMp4(const std::string& path, const EncodeRequest& request, const std::vector<Frame>& frames, std::string* error = nullptr);
bool encodeWav(const std::string& path, const float* stereo, int frames, int rate, std::string* error = nullptr);

}  // namespace editroom
