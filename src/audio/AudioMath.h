#pragma once

#include "core/Project.h"

#include <functional>
#include <vector>

namespace editroom {

struct Waveform {
    int peaksPerSecond = 100;
    std::vector<float> peaks;
};

Waveform waveformFromPcm(const float* interleaved, int frames, int rate, int peaksPerSecond = 100);
double envelopeDb(const Waveform& wf, double sourceStart, double sourceLength);
std::vector<std::pair<double, double>> activitySpans(const Project& project, const Uuid& track, const std::function<const Waveform*(const Clip&)>& waves);
double duckGain(const Project& project, const Track& track, double t, const std::function<const Waveform*(const Clip&)>& waves);

struct LoudnessResult { double lufs, peakDb, truePeakDb; };
std::optional<LoudnessResult> measureLoudness(const float* interleavedStereo48k, int frames);

struct PeakLimiter {
    struct Impl;
    explicit PeakLimiter(double ceilingDb);
    ~PeakLimiter();
    PeakLimiter(const PeakLimiter&) = delete;
    PeakLimiter& operator=(const PeakLimiter&) = delete;
    void process(float* interleaved, int frames);
    std::vector<float> flush();
    int latency() const;
    Impl* impl_ = nullptr;
};

struct MixInput {
    const float* samples = nullptr;
    int frames = 0;
    int rate = 48000;
    double start = 0, gain = 1, sourceStart = 0, speed = 1;
};
void mixStereo(float* dst, int frames, int rate, double time, const std::vector<MixInput>& inputs);

}  // namespace editroom
