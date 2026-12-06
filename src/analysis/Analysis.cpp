#include "analysis/Analysis.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace editroom {
namespace {

void fft(std::vector<std::complex<double>>& a) {
    int n = (int)a.size();
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        double ang = -2 * 3.14159265358979323846 / len;
        std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<double> w(1);
            for (int j = 0; j < len / 2; ++j) {
                auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

}  // namespace

std::optional<MusicAnalysis> detectTempo(const float* mono, int count, double rate) {
    const int n = 1024, hop = 512;
    if (count < n * 8 || count < rate * 6) return std::nullopt;
    int frames = (count - n) / hop;
    std::vector<float> flux(frames), window(n);
    for (int i = 0; i < n; ++i) window[i] = (float)(0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * i / (n - 1)));
    std::vector<double> prev(n / 2, 0);
    for (int f = 0; f < frames; ++f) {
        std::vector<std::complex<double>> a(n);
        for (int i = 0; i < n; ++i) a[i] = mono[f * hop + i] * window[i];
        fft(a);
        double total = 0;
        for (int k = 1; k < n / 2; ++k) {
            double mag = std::abs(a[k]);
            double v = std::log1p(100 * mag);
            double d = v - prev[k];
            if (d > 0) total += d;
            prev[k] = v;
        }
        flux[f] = (float)total;
    }
    double fps = rate / hop;
    int radius = std::max(1, (int)(fps * 0.25));
    std::vector<float> env(frames);
    for (int i = 0; i < frames; ++i) {
        int lo = std::max(0, i - radius), hi = std::min(frames, i + radius + 1);
        double m = 0;
        for (int k = lo; k < hi; ++k) m += flux[k];
        m /= (hi - lo);
        env[i] = std::max(0.f, flux[i] - (float)m);
    }
    double bestBpm = 120, best = -1e300;
    for (int bpm10 = 700; bpm10 <= 1800; bpm10 += 2) {
        double bpm = bpm10 / 10.0;
        double lag = 60 / bpm * fps;
        int l0 = (int)lag;
        float frac = (float)(lag - l0);
        if (l0 + 1 >= frames) continue;
        double s = 0;
        int c = 0;
        for (int i = 0; i < frames - l0 - 1; ++i) {
            float v = env[i + l0] * (1 - frac) + env[i + l0 + 1] * frac;
            s += env[i] * v;
            ++c;
        }
        double octave = std::log2(bpm / 120);
        double weighted = s / std::max(1, c) * std::exp(-0.5 * octave * octave / (0.9 * 0.9));
        if (weighted > best) {
            best = weighted;
            bestBpm = bpm;
        }
    }
    MusicAnalysis out;
    out.duration = count / rate;
    out.bpm = bestBpm;
    double period = 60 / bestBpm;
    for (double t = 0; t < out.duration; t += period) out.beats.push_back(t);
    return out;
}

ImageStats measureImage(const uint8_t* rgba, int width, int height) {
    double sum = 0, sharp = 0;
    int n = width * height;
    for (int i = 0; i < n; ++i) {
        double y = 0.2126 * rgba[i * 4] + 0.7152 * rgba[i * 4 + 1] + 0.0722 * rgba[i * 4 + 2];
        sum += y;
    }
    double mean = n ? sum / n : 0;
    for (int y = 1; y < height - 1; ++y)
        for (int x = 1; x < width - 1; ++x) {
            auto Y = [&](int px, int py) {
                const uint8_t* p = rgba + (py * width + px) * 4;
                return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            };
            double lap = Y(x, y) * 4 - Y(x - 1, y) - Y(x + 1, y) - Y(x, y - 1) - Y(x, y + 1);
            sharp += lap * lap;
        }
    return {n > 1 ? sharp / n : 0, mean};
}

}  // namespace editroom
