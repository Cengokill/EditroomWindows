#include "core/ColorMath.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace editroom {
namespace {

double clamp01(double x) { return clampd(x, 0, 1); }

Rgb each(Rgb c, double (*f)(double)) { return {f(c.r), f(c.g), f(c.b)}; }

double luma(Rgb c) { return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b; }

Rgb addRgb(Rgb c, Rgb t, double w = 1) {
    return {clamp01(c.r + t.r * w), clamp01(c.g + t.g * w), clamp01(c.b + t.b * w)};
}

Rgb contrastS(Rgb c, double k) {
    return each(c, [](double x) { return x; });
    (void)k;
}

Rgb contrastCurve(Rgb c, double k) {
    auto f = [k](double x) {
        x = clamp01(x);
        double s = x * x * (3 - 2 * x);
        return clamp01(x + k * (s - x) * 2);
    };
    return {f(c.r), f(c.g), f(c.b)};
}

Rgb fadeRgb(Rgb c, double f) { return {f + (1 - f) * c.r, f + (1 - f) * c.g, f + (1 - f) * c.b}; }

Rgb saturate(Rgb c, double s) {
    double l = luma(c);
    return {clamp01(l + s * (c.r - l)), clamp01(l + s * (c.g - l)), clamp01(l + s * (c.b - l))};
}

Rgb splitTone(Rgb c, Rgb shadows, Rgb highlights) {
    double l = clamp01(luma(c));
    return addRgb(addRgb(c, shadows, (1 - l) * (1 - l)), highlights, l * l);
}

Rgb fromHsv(double h, double s, double v) {
    double c = v * s, x = c * (1 - std::abs(std::fmod(h / 60, 2) - 1)), m = v - c;
    if (h < 60) return {c + m, x + m, m};
    if (h < 120) return {x + m, c + m, m};
    if (h < 180) return {m, c + m, x + m};
    if (h < 240) return {m, x + m, c + m};
    if (h < 300) return {x + m, m, c + m};
    return {c + m, m, x + m};
}

void toHsv(Rgb c, double& h, double& s, double& v) {
    double mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}), d = mx - mn;
    h = 0;
    if (d > 1e-6) {
        if (mx == c.r) h = 60 * std::fmod((c.g - c.b) / d, 6);
        else if (mx == c.g) h = 60 * ((c.b - c.r) / d + 2);
        else h = 60 * ((c.r - c.g) / d + 4);
    }
    if (h < 0) h += 360;
    s = mx > 0 ? d / mx : 0;
    v = mx;
}

Rgb hueBand(Rgb c, double center, double width, double shift, double sat, double value = 1) {
    double h, s, v;
    toHsv(c, h, s, v);
    double d = std::abs(h - center);
    if (d > 180) d = 360 - d;
    if (d >= width) return c;
    double w = (0.5 + 0.5 * std::cos(d / width * 3.14159265358979323846)) * std::min(1.0, s * 2.5);
    h = std::fmod(h + shift * w + 360, 360);
    s = clamp01(s * (1 + (sat - 1) * w));
    v = clamp01(v * (1 + (value - 1) * w));
    return fromHsv(h, s, v);
}

Rgb filmPrint(Rgb c) {
    const double p[] = {0.1260, 0.0872, 0.1130, 0.9273, 4.3723, 1.1754, -6.7912, 0.8993, -3.0058, 1.0943,
                        -0.2338, -0.1982, -0.2908, -0.1016, -0.0275, -0.0710, 0.1846, 0.8248, 1.0324, 1.0304};
    c = addRgb(each(c, clamp01), {p[0], p[1], p[2]});
    c = {std::pow(clamp01(c.r), p[3]), std::pow(clamp01(c.g), p[3]), std::pow(clamp01(c.b), p[3])};
    c = hueBand(c, 28, 22, p[4], p[5]);
    c = hueBand(c, 110, 60, p[6], p[7]);
    c = hueBand(c, 210, 45, p[8], p[9]);
    c = splitTone(c, {p[10], p[11], p[12]}, {p[13], p[14], p[15]});
    c = contrastCurve(c, p[16]);
    c = saturate(c, p[17]);
    c = hueBand(c, 356, 20, 0, p[18], p[19]);
    return fadeRgb(c, 0.035);
}

