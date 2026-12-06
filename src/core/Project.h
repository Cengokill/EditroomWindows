#pragma once

#include "core/Types.h"

#include <cmath>
#include <vector>

namespace editroom {

struct TextOutline {
    bool on = true;
    Rgba color = Rgba::black();
    double width = 6;
    friend bool operator==(const TextOutline& a, const TextOutline& b) {
        return a.on == b.on && a.color == b.color && a.width == b.width;
    }
};

struct TextShadow {
    bool on = true;
    Rgba color = Rgba::black();
    double opacity = 0.6;
    double blur = 14;
    double distance = 5;
    friend bool operator==(const TextShadow& a, const TextShadow& b) {
        return a.on == b.on && a.color == b.color && a.opacity == b.opacity && a.blur == b.blur && a.distance == b.distance;
    }
};

struct TextStyle {
    std::string string = "Text";
    std::string fontName = "Helvetica";
    bool bold = true;
    double size = 110;
    Rgba color = Rgba::white();
    double x = 0.5;
    double y = 0.5;
    std::optional<TextOutline> outline;
    std::optional<TextShadow> shadow;
    bool showsOutline() const { return outline && outline->on && outline->width > 0; }
    bool showsShadow() const { return shadow && shadow->on; }
    friend bool operator==(const TextStyle& a, const TextStyle& b) {
        return a.string == b.string && a.fontName == b.fontName && a.bold == b.bold && a.size == b.size && a.color == b.color &&
               a.x == b.x && a.y == b.y && a.outline == b.outline && a.shadow == b.shadow;
    }
};

struct WheelPoint {
    double x = 0, y = 0;
    std::array<double, 3> offset() const;
    friend bool operator==(const WheelPoint& a, const WheelPoint& b) { return a.x == b.x && a.y == b.y; }
};

struct ColorGrade {
    std::optional<std::string> look;
    double lookIntensity = 1;
    double exposure = 0, contrast = 0, saturation = 0, temperature = 0, tint = 0;
    WheelPoint shadows, midtones, highlights;
    double shadowsLevel = 0, midtonesLevel = 0, highlightsLevel = 0;
    bool off = false;
    bool isNeutral() const;
    static double levelOffset(double level) { return clampd(level, -100, 100) / 100 * 0.2; }
    friend bool operator==(const ColorGrade& a, const ColorGrade& b) {
        return a.look == b.look && a.lookIntensity == b.lookIntensity && a.exposure == b.exposure && a.contrast == b.contrast &&
               a.saturation == b.saturation && a.temperature == b.temperature && a.tint == b.tint && a.shadows == b.shadows &&
               a.midtones == b.midtones && a.highlights == b.highlights && a.shadowsLevel == b.shadowsLevel &&
               a.midtonesLevel == b.midtonesLevel && a.highlightsLevel == b.highlightsLevel && a.off == b.off;
    }
};

struct SpeedRamp {
    double inFrom = 0, inTo = 0, outFrom = 0, outTo = 0;
    double startSpeed = 1, endSpeed = 1;
    double speedAt(double s, double mid) const;
    std::pair<double, double> extremes(double mid) const;
    double span(double s0, double s1, double mid) const;
    double source(double s0, double dt, double mid) const;
    SpeedRamp shifted(double d) const;
    SpeedRamp mirrored(double length) const;
    static std::optional<SpeedRamp> drawn(double s0, double s1, std::array<double, 4> points, double start, double end, double mid);
    friend bool operator==(const SpeedRamp& a, const SpeedRamp& b) {
        return a.inFrom == b.inFrom && a.inTo == b.inTo && a.outFrom == b.outFrom && a.outTo == b.outTo && a.startSpeed == b.startSpeed &&
               a.endSpeed == b.endSpeed;
    }
};

struct AxisMove {
    double from = 0, to = 0;
    void shift(double d, double length);
    void fit(double length);
    double at(double t, double length) const;
    friend bool operator==(const AxisMove& a, const AxisMove& b) { return a.from == b.from && a.to == b.to; }
};

struct ZoomMove {
    double from = 1, to = 1;
    void shift(double d, double length);
    void fit(double length);
    double at(double t, double length) const;
    friend bool operator==(const ZoomMove& a, const ZoomMove& b) { return a.from == b.from && a.to == b.to; }
};

struct ClipTransform {
    double scale = 1, x = 0, y = 0;
    double rotation = 0;  // degrees, clockwise, around the centre of the picture (after scale, before the move)
    std::optional<ZoomMove> zoom;
    std::optional<AxisMove> xMove, yMove;
    bool isIdentity() const { return *this == ClipTransform{}; }
    struct At { double scale, x, y, rotation; };
    At at(double localT, double length) const;
    friend bool operator==(const ClipTransform& a, const ClipTransform& b) {
        return a.scale == b.scale && a.x == b.x && a.y == b.y && a.rotation == b.rotation && a.zoom == b.zoom && a.xMove == b.xMove && a.yMove == b.yMove;
    }
    static constexpr double scaleMin = 0.05, scaleMax = 10;
};

struct Transition {
    TransitionKind kind = TransitionKind::dissolve;
    double duration = 0.5;
    friend bool operator==(const Transition& a, const Transition& b) { return a.kind == b.kind && a.duration == b.duration; }
};

struct ClipMask {
    bool on = true;
    double x = 0.5, y = 0.5, width = 0.6, height = 0.6;
    double rotation = 0, feather = 0, corners = 0;
    bool keepOutside = false;
    std::optional<double> shadow;
    std::optional<TextShadow> dropShadow() const;
    friend bool operator==(const ClipMask& a, const ClipMask& b) {
        return a.on == b.on && a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height && a.rotation == b.rotation &&
               a.feather == b.feather && a.corners == b.corners && a.keepOutside == b.keepOutside && a.shadow == b.shadow;
    }
};

struct HueShift {
    double hue = 0, saturation = 0, lightness = 0;
    bool isZero() const { return hue == 0 && saturation == 0 && lightness == 0; }
    friend bool operator==(const HueShift& a, const HueShift& b) {
        return a.hue == b.hue && a.saturation == b.saturation && a.lightness == b.lightness;
    }
};

enum class HueRange { master, reds, yellows, greens, cyans, blues, magentas };

struct HueSaturation {
    bool on = true;
    std::array<HueShift, 7> shifts{};
    HueShift shift(HueRange r) const { return shifts[static_cast<int>(r)]; }
    bool isNeutral() const;
    friend bool operator==(const HueSaturation& a, const HueSaturation& b) { return a.on == b.on && a.shifts == b.shifts; }
};

struct LevelsAdjust {
    bool on = true;
    double black = 0, white = 255;
    std::optional<double> midtones;
    double gamma() const;
    bool isNeutral() const { return black <= 0 && white >= 255 && std::abs(gamma() - 1) < 0.005; }
    friend bool operator==(const LevelsAdjust& a, const LevelsAdjust& b) {
        return a.on == b.on && a.black == b.black && a.white == b.white && a.midtones == b.midtones;
    }
};

struct VoiceIsolation {
    bool on = true;
    double amount = 100;
    std::pair<double, double> mix() const { return {1, 1 - clampd(amount, 0, 100) / 100}; }
    friend bool operator==(const VoiceIsolation& a, const VoiceIsolation& b) { return a.on == b.on && a.amount == b.amount; }
};

struct ChromaKey {
    bool on = true;
    bool blue = false;
    double threshold = 40, feather = 10;
    friend bool operator==(const ChromaKey& a, const ChromaKey& b) {
        return a.on == b.on && a.blue == b.blue && a.threshold == b.threshold && a.feather == b.feather;
    }
};

struct ReverseSource {
    Uuid assetID;
    double sourceStart = 0;
    friend bool operator==(const ReverseSource& a, const ReverseSource& b) {
        return a.assetID == b.assetID && a.sourceStart == b.sourceStart;
    }
};

struct AudioCrossfade {
    double leadIn = 0, tailOut = 0;
    struct Fade { double start, end; bool power; };
    std::optional<Fade> fadeIn, fadeOut;
    double gain(double t) const;
};

struct Track {
    Uuid id = Uuid::create();
    TrackKind kind = TrackKind::video;
    bool hidden = false, muted = false, solo = false, locked = false;
    double gainDB = 0;
    std::optional<Uuid> duckUnder;
    double duckDB = -12;
    std::string name;  // empty = automatic label (V1, A1...)
    explicit Track(TrackKind k) : kind(k) {}
    friend bool operator==(const Track& a, const Track& b) {
        return a.id == b.id && a.kind == b.kind && a.hidden == b.hidden && a.muted == b.muted && a.solo == b.solo && a.locked == b.locked &&
               a.gainDB == b.gainDB && a.duckUnder == b.duckUnder && a.duckDB == b.duckDB && a.name == b.name;
    }
};

struct MediaAsset {
    Uuid id = Uuid::create();
    std::string path, name;
    std::optional<std::string> relativePath, playablePath;
    MediaKind kind = MediaKind::video;
    double duration = 0;
    int width = 0, height = 0;
    double fps = 0;
    bool hasAudio = false;
    std::string resolvedPath() const { return playablePath ? *playablePath : path; }
    friend bool operator==(const MediaAsset& a, const MediaAsset& b) {
        return a.id == b.id && a.path == b.path && a.name == b.name && a.relativePath == b.relativePath && a.playablePath == b.playablePath &&
               a.kind == b.kind && a.duration == b.duration && a.width == b.width && a.height == b.height && a.fps == b.fps && a.hasAudio == b.hasAudio;
    }
};

struct MediaFolder {
    Uuid id = Uuid::create();
    std::string path, name;
    std::optional<std::string> relativePath;
    friend bool operator==(const MediaFolder& a, const MediaFolder& b) {
        return a.id == b.id && a.path == b.path && a.name == b.name && a.relativePath == b.relativePath;
    }
};

struct Marker {
    Uuid id = Uuid::create();
    double time = 0;
    std::string name;
    enum class Tint { white, yellow, green, blue, purple, red } tint = Tint::yellow;
    static uint32_t hex(Tint t);
    friend bool operator==(const Marker& a, const Marker& b) {
        return a.id == b.id && a.time == b.time && a.name == b.name && a.tint == b.tint;
    }
};

struct CaptionStyle {
    double size = 64, y = 0.78;
    bool highlight = true, outline = true;
    Rgba textColor = Rgba::white();
    Rgba highlightColor{1, 0.84, 0.25, 1};
    Rgba outlineColor = Rgba::black();
    friend bool operator==(const CaptionStyle& a, const CaptionStyle& b) {
        return a.size == b.size && a.y == b.y && a.highlight == b.highlight && a.outline == b.outline && a.textColor == b.textColor &&
               a.highlightColor == b.highlightColor && a.outlineColor == b.outlineColor;
    }
};

struct CaptionTrack {
    bool hidden = false;
    CaptionStyle style;
    friend bool operator==(const CaptionTrack& a, const CaptionTrack& b) { return a.hidden == b.hidden && a.style == b.style; }
};

struct CaptionFix {
    double start = 0;
    std::string text;
    std::optional<bool> merged;
    friend bool operator==(const CaptionFix& a, const CaptionFix& b) {
        return a.start == b.start && a.text == b.text && a.merged == b.merged;
    }
};

struct MagicHistoryEntry {
    std::string text;
    std::string tab;
    friend bool operator==(const MagicHistoryEntry& a, const MagicHistoryEntry& b) { return a.text == b.text && a.tab == b.tab; }
};

struct Clip {
    Uuid id = Uuid::create();
    Uuid trackID{};
    ClipKind kind = ClipKind::video;
    std::optional<Uuid> assetID;
    double start = 0, duration = 0, sourceStart = 0, speed = 1;
    double fadeIn = 0, fadeOut = 0, gainDB = 0;
    std::optional<FadeCurve> fadeInCurve, fadeOutCurve;
    std::optional<Uuid> linkID;
    Rgba color{0.16, 0.16, 0.2, 1};
    TextStyle text;
    std::optional<ColorGrade> grade;
    std::optional<ClipTransform> transform;
    std::optional<Transition> transitionIn;
    std::optional<bool> freeze, reversed, captioned;
    std::optional<ReverseSource> reversedFrom;
    std::optional<SpeedRamp> ramp;
    std::optional<ClipMask> mask;
    std::optional<ChromaKey> greenScreen;
    std::optional<TextShadow> dropShadow;
    std::optional<HueSaturation> hueSaturation;
    std::optional<LevelsAdjust> levels;
    std::optional<VoiceIsolation> voiceIsolation;

