#include "core/Types.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <sstream>
#include <iomanip>

namespace editroom {

Uuid Uuid::create() {
    Uuid id;
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 255);
    for (auto& byte : id.b) byte = static_cast<uint8_t>(dist(gen));
    id.b[6] = static_cast<uint8_t>((id.b[6] & 0x0F) | 0x40);
    id.b[8] = static_cast<uint8_t>((id.b[8] & 0x3F) | 0x80);
    return id;
}

std::optional<Uuid> Uuid::parse(std::string_view text) {
    std::string hex;
    hex.reserve(32);
    for (char c : text) {
        if (c == '-') continue;
        hex.push_back(c);
    }
    if (hex.size() != 32) return std::nullopt;
    Uuid id;
    for (int i = 0; i < 16; ++i) {
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        int hi = nibble(hex[i * 2]), lo = nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        id.b[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return id;
}

std::string Uuid::str() const {
    std::ostringstream out;
    out << std::uppercase << std::hex << std::setfill('0');
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out << '-';
        out << std::setw(2) << static_cast<int>(b[i]);
    }
    return out.str();
}

bool Uuid::isNil() const {
    for (auto byte : b)
        if (byte) return false;
    return true;
}

double fadeApply(FadeCurve curve, double x) {
    x = clampd(x, 0, 1);
    switch (curve) {
    case FadeCurve::linear: return x;
    case FadeCurve::easeIn: return x * x * x;
    case FadeCurve::easeOut: return 1 - std::pow(1 - x, 3);
    case FadeCurve::smooth: return x * x * (3 - 2 * x);
    }
    return x;
}

const char* fadeLabel(FadeCurve curve) {
    switch (curve) {
    case FadeCurve::linear: return "Linear";
    case FadeCurve::easeIn: return "Exponential";
    case FadeCurve::easeOut: return "Logarithmic";
    case FadeCurve::smooth: return "S-Curve";
    }
    return "Linear";
}

double dbToLinear(double db) { return db <= -59.5 ? 0 : std::pow(10, db / 20); }

std::string formatDb(double db) {
    if (db <= -59.5) return "-\u221E dB";
    double v = std::round(db * 10) / 10;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s%.1f dB", v > 0 ? "+" : v < 0 ? "\u2212" : "", std::abs(v));
    return buf;
}

}  // namespace editroom
