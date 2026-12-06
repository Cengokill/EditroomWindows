#pragma once

#include "core/Project.h"

#include <vector>

namespace editroom {

struct Rgb {
    double r, g, b;
};

struct GradeRecipe {
    double exposure = 0, contrast = 0, saturation = 0, temperature = 0, tint = 0, fade = 0;
    Rgb shadows{}, midtones{}, highlights{}, lift{};
    Rgb (*custom)(Rgb) = nullptr;
    Rgb apply(Rgb c) const;
};

struct BuiltInLook {
    static const GradeRecipe* named(const std::string& name);
};

struct CubeLut {
    int size = 0;
    std::vector<float> values;
    static std::optional<CubeLut> parse(std::string_view text);
    Rgb sample(Rgb c) const;
};

struct GradeBaker {
    static constexpr int dimension = 32;
    static std::optional<std::vector<float>> cube(const ColorGrade* grade, const CubeLut* fileLut);
};

Rgb applyHue(Rgb c, const HueSaturation& hs);
Rgb applyLevels(Rgb c, const LevelsAdjust& lv);
float chromaKeep(Rgb c, const ChromaKey& key);

struct SourceColor {
    static Rgb toRec709(SourceColorKind kind, Rgb encoded);
};

struct Frame {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    uint8_t* pixel(int x, int y) { return rgba.data() + (y * width + x) * 4; }
    const uint8_t* pixel(int x, int y) const { return rgba.data() + (y * width + x) * 4; }
};

}  // namespace editroom
