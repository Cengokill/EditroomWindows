#include "audio/AudioMath.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace editroom {
namespace {

struct Biquad {
    double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    double run(double x) {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

struct TruePeak {
    static constexpr int half = 8;
    float left[16]{}, right[16]{};
    int head = 0;
    float phases[3][16]{};
    TruePeak() {
        for (int p = 0; p < 3; ++p) {
            double phase = (p + 1) / 4.0;
            double c[16], sum = 0;
            for (int j = -(half - 1); j <= half; ++j) {
                double x = phase - j;
                double sinc = std::sin(3.14159265358979323846 * x) / (3.14159265358979323846 * x);
                double w = 0.5 + 0.5 * std::cos(3.14159265358979323846 * x / (half + 0.5));
                c[j + (half - 1)] = sinc * w;
                sum += c[j + (half - 1)];
            }
            for (int j = 0; j < 16; ++j) phases[p][j] = (float)(c[j] / sum);
        }
    }
    float push(float l, float r) {
        left[head] = l;
        right[head] = r;
        head = (head + 1) % 16;
        int at = (head + half - 1) % 16;
        float peak = std::max(std::abs(left[at]), std::abs(right[at]));
        for (int p = 0; p < 3; ++p) {
            float a = 0, b = 0;
            for (int j = 0; j < 16; ++j) {
                int k = (head + j) % 16;
                a += phases[p][j] * left[k];
                b += phases[p][j] * right[k];
            }
            peak = std::max(peak, std::max(std::abs(a), std::abs(b)));
        }
        return peak;
    }
};

}  // namespace

Waveform waveformFromPcm(const float* interleaved, int frames, int rate, int peaksPerSecond) {
    Waveform wf;
    wf.peaksPerSecond = peaksPerSecond;
    int hop = std::max(1, rate / peaksPerSecond);
    for (int i = 0; i < frames; i += hop) {
        float peak = 0;
        int n = std::min(hop, frames - i);
        for (int s = 0; s < n; ++s) {
            int k = (i + s) * 2;
            peak = std::max(peak, std::max(std::abs(interleaved[k]), std::abs(interleaved[k + 1])));
        }
        wf.peaks.push_back(peak);
    }
    return wf;
}

double envelopeDb(const Waveform& wf, double sourceStart, double sourceLength) {
    if (wf.peaks.empty()) return -120;
    int lo = std::max(0, (int)(sourceStart * wf.peaksPerSecond));
    int hi = std::min((int)wf.peaks.size(), (int)((sourceStart + sourceLength) * wf.peaksPerSecond));
    double sum = 0;
    int n = 0;
    for (int i = lo; i < hi; ++i)
        if (wf.peaks[i] > 0.003) {
            sum += double(wf.peaks[i]) * wf.peaks[i];
            ++n;
        }
    if (!n) return -120;
    return 10 * std::log10(sum / n);
}

std::vector<std::pair<double, double>> activitySpans(const Project& project, const Uuid& track, const std::function<const Waveform*(const Clip&)>& waves) {
    std::vector<std::pair<double, double>> spans;
    const double step = 0.05;
    for (const Clip& c : project.clips) {
        if (c.trackID != track || c.kind != ClipKind::audio) continue;
        const Waveform* wf = waves(c);
        if (!wf || wf->peaks.empty()) continue;
        std::optional<double> open;
        for (double t = c.start; t < c.end(); t += step) {
            double src = c.sourceTime(t);
            int lo = std::max(0, (int)(src * wf->peaksPerSecond));
            int hi = std::min((int)wf->peaks.size() - 1, (int)(c.sourceTime(t + step) * wf->peaksPerSecond));
            float peak = 0;
            if (hi >= lo)
                for (int i = lo; i <= hi; ++i) peak = std::max(peak, wf->peaks[i]);
            bool active = double(peak) * dbToLinear(c.gainDB) * c.fadeGain(t) > 0.03;
            if (active && !open) open = t;
            if (!active && open) {
                spans.push_back({*open, t});
                open.reset();
            }
        }
        if (open) spans.push_back({*open, c.end()});
    }
    return spans;
}

double duckGain(const Project& project, const Track& track, double t, const std::function<const Waveform*(const Clip&)>& waves) {
    if (!track.duckUnder) return 1;
    auto spans = activitySpans(project, *track.duckUnder, waves);
    double low = dbToLinear(track.duckDB);
    const double attack = 0.05, release = 0.25;
    double g = 1;
    for (auto& s : spans) {
        if (t < s.first - attack || t > s.second + release) continue;
        double f = 0;
        if (t < s.first) f = (s.first - t) / attack;
        else if (t > s.second) f = (t - s.second) / release;
        g = std::min(g, low + (1 - low) * f);
    }
    return g;
}

std::optional<LoudnessResult> measureLoudness(const float* samples, int frames) {
    if (frames < 48000) return std::nullopt;
    Biquad shelfL{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585};
    Biquad hpL{1, -2, 1, -1.99004745483398, 0.99007225036621};
    Biquad shelfR = shelfL, hpR = hpL;
    TruePeak detector;
    const int step = 4800;
    std::vector<double> steps;
    double acc = 0;
    int count = 0;
    float peak = 0, truePeak = 0;
    for (int i = 0; i < frames; ++i) {
        float l = samples[i * 2], r = samples[i * 2 + 1];
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        truePeak = std::max(truePeak, detector.push(l, r));
        double x = hpL.run(shelfL.run(l));
        double y = hpR.run(shelfR.run(r));
        acc += x * x + y * y;
        if (++count == step) {
            steps.push_back(acc / step);
            acc = 0;
            count = 0;
        }
    }
    if (steps.size() < 4) return std::nullopt;
    std::vector<double> blocks;
    for (size_t k = 0; k + 3 < steps.size(); ++k) blocks.push_back((steps[k] + steps[k + 1] + steps[k + 2] + steps[k + 3]) / 4);
    auto lufs = [](double power) { return -0.691 + 10 * std::log10(std::max(power, 1e-12)); };
    std::vector<double> absolute;
    for (double b : blocks)
        if (lufs(b) > -70) absolute.push_back(b);
    if (absolute.empty()) return std::nullopt;
    double mean = 0;
    for (double b : absolute) mean += b;
    mean /= absolute.size();
    double gate = lufs(mean) - 10;
    double gated = 0;
    int n = 0;
    for (double b : absolute)
        if (lufs(b) > gate) {
            gated += b;
            ++n;
        }
    if (!n) return std::nullopt;
    auto db = [](float v) { return v > 0 ? 20 * std::log10(double(v)) : -120; };
    return LoudnessResult{lufs(gated / n), db(peak), db(std::max(truePeak, peak))};
}

struct PeakLimiter::Impl {
    float ceiling;
    TruePeak detector;
    static constexpr int ahead = 240;
    double release = std::exp(-1 / (0.08 * 48000));
    std::vector<float> delayL, delayR;
    int delayHead = 0, frame = 0, windowStart = 0, heldHead = 0;
    std::vector<std::pair<int, float>> window;
    std::vector<double> held;
    double heldSum = 0, gain = 1;
    explicit Impl(double ceilingDb) : ceiling((float)std::pow(10, ceilingDb / 20)) {
        int total = TruePeak::half + ahead;
        delayL.assign(total, 0);
        delayR.assign(total, 0);
        held.assign(ahead, 1);
        heldSum = ahead;
    }
    std::pair<float, float> step(float l, float r) {
        float peak = detector.push(l, r);
        float allowed = peak > ceiling ? ceiling / peak : 1;
        while ((int)window.size() > windowStart && window.back().second >= allowed) window.pop_back();
        window.push_back({frame, allowed});
        while (window[windowStart].first <= frame - (ahead + 1)) ++windowStart;
        if (windowStart > 512) {
            window.erase(window.begin(), window.begin() + windowStart);
            windowStart = 0;
        }
        ++frame;
        double low = window[windowStart].second;
        heldSum += low - held[heldHead];
        held[heldHead] = low;
        heldHead = (heldHead + 1) % (int)held.size();
        double target = std::min(1.0, heldSum / held.size());
        gain = target < gain ? target : target - (target - gain) * release;
        float outL = delayL[delayHead], outR = delayR[delayHead];
        delayL[delayHead] = l;
        delayR[delayHead] = r;
        delayHead = (delayHead + 1) % (int)delayL.size();
        float g = (float)gain;
        return {std::clamp(outL * g, -ceiling, ceiling), std::clamp(outR * g, -ceiling, ceiling)};
    }
};

PeakLimiter::PeakLimiter(double ceilingDb) : impl_(new Impl(ceilingDb)) {}
PeakLimiter::~PeakLimiter() { delete impl_; }
int PeakLimiter::latency() const { return TruePeak::half + 240; }
void PeakLimiter::process(float* interleaved, int frames) {
    for (int i = 0; i < frames; ++i) {
        auto [l, r] = impl_->step(interleaved[i * 2], interleaved[i * 2 + 1]);
        interleaved[i * 2] = l;
        interleaved[i * 2 + 1] = r;
    }
}
std::vector<float> PeakLimiter::flush() {
    std::vector<float> out(latency() * 2, 0);
    process(out.data(), latency());
    return out;
}

void mixStereo(float* dst, int frames, int rate, double time, const std::vector<MixInput>& inputs) {
    std::fill(dst, dst + frames * 2, 0.f);
    for (int i = 0; i < frames; ++i) {
        double t = time + double(i) / rate;
        for (auto& in : inputs) {
            if (!in.samples || t < in.start) continue;
            double src = in.sourceStart + (t - in.start) * in.speed;
            int idx = (int)(src * in.rate);
            if (idx < 0 || idx >= in.frames) continue;
            dst[i * 2] += in.samples[idx * 2] * (float)in.gain;
            dst[i * 2 + 1] += in.samples[idx * 2 + 1] * (float)in.gain;
        }
    }
}

}  // namespace editroom
