#include "audio/Mixer.h"

#include <algorithm>
#include <cmath>

namespace editroom {

Mixer::Mixer(Project project, PcmLookup pcm) : project_(std::move(project)), pcm_(std::move(pcm)) {
    std::map<Uuid, Waveform> waves;
    for (const Clip& clip : project_.clips) {
        if (clip.kind != ClipKind::audio || !clip.assetID) continue;
        if (cache_.count(*clip.assetID)) continue;
        const MediaAsset* asset = project_.asset(clip.assetID);
        if (!asset || !pcm_) continue;
        cache_[*clip.assetID] = pcm_(*asset);
    }
    bool needsDuck = false;
    for (const Track& t : project_.audioTracks) needsDuck = needsDuck || t.duckUnder.has_value();
    if (!needsDuck) return;
    for (auto& [id, data] : cache_)
        if (data && data->frames() > 0) waves[id] = waveformFromPcm(data->samples.data(), data->frames(), data->rate);
    auto lookup = [&](const Clip& c) -> const Waveform* {
        if (!c.assetID) return nullptr;
        auto it = waves.find(*c.assetID);
        return it == waves.end() ? nullptr : &it->second;
    };
    for (const Track& t : project_.audioTracks)
        if (t.duckUnder) duck_[*t.duckUnder] = activitySpans(project_, *t.duckUnder, lookup);
}

double Mixer::duckAt(const Track& track, double t) const {
    if (!track.duckUnder) return 1;
    auto it = duck_.find(*track.duckUnder);
    if (it == duck_.end()) return 1;
    double low = dbToLinear(track.duckDB);
    const double attack = 0.05, release = 0.25;
    double g = 1;
    for (auto& s : it->second) {
        if (t < s.first - attack || t > s.second + release) continue;
        double f = 0;
        if (t < s.first) f = (s.first - t) / attack;
        else if (t > s.second) f = (t - s.second) / release;
        g = std::min(g, low + (1 - low) * f);
    }
    return g;
}

void Mixer::render(double t0, int frames, int rate, float* out, float* peakL, float* peakR) const {
    std::fill(out, out + (size_t)frames * 2, 0.f);
    for (const Clip& clip : project_.clips) {
        if (clip.kind != ClipKind::audio || !clip.playsSource() || !clip.assetID) continue;
        const Track* track = project_.track(clip.trackID);
        if (!track || !project_.isAudible(*track)) continue;
        auto found = cache_.find(*clip.assetID);
        if (found == cache_.end() || !found->second || found->second->frames() <= 1) continue;
        const PcmData& pcm = *found->second;
        const MediaAsset* asset = project_.asset(clip.assetID);
        int i0 = std::max(0, (int)std::ceil((clip.start - t0) * rate));
        int i1 = std::min(frames, (int)std::ceil((clip.end() - t0) * rate));
        if (i1 <= i0) continue;
        double base = dbToLinear(clip.gainDB + track->gainDB);
        bool ramped = clip.isRamped();
        double duck = 1;
        for (int i = i0; i < i1; ++i) {
            double t = t0 + double(i) / rate;
            if (((i - i0) & 255) == 0) duck = duckAt(*track, t);
            double src = ramped ? clip.sourceTime(t) : clip.sourceStart + (t - clip.start) * clip.speed;
            if (clip.playsBackwards() && asset) src = std::max(0.0, asset->duration - src);
            double pos = src * pcm.rate;
            int a = (int)pos;
            if (a < 0 || a >= pcm.frames()) continue;
            int b = std::min(pcm.frames() - 1, a + 1);
            float f = (float)(pos - a);
            float gain = (float)(base * duck * clip.fadeGain(t));
            out[i * 2] += (pcm.samples[a * 2] * (1 - f) + pcm.samples[b * 2] * f) * gain;
            out[i * 2 + 1] += (pcm.samples[a * 2 + 1] * (1 - f) + pcm.samples[b * 2 + 1] * f) * gain;
        }
    }
    if (peakL || peakR) {
        float l = 0, r = 0;
        for (int i = 0; i < frames; ++i) {
            l = std::max(l, std::abs(out[i * 2]));
            r = std::max(r, std::abs(out[i * 2 + 1]));
        }
        if (peakL) *peakL = l;
        if (peakR) *peakR = r;
    }
}

std::vector<float> mixdown(const Project& project, const PcmLookup& pcm, double from, double to, const std::function<bool(double)>& progress) {
    const int rate = 48000;
    int total = std::max(0, (int)std::ceil((to - from) * rate));
    std::vector<float> out((size_t)total * 2, 0.f);
    Mixer mixer(project, pcm);
    const int block = 4800;
    for (int at = 0; at < total; at += block) {
        int n = std::min(block, total - at);
        mixer.render(from + double(at) / rate, n, rate, out.data() + (size_t)at * 2);
        if (progress && !progress(double(at) / std::max(1, total))) return {};
    }
    return out;
}

}  // namespace editroom
