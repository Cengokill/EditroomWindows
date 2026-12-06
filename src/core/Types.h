#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace editroom {

struct Uuid {
    std::array<uint8_t, 16> b{};

    static Uuid create();
    static std::optional<Uuid> parse(std::string_view text);
    std::string str() const;
    bool isNil() const;

    friend bool operator==(const Uuid& a, const Uuid& b) { return a.b == b.b; }
    friend bool operator<(const Uuid& a, const Uuid& b) { return a.b < b.b; }
};

struct Rgba {
    double r = 0, g = 0, b = 0, a = 1;
    static Rgba white() { return {1, 1, 1, 1}; }
    static Rgba black() { return {0, 0, 0, 1}; }
    friend bool operator==(const Rgba& a, const Rgba& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }
};

enum class TrackKind { video, audio };
enum class ClipKind { video, audio, image, solid, text };
enum class MediaKind { video, audio, image };
enum class FadeCurve { linear, easeIn, easeOut, smooth };
enum class TransitionKind { dissolve, dipToBlack, wipe };
enum class SourceColorKind { standard, hlg, pq, appleLog, appleLog2 };

inline TrackKind trackKindOf(ClipKind k) { return k == ClipKind::audio ? TrackKind::audio : TrackKind::video; }
inline bool usesSource(ClipKind k) { return k == ClipKind::video || k == ClipKind::audio; }

double fadeApply(FadeCurve curve, double x);
const char* fadeLabel(FadeCurve curve);

struct RoomError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

double dbToLinear(double db);
std::string formatDb(double db);

inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

}  // namespace editroom