    double end() const { return start + duration; }
    bool isFreeze() const { return freeze == true; }
    bool playsBackwards() const { return reversed == true; }
    bool playsSource() const { return usesSource(kind) && !isFreeze(); }
    bool isRamped() const { return ramp && playsSource(); }
    bool isTransformable() const { return kind == ClipKind::video || kind == ClipKind::image || kind == ClipKind::solid; }
    FadeCurve inCurve() const { return fadeInCurve.value_or(FadeCurve::linear); }
    FadeCurve outCurve() const { return fadeOutCurve.value_or(FadeCurve::linear); }
    double fadeGain(double t) const;
    double sourceTime(double t) const;
    double sourceLength() const;
    double timelineSpan(double s0, double s1) const;
    void clampFades();
    void trimHead(double t);
    void trimTail(double t);
    friend bool operator==(const Clip& a, const Clip& b);
};

struct Project {
    static constexpr double minClip = 1.0 / 60.0;
    int width = 1920, height = 1080;
    double fps = 30;
    std::optional<bool> hdr;
    bool settingsLocked = false;
    std::vector<Track> videoTracks{Track{TrackKind::video}, Track{TrackKind::video}};
    std::vector<Track> audioTracks{Track{TrackKind::audio}, Track{TrackKind::audio}};
    std::vector<Clip> clips;
    std::vector<MediaAsset> assets;
    std::optional<std::string> exportName, exportDir;
    std::optional<std::vector<Marker>> markers;
    std::optional<double> inPoint, outPoint;
    std::optional<std::vector<MagicHistoryEntry>> magicHistory;
    std::optional<CaptionTrack> captions;
    std::optional<std::vector<std::pair<Uuid, std::vector<CaptionFix>>>> captionFixes;
    std::optional<std::vector<MediaFolder>> folders;
    std::optional<std::vector<std::string>> hiddenMedia;

