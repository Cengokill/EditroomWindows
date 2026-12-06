#pragma once

#include <optional>
#include <string>
#include <vector>

namespace editroom {

struct MusicAnalysis {
    double duration = 0, bpm = 0;
    std::vector<double> beats;
    int barPhase = 0;
};

std::optional<MusicAnalysis> detectTempo(const float* mono, int count, double rate);

struct ImageStats { double sharpness = 0, luma = 0; };
ImageStats measureImage(const uint8_t* rgba, int width, int height);

}  // namespace editroom