Rgb goldenHour(Rgb c) {
    c = splitTone(c, {-0.012, 0, 0.03}, {0.085, 0.04, -0.06});
    c = contrastCurve(c, 0.08);
    return saturate(c, 1.08);
}

Rgb bleach(Rgb c) {
    c = saturate(each(c, clamp01), 0.42);
    c = contrastCurve(c, 0.42);
    return addRgb(c, {-0.01, 0, 0.008});
}

Rgb pastel(Rgb c) {
    c = {std::pow(clamp01(c.r), 0.8), std::pow(clamp01(c.g), 0.8), std::pow(clamp01(c.b), 0.8)};
    c = contrastCurve(c, -0.36);
    c = fadeRgb(c, 0.14);
    c = splitTone(c, {0.03, 0, 0.05}, {0.01, 0, 0.012});
    return saturate(c, 0.8);
}

GradeRecipe recipe(double exposure = 0, double contrast = 0, double saturation = 0, double temperature = 0, double tint = 0, Rgb shadows = {},
                   Rgb midtones = {}, Rgb highlights = {}, Rgb lift = {}, double fade = 0, Rgb (*custom)(Rgb) = nullptr) {
    GradeRecipe r;
    r.exposure = exposure;
    r.contrast = contrast;
    r.saturation = saturation;
    r.temperature = temperature;
    r.tint = tint;
    r.shadows = shadows;
    r.midtones = midtones;
    r.highlights = highlights;
    r.lift = lift;
    r.fade = fade;
    r.custom = custom;
    return r;
}

void hsl(Rgb c, double& h, double& s, double& l) {
    double mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    l = (mx + mn) / 2;
    if (mx - mn <= 1e-9) {
        h = 0;
        s = 0;
        return;
    }
    double d = mx - mn;
    s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
    if (mx == c.r) h = (c.g - c.b) / d + (c.g < c.b ? 6 : 0);
    else if (mx == c.g) h = (c.b - c.r) / d + 2;
    else h = (c.r - c.g) / d + 4;
    h *= 60;
}

double hueF(double t, double p, double q) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0 / 6) return p + (q - p) * 6 * t;
    if (t < 0.5) return q;
    if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
    return p;
}

Rgb fromHsl(double h, double s, double l) {
    if (s <= 1e-9) return {l, l, l};
    double q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q, hh = h / 360;
    return {hueF(hh + 1.0 / 3, p, q), hueF(hh, p, q), hueF(hh - 1.0 / 3, p, q)};
}

double det3(double a, double b, double c, double d, double e, double f, double g, double h, double i) {
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
}

using Mat = std::array<std::array<double, 3>, 3>;

