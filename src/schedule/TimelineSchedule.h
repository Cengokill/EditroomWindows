#pragma once

#include "core/Project.h"

namespace editroom {

struct PlacedLayer {
    const Clip* clip = nullptr;
    int trackIndex = 0;
    double opacity = 1;
    std::optional<double> wipe;
};

std::vector<PlacedLayer> layersAt(const Project& project, double t);
bool occludesCanvas(const Clip& clip, double opacity, double t);

struct PreviewSize { int width, height; };
PreviewSize previewSize(const Project& project);

}  // namespace editroom
