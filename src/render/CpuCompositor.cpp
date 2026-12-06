#include "render/CpuCompositor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>

namespace editroom {
namespace {

void blend(uint8_t* dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return;
    if (a == 255) {
        dst[0] = r;
        dst[1] = g;
        dst[2] = b;
        dst[3] = 255;
        return;
    }
    float af = a / 255.f;
    dst[0] = (uint8_t)std::lround(r * af + dst[0] * (1 - af));
    dst[1] = (uint8_t)std::lround(g * af + dst[1] * (1 - af));
    dst[2] = (uint8_t)std::lround(b * af + dst[2] * (1 - af));
    dst[3] = 255;
}

Rgb sampleCube(const std::vector<float>& cube, int n, Rgb c) {
    auto ch = [&](int r, int g, int b, int k) { return cube[((b * n + g) * n + r) * 4 + k]; };
    double scale = n - 1;
    auto sp = [&](double v) {
        double p = clampd(v, 0, 1) * scale;
        int i = std::min(n - 2, (int)p);
        return std::tuple<int, int, double>{i, i + 1, p - i};
    };
    auto [r0, r1, fr] = sp(c.r);
    auto [g0, g1, fg] = sp(c.g);
    auto [b0, b1, fb] = sp(c.b);
    Rgb o{};
    for (int k = 0; k < 3; ++k) {
        double c00 = ch(r0, g0, b0, k) * (1 - fr) + ch(r1, g0, b0, k) * fr;
        double c10 = ch(r0, g1, b0, k) * (1 - fr) + ch(r1, g1, b0, k) * fr;
        double c01 = ch(r0, g0, b1, k) * (1 - fr) + ch(r1, g0, b1, k) * fr;
        double c11 = ch(r0, g1, b1, k) * (1 - fr) + ch(r1, g1, b1, k) * fr;
        (&o.r)[k] = (c00 * (1 - fg) + c10 * fg) * (1 - fb) + (c01 * (1 - fg) + c11 * fg) * fb;
    }
    return o;
}

bool insideMask(const ClipMask& mask, double x, double y, int w, int h) {
    double cx = mask.x * w, cy = mask.y * h;
    double hw = std::max(1.0, mask.width * w) / 2, hh = std::max(1.0, mask.height * h) / 2;
    double dx = x - cx, dy = y - cy;
    double rad = mask.rotation * 3.14159265358979323846 / 180;
    double cs = std::cos(rad), sn = std::sin(rad);
    double lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;
    double radius = std::min(hw, hh) * clampd(mask.corners / 100, 0, 1);
    double ax = std::abs(lx), ay = std::abs(ly);
    double qx = std::max(0.0, ax - (hw - radius)), qy = std::max(0.0, ay - (hh - radius));
    bool inside = qx * qx + qy * qy <= radius * radius && ax <= hw && ay <= hh;
    if (mask.feather > 0) {
        double feather = mask.feather / 1080.0 * h;
        double edge = std::min(hw - ax, hh - ay);
        if (edge < feather && edge > -feather) inside = edge > 0;
    }
    return mask.keepOutside ? !inside : inside;
}

// Grade cubes are expensive to bake, so each thread keeps the last few. "lut:<path>" looks load a .cube file.
const std::vector<float>* bakedGrade(const ColorGrade& g) {
    thread_local std::map<std::string, std::optional<std::vector<float>>> cache;
    thread_local std::map<std::string, std::optional<CubeLut>> luts;
    char key[640];
    std::snprintf(key, sizeof(key), "%s|%.4g|%.4g|%.4g|%.4g|%.4g|%.4g|%.4g,%.4g|%.4g,%.4g|%.4g,%.4g|%.4g|%.4g|%.4g|%d", g.look ? g.look->c_str() : "", g.lookIntensity,
                  g.exposure, g.contrast, g.saturation, g.temperature, g.tint, g.shadows.x, g.shadows.y, g.midtones.x, g.midtones.y, g.highlights.x, g.highlights.y,
                  g.shadowsLevel, g.midtonesLevel, g.highlightsLevel, g.off ? 1 : 0);
    auto it = cache.find(key);
    if (it == cache.end()) {
        if (cache.size() > 24) cache.clear();
        const CubeLut* lut = nullptr;
        if (g.look && g.look->rfind("lut:", 0) == 0) {
            std::string path = g.look->substr(4);
            auto lit = luts.find(path);
            if (lit == luts.end()) {
                std::ifstream in(path);
                std::string text((std::istreambuf_iterator<char>(in)), {});
                lit = luts.emplace(path, CubeLut::parse(text)).first;
            }
            if (lit->second && lit->second->size > 1) lut = &*lit->second;
        }
        it = cache.emplace(key, GradeBaker::cube(&g, lut)).first;
    }
    return it->second ? &*it->second : nullptr;
}

}  // namespace

Frame fitContain(const Frame& src, int width, int height, uint8_t br, uint8_t bg, uint8_t bb) {
    Frame out;
    out.width = width;
    out.height = height;
    // Common case: the decoder already delivered the frame at the target size. Copy it, forcing opaque alpha.
    if (src.width == width && src.height == height && src.rgba.size() == (size_t)width * height * 4) {
        out.rgba = src.rgba;
        uint8_t* d = out.rgba.data();
        for (size_t i = 3, n = out.rgba.size(); i < n; i += 4) d[i] = 255;
        return out;
    }
    out.rgba.assign(width * height * 4, 0);
    for (int i = 0; i < width * height; ++i) {
        out.rgba[i * 4] = br;
        out.rgba[i * 4 + 1] = bg;
        out.rgba[i * 4 + 2] = bb;
        out.rgba[i * 4 + 3] = 255;
    }
    if (src.width <= 0 || src.height <= 0) return out;
    double s = std::min(double(width) / src.width, double(height) / src.height);
    int dw = std::max(1, (int)std::lround(src.width * s));
    int dh = std::max(1, (int)std::lround(src.height * s));
    int ox = (width - dw) / 2, oy = (height - dh) / 2;
    for (int y = 0; y < dh; ++y) {
        int sy = std::min(src.height - 1, y * src.height / dh);
        for (int x = 0; x < dw; ++x) {
            int sx = std::min(src.width - 1, x * src.width / dw);
            const uint8_t* p = src.pixel(sx, sy);
            uint8_t* d = out.pixel(ox + x, oy + y);
            d[0] = p[0];
            d[1] = p[1];
            d[2] = p[2];
            d[3] = 255;
        }
    }
    return out;
}

Frame CpuCompositor::render(const Project& project, double t, int width, int height, const FrameLookup& frames) const {
    Frame out;
    out.width = width;
    out.height = height;
    out.rgba.assign(width * height * 4, 0);
    if (t < 0 || t >= project.duration()) return out;
    auto layers = layersAt(project, t);
    for (auto& layer : layers) {
        const Clip& clip = *layer.clip;
        if (occludesCanvas(clip, layer.opacity, t)) {
            // Lower tracks are already painted; an opaque full-frame clip replaces them.
        }
        Frame picture;
        picture.width = width;
        picture.height = height;
        if (clip.kind == ClipKind::text) {
            picture.rgba.assign((size_t)width * height * 4, 0);
            if (textRenderer) textRenderer(clip, width, height, picture);
        } else if (clip.kind == ClipKind::solid) {
            picture.rgba.assign((size_t)width * height * 4, 255);
            uint8_t r = (uint8_t)std::lround(clampd(clip.color.r, 0, 1) * 255);
            uint8_t g = (uint8_t)std::lround(clampd(clip.color.g, 0, 1) * 255);
            uint8_t b = (uint8_t)std::lround(clampd(clip.color.b, 0, 1) * 255);
            for (int i = 0; i < width * height; ++i) {
                picture.rgba[i * 4] = r;
                picture.rgba[i * 4 + 1] = g;
                picture.rgba[i * 4 + 2] = b;
            }
        } else if (auto* asset = project.asset(clip.assetID)) {
            double srcT = clip.isFreeze() ? clip.sourceStart : clip.sourceTime(t);
            if (clip.playsBackwards()) srcT = std::max(0.0, asset->duration - srcT);
            Frame src = frames(*asset, srcT);
            picture = fitContain(src, width, height, 0, 0, 0);
        }
        if (clip.isTransformable() && clip.transform && !clip.transform->isIdentity() && !picture.rgba.empty()) {
            auto tf = clip.transform->at(t - clip.start, clip.duration);
            double scale = std::max(0.01, tf.scale);
            Frame moved;
            moved.width = width;
            moved.height = height;
            moved.rgba.assign((size_t)width * height * 4, 0);
            if (std::abs(tf.rotation) > 1e-9) {
                // Rotation: inverse mapping in pixel space (so a non-square canvas is not sheared), bilinear sampling.
                const double rad = tf.rotation * 3.14159265358979323846 / 180.0;
                const double cs = std::cos(rad), sn = std::sin(rad);
                const double cx = width / 2.0, cy = height / 2.0;
                for (int y = 0; y < height; ++y) {
                    uint8_t* to = moved.pixel(0, y);
                    for (int x = 0; x < width; ++x, to += 4) {
                        double dx = (x + 0.5) - cx - tf.x * width, dy = (y + 0.5) - cy - tf.y * height;
                        // clockwise on screen (y points down): the source is found by turning the other way
                        double ux = (dx * cs + dy * sn) / scale + cx - 0.5;
                        double uy = (-dx * sn + dy * cs) / scale + cy - 0.5;
                        if (ux < -0.5 || uy < -0.5 || ux > width - 0.5 || uy > height - 0.5) continue;
                        int x0 = (int)std::floor(ux), y0 = (int)std::floor(uy);
                        double fx = ux - x0, fy = uy - y0;
                        int x1 = std::min(width - 1, x0 + 1), y1 = std::min(height - 1, y0 + 1);
                        x0 = std::max(0, x0);
                        y0 = std::max(0, y0);
                        const uint8_t* px[4] = {picture.pixel(x0, y0), picture.pixel(x1, y0), picture.pixel(x0, y1), picture.pixel(x1, y1)};
                        const double wt[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
                        // Weighted by alpha, so the transparent bands around a letterboxed picture do not darken its edges.
                        double sum[3] = {0, 0, 0}, alpha = 0;
                        for (int i = 0; i < 4; ++i) {
                            const double w = wt[i] * px[i][3];
                            for (int k = 0; k < 3; ++k) sum[k] += px[i][k] * w;
                            alpha += w;
                        }
                        if (alpha <= 0) continue;
                        for (int k = 0; k < 3; ++k) to[k] = (uint8_t)std::lround(sum[k] / alpha);
                        to[3] = (uint8_t)std::lround(alpha);
                    }
                }
            } else
            for (int y = 0; y < height; ++y) {
                double sy = ((y + 0.5) / height - 0.5 - tf.y) / scale + 0.5;
                if (sy < 0 || sy >= 1) continue;
                int iy = std::min(height - 1, (int)(sy * height));
                for (int x = 0; x < width; ++x) {
                    double sx = ((x + 0.5) / width - 0.5 - tf.x) / scale + 0.5;
                    if (sx < 0 || sx >= 1) continue;
                    const uint8_t* from = picture.pixel(std::min(width - 1, (int)(sx * width)), iy);
                    uint8_t* to = moved.pixel(x, y);
                    to[0] = from[0];
                    to[1] = from[1];
                    to[2] = from[2];
                    to[3] = from[3];
                }
            }
            picture = std::move(moved);
        }
        if (picture.rgba.size() != (size_t)width * height * 4) continue;
        const std::vector<float>* cube = clip.grade ? bakedGrade(*clip.grade) : nullptr;
        uint8_t alpha = (uint8_t)std::lround(layer.opacity * 255);
        int wipeX = layer.wipe ? (int)std::lround(*layer.wipe * width) : width;
        const bool plain = !cube && wipeX >= width && !(clip.mask && clip.mask->on) && !(clip.hueSaturation && clip.hueSaturation->on && !clip.hueSaturation->isNeutral()) &&
                           !(clip.levels && clip.levels->on && !clip.levels->isNeutral()) && !(clip.greenScreen && clip.greenScreen->on);
        if (plain) {
            // No per-pixel effect: integer-only copy / blend (same result as the general loop below).
            for (int y = 0; y < height; ++y) {
                uint8_t* dst = out.pixel(0, y);
                const uint8_t* src = picture.pixel(0, y);
                for (int x = 0; x < width; ++x, dst += 4, src += 4) {
                    unsigned a = (alpha * (unsigned)src[3] + 127) / 255;
                    if (a == 255) {
                        dst[0] = src[0];
                        dst[1] = src[1];
                        dst[2] = src[2];
                        dst[3] = 255;
                    } else if (a) blend(dst, src[0], src[1], src[2], (uint8_t)a);
                }
            }
            continue;
        }
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                if (x >= wipeX) continue;
                if (clip.mask && clip.mask->on && !insideMask(*clip.mask, x + 0.5, y + 0.5, width, height)) continue;
                uint8_t* p = picture.pixel(x, y);
                Rgb c{p[0] / 255.0, p[1] / 255.0, p[2] / 255.0};
                if (cube) c = sampleCube(*cube, GradeBaker::dimension, c);
                if (clip.hueSaturation && clip.hueSaturation->on && !clip.hueSaturation->isNeutral()) c = applyHue(c, *clip.hueSaturation);
                if (clip.levels && clip.levels->on && !clip.levels->isNeutral()) c = applyLevels(c, *clip.levels);
                uint8_t a = (uint8_t)std::lround(alpha * (p[3] / 255.0));
                if (clip.greenScreen && clip.greenScreen->on) a = (uint8_t)std::lround(a * chromaKeep(c, *clip.greenScreen));
                blend(out.pixel(x, y), (uint8_t)std::lround(clampd(c.r, 0, 1) * 255), (uint8_t)std::lround(clampd(c.g, 0, 1) * 255),
                      (uint8_t)std::lround(clampd(c.b, 0, 1) * 255), a);
            }
    }
    return out;
}

}  // namespace editroom