Mat inverse(const Mat& m) {
    double a = m[0][0], b = m[0][1], c = m[0][2], d = m[1][0], e = m[1][1], f = m[1][2], g = m[2][0], h = m[2][1], i = m[2][2];
    double det = det3(a, b, c, d, e, f, g, h, i);
    return {std::array<double, 3>{(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det},
            {(f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det},
            {(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det}};
}

Mat mul(const Mat& a, const Mat& b) {
    Mat o{};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            for (int k = 0; k < 3; ++k) o[r][c] += a[r][k] * b[k][c];
    return o;
}

Mat toXYZ(const std::array<std::pair<double, double>, 3>& p) {
    Mat cols{};
    for (int c = 0; c < 3; ++c) {
        double x = p[c].first, y = p[c].second;
        cols[0][c] = x / y;
        cols[1][c] = 1;
        cols[2][c] = (1 - x - y) / y;
    }
    const double wx = 0.3127 / 0.3290, wy = 1, wz = (1 - 0.3127 - 0.3290) / 0.3290;
    Mat inv = inverse(cols);
    double s0 = inv[0][0] * wx + inv[0][1] * wy + inv[0][2] * wz;
    double s1 = inv[1][0] * wx + inv[1][1] * wy + inv[1][2] * wz;
    double s2 = inv[2][0] * wx + inv[2][1] * wy + inv[2][2] * wz;
    double s[3] = {s0, s1, s2};
    Mat m{};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) m[r][c] = cols[r][c] * s[c];
    return m;
}

Mat primaries(const std::array<std::pair<double, double>, 3>& from, const std::array<std::pair<double, double>, 3>& to) {
    return mul(inverse(toXYZ(to)), toXYZ(from));
}

const Mat k2020to709 = primaries({{{0.708, 0.292}, {0.170, 0.797}, {0.131, 0.046}}}, {{{0.640, 0.330}, {0.300, 0.600}, {0.150, 0.060}}});
const Mat kWideTo709 = primaries({{{0.725, 0.301}, {0.221, 0.814}, {0.068, -0.076}}}, {{{0.640, 0.330}, {0.300, 0.600}, {0.150, 0.060}}});

double decodeColor(SourceColorKind kind, double v) {
    switch (kind) {
    case SourceColorKind::standard: return v;
    case SourceColorKind::hlg: {
        const double a = 0.17883277, b = 0.28466892, c = 0.55991073;
        double e = v <= 0.5 ? v * v / 3 : (std::exp((v - c) / a) + b) / 12;
        return e / 0.2647;
    }
    case SourceColorKind::pq: {
        const double m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
        double p = std::pow(std::max(0.0, v), 1 / m2);
        double y = std::pow(std::max(0.0, p - c1) / (c2 - c3 * p), 1 / m1);
        return y * 10000 / 203;
    }
    case SourceColorKind::appleLog:
    case SourceColorKind::appleLog2: {
        const double R0 = -0.05641088, Rt = 0.01, c = 47.28711236, b = 0.00964052, g = 0.08550479, be = 0.69336945;
        double Pt = c * (Rt - R0) * (Rt - R0);
        if (v >= Pt) return std::pow(2, (v - be) / g) - b;
        if (v > 0) return std::sqrt(v / c) + R0;
        return R0;
    }
    }
    return v;
}

double enc709(double x) {
    double v = clamp01(x);
    return v < 0.018 ? 4.5 * v : 1.099 * std::pow(v, 0.45) - 0.099;
}

}  // namespace

Rgb GradeRecipe::apply(Rgb c) const {
    if (custom) return custom(c);
    double gain = std::pow(2, exposure);
    c.r *= gain;
    c.g *= gain;
    c.b *= gain;
    double t = temperature / 50 * 0.12, ti = tint / 50 * 0.1;
    c.r += t;
    c.b -= t;
    c.g -= ti;
    double l = clamp01(0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b);
    double sh = 1 - l, mid = 4 * l * (1 - l);
    c.r += shadows.r * sh + midtones.r * mid + highlights.r * l + lift.r;
    c.g += shadows.g * sh + midtones.g * mid + highlights.g * l + lift.g;
    c.b += shadows.b * sh + midtones.b * mid + highlights.b * l + lift.b;
    double k = 1 + contrast / 50 * 0.6;
    c.r = (c.r - 0.5) * k + 0.5;
    c.g = (c.g - 0.5) * k + 0.5;
    c.b = (c.b - 0.5) * k + 0.5;
    if (fade != 0) {
        c.r = c.r * (1 - fade) + fade;
        c.g = c.g * (1 - fade) + fade;
        c.b = c.b * (1 - fade) + fade;
    }
    double l2 = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
    double s = 1 + saturation / 100;
    return {l2 + (c.r - l2) * s, l2 + (c.g - l2) * s, l2 + (c.b - l2) * s};
}

const GradeRecipe* BuiltInLook::named(const std::string& name) {
    static const GradeRecipe warm = recipe(0, 8, -8, 18, 0, {}, {}, {}, {0.02, 0, -0.02}, 0.03);
    static const GradeRecipe gold = recipe(0, 0, 0, 0, 0, {}, {}, {}, {}, 0, goldenHour);
    static const GradeRecipe film = recipe(0, 0, 0, 0, 0, {}, {}, {}, {}, 0, filmPrint);
    static const GradeRecipe teal = recipe(0, 12, 10, 0, 0, {-0.05, 0.01, 0.05}, {}, {0.06, 0.01, -0.05});
    static const GradeRecipe past = recipe(0, 0, 0, 0, 0, {}, {}, {}, {}, 0, pastel);
    static const GradeRecipe bleachR = recipe(0, 0, 0, 0, 0, {}, {}, {}, {}, 0, bleach);
    static const GradeRecipe mono = recipe(0, 14, -100);
    static const GradeRecipe cool = recipe(-0.25, 6, -15, -22);
    static const GradeRecipe faded = recipe(0, -18, -20, 0, 0, {}, {}, {}, {}, 0.07);
    if (name == "Warm film") return &warm;
    if (name == "Golden hour") return &gold;
    if (name == "Film print") return &film;
    if (name == "Teal and orange") return &teal;
    if (name == "Pastel") return &past;
    if (name == "Bleach bypass") return &bleachR;
    if (name == "Mono") return &mono;
    if (name == "Cool night") return &cool;
    if (name == "Faded") return &faded;
    return nullptr;
}

std::optional<CubeLut> CubeLut::parse(std::string_view text) {
    CubeLut lut;
    std::string copy(text);
    std::istringstream in(copy);
    std::string line;
    while (std::getline(in, line)) {
        auto hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream ls(line);
        std::string a, b, c;
        if (!(ls >> a)) continue;
        if (a == "LUT_3D_SIZE") {
            ls >> lut.size;
            continue;
        }
        if (!(ls >> b >> c)) continue;
        try {
            lut.values.push_back(std::stof(a));
            lut.values.push_back(std::stof(b));
            lut.values.push_back(std::stof(c));
        } catch (...) { return std::nullopt; }
    }
    if (lut.size < 2 || lut.size > 256 || (int)lut.values.size() != lut.size * lut.size * lut.size * 3) return std::nullopt;
    return lut;
}

Rgb CubeLut::sample(Rgb c) const {
    double n = size - 1;
    auto split = [&](double v) {
        double p = clamp01(v) * n;
        int i = std::min(size - 2, (int)p);
        return std::tuple<int, int, double>{i, i + 1, p - i};
    };
    auto [r0, r1, fr] = split(c.r);
    auto [g0, g1, fg] = split(c.g);
    auto [b0, b1, fb] = split(c.b);
    auto at = [&](int r, int g, int b, int ch) { return (double)values[((b * size + g) * size + r) * 3 + ch]; };
    Rgb out{};
    double* o = &out.r;
    for (int ch = 0; ch < 3; ++ch) {
        double c00 = at(r0, g0, b0, ch) * (1 - fr) + at(r1, g0, b0, ch) * fr;
        double c10 = at(r0, g1, b0, ch) * (1 - fr) + at(r1, g1, b0, ch) * fr;
        double c01 = at(r0, g0, b1, ch) * (1 - fr) + at(r1, g0, b1, ch) * fr;
        double c11 = at(r0, g1, b1, ch) * (1 - fr) + at(r1, g1, b1, ch) * fr;
        o[ch] = (c00 * (1 - fg) + c10 * fg) * (1 - fb) + (c01 * (1 - fg) + c11 * fg) * fb;
    }
    return out;
}

std::optional<std::vector<float>> GradeBaker::cube(const ColorGrade* grade, const CubeLut* fileLut) {
    if (!grade || grade->isNeutral() || grade->off) return std::nullopt;
    const GradeRecipe* look = grade->look ? BuiltInLook::named(*grade->look) : nullptr;
    auto plus = [](std::array<double, 3> o, double v) { return Rgb{o[0] + v, o[1] + v, o[2] + v}; };
    GradeRecipe user;
    user.exposure = grade->exposure;
    user.contrast = grade->contrast;
    user.saturation = grade->saturation;
    user.temperature = grade->temperature;
    user.tint = grade->tint;
    user.shadows = plus(grade->shadows.offset(), ColorGrade::levelOffset(grade->shadowsLevel));
    user.midtones = plus(grade->midtones.offset(), ColorGrade::levelOffset(grade->midtonesLevel));
    user.highlights = plus(grade->highlights.offset(), ColorGrade::levelOffset(grade->highlightsLevel));
    double mix = clampd(grade->lookIntensity, 0, 1);
    const int n = dimension;
    std::vector<float> data(n * n * n * 4, 1);
    int i = 0;
    for (int b = 0; b < n; ++b)
        for (int g = 0; g < n; ++g)
            for (int r = 0; r < n; ++r) {
                Rgb c{double(r) / (n - 1), double(g) / (n - 1), double(b) / (n - 1)};
                if (mix > 0 && (look || fileLut)) {
                    Rgb looked = look ? look->apply(c) : fileLut->sample(c);
                    c = {c.r + (looked.r - c.r) * mix, c.g + (looked.g - c.g) * mix, c.b + (looked.b - c.b) * mix};
                }
                c = user.apply(c);
                data[i] = (float)clamp01(c.r);
                data[i + 1] = (float)clamp01(c.g);
                data[i + 2] = (float)clamp01(c.b);
                i += 4;
            }
    return data;
}

Rgb applyHue(Rgb c, const HueSaturation& hs) {
    double h, s, l;
    hsl(c, h, s, l);
    double dh = 0, ds = 0, dl = 0;
    const double centers[] = {0, 0, 60, 120, 180, 240, 300};
    for (int range = 0; range < 7; ++range) {
        auto shift = hs.shifts[range];
        if (shift.isZero()) continue;
        double w = 1;
        if (range != 0) {
            double d = std::abs(std::fmod(h - centers[range] + 540, 360) - 180);
            w = d <= 15 ? 1 : d >= 45 ? 0 : 1 - (d - 15) / 30;
            if (w <= 0) continue;
        }
        dh += shift.hue * w;
        ds += shift.saturation / 100 * w;
        dl += shift.lightness / 100 * w;
    }
    ds = clampd(ds, -1, 1);
    dl = clampd(dl, -1, 1);
    h = std::fmod(h + dh + 720, 360);
    s = ds < 0 ? s * (1 + ds) : s + (1 - s) * ds;
    l = dl < 0 ? l * (1 + dl) : l + (1 - l) * dl;
    return fromHsl(h, clamp01(s), clamp01(l));
}

Rgb applyLevels(Rgb c, const LevelsAdjust& lv) {
    double lo = lv.black / 255, hi = std::max(lo + 1 / 255.0, lv.white / 255), power = 1 / lv.gamma();
    auto level = [&](double v) { return std::pow(clampd((v - lo) / (hi - lo), 0, 1), power); };
    return {level(c.r), level(c.g), level(c.b)};
}

float chromaKeep(Rgb c, const ChromaKey& key) {
    double low = 0.32 * (1 - key.threshold / 100) + 0.02;
    double width = 0.01 + key.feather / 100 * 0.3;
    double screen = key.blue ? c.b : c.g;
    double others = key.blue ? std::max(c.r, c.g) : std::max(c.r, c.b);
    double amount = screen - others;
    auto smooth = [](double a, double b, double x) {
        if (!(b > a)) return x >= a ? 1.0 : 0.0;
        double t = clampd((x - a) / (b - a), 0, 1);
        return t * t * (3 - 2 * t);
    };
    return (float)(1 - smooth(low, low + width, amount));
}

Rgb SourceColor::toRec709(SourceColorKind kind, Rgb encoded) {
    if (kind == SourceColorKind::standard) return encoded;
    double lin[3] = {decodeColor(kind, encoded.r), decodeColor(kind, encoded.g), decodeColor(kind, encoded.b)};
    const Mat* m = kind == SourceColorKind::appleLog2 ? &kWideTo709 : &k2020to709;
    double c[3];
    for (int i = 0; i < 3; ++i) c[i] = std::max(0.0, (*m)[i][0] * lin[0] + (*m)[i][1] * lin[1] + (*m)[i][2] * lin[2]);
    bool hdr = kind == SourceColorKind::hlg || kind == SourceColorKind::pq;
    if (hdr) {
        double y = 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
        if (y > 1e-6) {
            double target = 0.317 * std::pow(y, 0.88) + 0.0143 * std::min(1.0, y / 0.02);
            double scale = target / y;
            for (double& v : c) v *= scale;
            double g = y * scale;
            for (double& v : c) v = g + (v - g) * 0.88;
        }
    }
    double k = hdr ? 0.85 : 0.9;
    double peak = std::max({c[0], c[1], c[2]});
    if (peak > k) {
        double eased = k + (1 - k) * (1 - std::exp(-(peak - k) / (1 - k)));
        for (double& v : c) v *= eased / peak;
    }
    return {enc709(c[0]), enc709(c[1]), enc709(c[2])};
}

}  // namespace editroom
