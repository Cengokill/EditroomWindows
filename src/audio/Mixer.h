#pragma once

#include "audio/AudioMath.h"
#include "core/Project.h"

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace editroom {

struct PcmData {
    std::vector<float> samples;  // interleaved stereo
    int rate = 48000;
    int frames() const { return (int)(samples.size() / 2); }
};

using PcmLookup = std::function<std::shared_ptr<const PcmData>(const MediaAsset&)>;

// Offline and real-time stereo mixer over a project snapshot: clip gain, track gain, mute/solo, fades,
// speed (including ramps), reverse and ducking.
class Mixer {
public:
    Mixer(Project project, PcmLookup pcm);
    // Mixes `frames` frames at `rate` Hz starting at timeline time t0. Peaks are linear, before clipping.
    void render(double t0, int frames, int rate, float* out, float* peakL = nullptr, float* peakR = nullptr) const;
    const Project& project() const { return project_; }

private:
    Project project_;
    PcmLookup pcm_;
    std::map<Uuid, std::shared_ptr<const PcmData>> cache_;
    std::map<Uuid, std::vector<std::pair<double, double>>> duck_;
    double duckAt(const Track& track, double t) const;
};

// Mixes the whole project (or a time range) into one stereo buffer at 48 kHz.
std::vector<float> mixdown(const Project& project, const PcmLookup& pcm, double from, double to, const std::function<bool(double)>& progress = {});

}  // namespace editroom
