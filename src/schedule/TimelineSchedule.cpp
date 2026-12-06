#include "schedule/TimelineSchedule.h"

#include <algorithm>
#include <cmath>

namespace editroom {

std::vector<PlacedLayer> layersAt(const Project& project, double t) {
    std::vector<PlacedLayer> layers;
    for (int ti = 0; ti < (int)project.videoTracks.size(); ++ti) {
        const Track& track = project.videoTracks[ti];
        if (track.hidden) continue;
        for (const Clip& clip : project.clips) {
            if (clip.trackID != track.id || clip.kind == ClipKind::audio) continue;
            double start = clip.start, end = clip.end();
            if (t < start || t >= end) continue;
            PlacedLayer layer;
            layer.clip = &clip;
            layer.trackIndex = ti;
            double o = 1;
            double ft = clampd(t, clip.start, clip.end());
            if (clip.fadeIn > 0) o = std::min(o, fadeApply(clip.inCurve(), (ft - clip.start) / clip.fadeIn));
            if (clip.fadeOut > 0) o = std::min(o, fadeApply(clip.outCurve(), (clip.end() - ft) / clip.fadeOut));
            if (clip.transitionIn && clip.transitionIn->kind != TransitionKind::wipe) {
                double p = clampd((t - clip.start) / std::max(1e-6, clip.transitionIn->duration), 0, 1);
                o *= p;
            }
            layer.opacity = clampd(o, 0, 1);
            if (clip.transitionIn && clip.transitionIn->kind == TransitionKind::wipe && t < clip.start + clip.transitionIn->duration) {
                double p = clampd((t - clip.start) / std::max(1e-6, clip.transitionIn->duration), 0, 1);
                layer.wipe = p * p * (3 - 2 * p);
            }
            layers.push_back(layer);
        }
    }
    return layers;
}

bool occludesCanvas(const Clip& clip, double opacity, double t) {
    if (opacity < 0.999 || clip.mask || clip.greenScreen || clip.dropShadow) return false;
    if (clip.transform && !clip.transform->isIdentity()) {
        auto tf = clip.transform->at(t - clip.start, clip.duration);
        if (std::abs(tf.rotation) > 1e-9) return false;  // a rotated picture leaves the corners of the canvas uncovered
        if (tf.scale < 1 - 1e-4) return false;
        double margin = (tf.scale - 1) / 2;
        if (std::abs(tf.x) > margin + 1e-4 || std::abs(tf.y) > margin + 1e-4) return false;
    }
    return clip.kind == ClipKind::solid || clip.kind == ClipKind::video || clip.kind == ClipKind::image;
}

PreviewSize previewSize(const Project& project) {
    double w = project.width, h = project.height;
    double s = std::min(1.0, 1920.0 / std::max(w, h));
    auto even = [](double v) { return std::max(2, (int)std::lround(v / 2) * 2); };
    return {even(w * s), even(h * s)};
}

}  // namespace editroom