    bool isHDR() const { return hdr == true; }
    double duration() const;
    double aspect() const { return double(width) / std::max(1, height); }
    double snapFrame(double t) const { return std::round(t * fps) / fps; }
    const MediaAsset* asset(const std::optional<Uuid>& id) const;
    MediaAsset* asset(const std::optional<Uuid>& id);
    bool isAudible(const Track& track) const;
    int indexOf(const Uuid& id) const;
    const Track* track(const Uuid& id) const;
    bool isLocked(const Uuid& id) const;
    std::vector<const Track*> tracks(TrackKind kind) const;
    Uuid addTrack(TrackKind kind);
    void removeTrack(const Uuid& id);
    void resolveOverlaps(const std::vector<Uuid>& keeping);
    std::vector<Uuid> split(const std::vector<Uuid>& ids, double t);
    void removeClips(const std::vector<Uuid>& ids, bool ripple);
    void setSpeed(const std::vector<Uuid>& ids, double speed);
    void moveClip(const Uuid& id, double start, const std::optional<Uuid>& track);
    bool trimClip(const Uuid& id, const std::optional<double>& start, const std::optional<double>& end);
    void detachAudio(const Uuid& id);
    Uuid duplicateClip(const Uuid& id, double start);
    void placeClip(Clip clip);
    void closeGaps(const Uuid& track);
    void setInOut(const std::optional<double>& inPt, const std::optional<double>& outPt);
    void addMarker(double time, const std::string& name, Marker::Tint tint);
    void deleteMarkers(const std::vector<Uuid>& ids, bool all);
    Project croppedTo(double a, double b) const;
    void stampRelativePaths(const std::string& projectDir);
    int resolveMovedMedia(const std::string& projectDir);
    friend bool operator==(const Project& a, const Project& b);
};

struct SavedDocument {
    int version = 1;
    Project project;
    friend bool operator==(const SavedDocument& a, const SavedDocument& b) { return a.version == b.version && a.project == b.project; }
};

inline const Uuid kNewVideo = *Uuid::parse("00000000-0000-0000-0000-0000000000A1");
inline const Uuid kNewAudio = *Uuid::parse("00000000-0000-0000-0000-0000000000A2");

}  // namespace editroom
