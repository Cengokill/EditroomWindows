#include "core/Project.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace editroom {
namespace {

bool near(double a, double b, double e = 1e-6) { return std::abs(a - b) <= e; }

}  // namespace

std::array<double, 3> WheelPoint::offset() const {
    double m = std::min(1.0, std::sqrt(x * x + y * y)) * 0.22;
    if (m <= 0) return {0, 0, 0};
    double a = std::atan2(y, x);
    double third = 2 * 3.14159265358979323846 / 3;
    return {std::cos(a) * m, std::cos(a - third) * m, std::cos(a + third) * m};
}

bool ColorGrade::isNeutral() const {
    ColorGrade g = *this;
    if (!g.look) g.lookIntensity = ColorGrade{}.lookIntensity;
    g.off = false;
    return g == ColorGrade{};
}

double SpeedRamp::speedAt(double s, double mid) const {
    auto blend = [](double a, double b, double u) {
        double e = u * u * (3 - 2 * u);
        return std::exp(std::log(a) + (std::log(b) - std::log(a)) * e);
    };
    if (s < inTo) {
        if (s <= inFrom) return startSpeed;
        return blend(startSpeed, mid, (s - inFrom) / (inTo - inFrom));
    }
    if (s > outFrom) {
        if (s >= outTo) return endSpeed;
        return blend(mid, endSpeed, (s - outFrom) / (outTo - outFrom));
    }
    return mid;
}

std::pair<double, double> SpeedRamp::extremes(double mid) const {
    return {std::min({startSpeed, mid, endSpeed}), std::max({startSpeed, mid, endSpeed})};
}

double SpeedRamp::span(double s0, double s1, double mid) const {
    if (s1 < s0) return -span(s1, s0, mid);
    double total = 0, a = s0;
    double marks[] = {inFrom, inTo, outFrom, outTo, s1};
    for (double m : marks) {
        if (m <= a) continue;
        double b = std::min(m, s1);
        double va = speedAt(a, mid), vb = speedAt(b, mid), vm = speedAt((a + b) / 2, mid);
        if (std::abs(va - vb) < 1e-12 && std::abs(va - vm) < 1e-12) total += (b - a) / va;
        else {
            const int n = 24;
            double h = (b - a) / n;
            double sum = 1 / va + 1 / vb;
            for (int i = 1; i < n; ++i) sum += ((i % 2 == 0) ? 2 : 4) / speedAt(a + i * h, mid);
            total += sum * h / 3;
        }
        a = b;
        if (a >= s1) break;
    }
    return total;
}

double SpeedRamp::source(double s0, double dt, double mid) const {
    if (std::abs(dt) < 1e-12) return s0;
    bool forward = dt > 0;
    double left = std::abs(dt);
    double a = s0;
    std::vector<double> stops;
    for (double m : {inFrom, inTo, outFrom, outTo}) {
        if (forward ? m > s0 : m < s0) stops.push_back(m);
    }
    if (!forward) std::sort(stops.begin(), stops.end(), std::greater<>());
    else std::sort(stops.begin(), stops.end());
    for (double m : stops) {
        double t = std::abs(span(a, m, mid));
        if (t >= left) {
            double lo = 0, hi = 1;
            for (int i = 0; i < 40; ++i) {
                double midu = (lo + hi) / 2;
                if (std::abs(span(a, a + (m - a) * midu, mid)) < left) lo = midu;
                else hi = midu;
            }
            return a + (m - a) * (lo + hi) / 2;
        }
        left -= t;
        a = m;
    }
    double v = speedAt(forward ? a + 1e-9 : a - 1e-9, mid);
    return a + (forward ? 1 : -1) * left * v;
}

SpeedRamp SpeedRamp::shifted(double d) const {
    return {inFrom + d, inTo + d, outFrom + d, outTo + d, startSpeed, endSpeed};
}

SpeedRamp SpeedRamp::mirrored(double length) const {
    return {length - outTo, length - outFrom, length - inTo, length - inFrom, endSpeed, startSpeed};
}

std::optional<SpeedRamp> SpeedRamp::drawn(double s0, double s1, std::array<double, 4> points, double start, double end, double mid) {
    double L = s1 - s0;
    bool hasIn = points[1] - points[0] > 0.001, hasOut = points[3] - points[2] > 0.001;
    if (!(hasIn || hasOut) || L <= 0) return std::nullopt;
    auto at = [&](double f) { return s0 + L * clampd(f, 0, 1); };
    double inF = hasIn ? at(points[0]) : s0, inT = hasIn ? at(points[1]) : s0;
    double outF = hasOut ? std::max(inT, at(points[2])) : s1, outT = hasOut ? std::max(inT, at(points[3])) : s1;
    return SpeedRamp{inF, inT, outF, outT, hasIn ? start : mid, hasOut ? end : mid};
}

void AxisMove::shift(double, double) {}
void AxisMove::fit(double) {}
double AxisMove::at(double t, double length) const {
    if (length <= 1e-9) return from;
    double u = clampd(t / length, 0, 1);
    return from + (to - from) * u;
}
void ZoomMove::shift(double, double) {}
void ZoomMove::fit(double) {}
double ZoomMove::at(double t, double length) const {
    if (length <= 1e-9) return from;
    double u = clampd(t / length, 0, 1);
    u = u * u * (3 - 2 * u);
    return from + (to - from) * u;
}

ClipTransform::At ClipTransform::at(double localT, double length) const {
    return {zoom ? zoom->at(localT, length) : scale, xMove ? xMove->at(localT, length) : x, yMove ? yMove->at(localT, length) : y, rotation};
}

std::optional<TextShadow> ClipMask::dropShadow() const {
    if (!shadow || *shadow <= 0) return std::nullopt;
    double k = std::min(100.0, *shadow) / 100;
    TextShadow s;
    s.opacity = 0.8 * k;
    s.blur = 12 + 48 * k;
    s.distance = 4 + 14 * k;
    return s;
}

bool HueSaturation::isNeutral() const {
    for (auto& s : shifts)
        if (!s.isZero()) return false;
    return true;
}

double LevelsAdjust::gamma() const {
    double g = midtones.value_or(1);
    return clampd(g, 0.01, 9.99);
}

double AudioCrossfade::gain(double t) const {
    double g = 1;
    if (fadeIn && fadeIn->end - fadeIn->start > 1e-6) {
        double k = clampd((t - fadeIn->start) / (fadeIn->end - fadeIn->start), 0, 1);
        g = std::min(g, fadeIn->power ? std::sin(k * 3.14159265358979323846 / 2) : k);
    }
    if (fadeOut && fadeOut->end - fadeOut->start > 1e-6) {
        double k = clampd((fadeOut->end - t) / (fadeOut->end - fadeOut->start), 0, 1);
        g = std::min(g, fadeOut->power ? std::sin(k * 3.14159265358979323846 / 2) : k);
    }
    return g;
}

uint32_t Marker::hex(Tint t) {
    switch (t) {
    case Tint::white: return 0xEDEDEA;
    case Tint::yellow: return 0xF2B33D;
    case Tint::green: return 0x6CC08B;
    case Tint::blue: return 0x5B9BF0;
    case Tint::purple: return 0xB07CF0;
    case Tint::red: return 0xF0503C;
    }
    return 0xF2B33D;
}

double Clip::fadeGain(double t) const {
    double g = 1;
    if (fadeIn > 0) g = std::min(g, fadeApply(inCurve(), (t - start) / fadeIn));
    if (fadeOut > 0) g = std::min(g, fadeApply(outCurve(), (end() - t) / fadeOut));
    return clampd(g, 0, 1);
}

double Clip::sourceTime(double t) const {
    if (ramp && playsSource()) return ramp->source(sourceStart, t - start, speed);
    return sourceStart + (t - start) * speed;
}

double Clip::sourceLength() const {
    if (!isRamped()) return duration * speed;
    return sourceTime(end()) - sourceStart;
}

double Clip::timelineSpan(double s0, double s1) const {
    if (ramp && playsSource()) return ramp->span(s0, s1, speed);
    return (s1 - s0) / speed;
}

void Clip::clampFades() {
    fadeIn = std::min(std::max(0.0, fadeIn), duration);
    fadeOut = std::min(std::max(0.0, fadeOut), duration - fadeIn);
}

void Clip::trimHead(double t) {
    double d = t - start;
    double newSource = sourceTime(t);
    start = t;
    duration -= d;
    if (playsSource()) sourceStart = std::max(0.0, newSource);
    clampFades();
    if (transform) {
        if (transform->zoom) transform->zoom->shift(d, duration);
        if (transform->xMove) transform->xMove->shift(d, duration);
        if (transform->yMove) transform->yMove->shift(d, duration);
    }
}

void Clip::trimTail(double t) {
    duration = t - start;
    clampFades();
    if (transform) {
        if (transform->zoom) transform->zoom->fit(duration);
        if (transform->xMove) transform->xMove->fit(duration);
        if (transform->yMove) transform->yMove->fit(duration);
    }
}

bool operator==(const Clip& a, const Clip& b) {
    return a.id == b.id && a.trackID == b.trackID && a.kind == b.kind && a.assetID == b.assetID && a.start == b.start && a.duration == b.duration &&
           a.sourceStart == b.sourceStart && a.speed == b.speed && a.fadeIn == b.fadeIn && a.fadeOut == b.fadeOut && a.fadeInCurve == b.fadeInCurve &&
           a.fadeOutCurve == b.fadeOutCurve && a.gainDB == b.gainDB && a.linkID == b.linkID && a.color == b.color && a.text == b.text && a.grade == b.grade &&
           a.transform == b.transform && a.transitionIn == b.transitionIn && a.freeze == b.freeze && a.reversed == b.reversed && a.captioned == b.captioned &&
           a.reversedFrom == b.reversedFrom && a.ramp == b.ramp && a.mask == b.mask && a.greenScreen == b.greenScreen && a.dropShadow == b.dropShadow &&
           a.hueSaturation == b.hueSaturation && a.levels == b.levels && a.voiceIsolation == b.voiceIsolation;
}

double Project::duration() const {
    double d = 0;
    for (auto& c : clips) d = std::max(d, c.end());
    return d;
}

const MediaAsset* Project::asset(const std::optional<Uuid>& id) const {
    if (!id) return nullptr;
    for (auto& a : assets)
        if (a.id == *id) return &a;
    return nullptr;
}
MediaAsset* Project::asset(const std::optional<Uuid>& id) {
    return const_cast<MediaAsset*>(static_cast<const Project*>(this)->asset(id));
}

bool Project::isAudible(const Track& track) const {
    if (track.muted) return false;
    bool anySolo = std::any_of(audioTracks.begin(), audioTracks.end(), [](const Track& t) { return t.solo; });
    return !anySolo || track.solo;
}

int Project::indexOf(const Uuid& id) const {
    for (int i = 0; i < (int)clips.size(); ++i)
        if (clips[i].id == id) return i;
    return -1;
}

const Track* Project::track(const Uuid& id) const {
    for (auto& t : videoTracks)
        if (t.id == id) return &t;
    for (auto& t : audioTracks)
        if (t.id == id) return &t;
    return nullptr;
}

bool Project::isLocked(const Uuid& id) const {
    auto* t = track(id);
    return t && t->locked;
}

std::vector<const Track*> Project::tracks(TrackKind kind) const {
    std::vector<const Track*> out;
    auto& src = kind == TrackKind::video ? videoTracks : audioTracks;
    for (auto& t : src) out.push_back(&t);
    return out;
}

Uuid Project::addTrack(TrackKind kind) {
    Track t{kind};
    if (kind == TrackKind::video) videoTracks.push_back(t);
    else audioTracks.push_back(t);
    return t.id;
}

void Project::removeTrack(const Uuid& id) {
    auto drop = [&](std::vector<Track>& tracks) {
        if (tracks.size() <= 1) return false;
        auto it = std::find_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id == id; });
        if (it == tracks.end()) return false;
        tracks.erase(it);
        clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const Clip& c) { return c.trackID == id; }), clips.end());
        return true;
    };
    if (!drop(videoTracks)) drop(audioTracks);
}

void Project::resolveOverlaps(const std::vector<Uuid>& keeping) {
    const double eps = 1e-6;
    auto kept = [&](const Uuid& id) { return std::find(keeping.begin(), keeping.end(), id) != keeping.end(); };
    for (const Clip& m0 : clips) {
        if (!kept(m0.id)) continue;
        Clip m = m0;
        std::vector<Clip> result;
        for (Clip c : clips) {
            if (kept(c.id) || c.trackID != m.trackID || c.end() <= m.start + eps || c.start >= m.end() - eps) {
                result.push_back(c);
                continue;
            }
            bool head = c.start < m.start - eps;
            bool tail = c.end() > m.end() + eps;
            if (head && tail) {
                Clip right = c;
                right.id = Uuid::create();
                right.linkID.reset();
                right.fadeIn = 0;
                right.trimHead(m.end());
                c.fadeOut = 0;
                c.trimTail(m.start);
                result.push_back(c);
                result.push_back(right);
            } else if (head) {
                c.trimTail(m.start);
                result.push_back(c);
            } else if (tail) {
                c.trimHead(m.end());
                result.push_back(c);
            }
        }
        clips = std::move(result);
    }
}

std::vector<Uuid> Project::split(const std::vector<Uuid>& ids, double t) {
    double minDur = 0.5 / fps;
    std::vector<Uuid> created;
    std::vector<std::pair<Uuid, Uuid>> linkMap;
    for (const Uuid& id : ids) {
        int i = indexOf(id);
        if (i < 0) continue;
        if (isLocked(clips[i].trackID)) continue;
        Clip c = clips[i];
        if (!(t > c.start + minDur && t < c.end() - minDur)) continue;
        Clip right = c;
        right.id = Uuid::create();
        right.fadeIn = 0;
        right.trimHead(t);
        if (c.linkID) {
            Uuid mapped;
            bool seen = false;
            for (auto& p : linkMap)
                if (p.first == *c.linkID) {
                    mapped = p.second;
                    seen = true;
                }
            if (!seen) {
                mapped = Uuid::create();
                linkMap.push_back({*c.linkID, mapped});
            }
            right.linkID = mapped;
        }
        clips[i].fadeOut = 0;
        clips[i].trimTail(t);
        clips.push_back(right);
        created.push_back(right.id);
    }
    return created;
}

void Project::removeClips(const std::vector<Uuid>& ids, bool ripple) {
    std::vector<Clip> removed;
    for (auto& c : clips)
        if (std::find(ids.begin(), ids.end(), c.id) != ids.end() && !isLocked(c.trackID)) removed.push_back(c);
    std::sort(removed.begin(), removed.end(), [](const Clip& a, const Clip& b) { return a.start > b.start; });
    clips.erase(std::remove_if(clips.begin(), clips.end(),
                               [&](const Clip& c) {
                                   return std::find(ids.begin(), ids.end(), c.id) != ids.end() && !isLocked(c.trackID);
                               }),
                clips.end());
    if (!ripple) return;
    for (auto& r : removed) {
        for (auto& c : clips)
            if (c.trackID == r.trackID && c.start >= r.end() - 1e-6) c.start = std::max(0.0, c.start - r.duration);
    }
}

void Project::setSpeed(const std::vector<Uuid>& ids, double speedIn) {
    double speed = clampd(speedIn, 0.05, 100);
    struct Change { Uuid id; double oldDur; double newDur; Uuid track; };
    std::vector<Change> changes;
    for (auto& c : clips) {
        if (std::find(ids.begin(), ids.end(), c.id) == ids.end() || isLocked(c.trackID) || !c.playsSource()) continue;
        double old = c.duration;
        double src = c.sourceLength();
        c.speed = speed;
        c.ramp.reset();
        c.duration = src / speed;
        c.clampFades();
        changes.push_back({c.id, old, c.duration, c.trackID});
    }
    std::sort(changes.begin(), changes.end(), [](const Change& a, const Change& b) { return a.oldDur < b.oldDur; });
    for (auto& ch : changes) {
        int i = indexOf(ch.id);
        if (i < 0) continue;
        double delta = clips[i].duration - ch.oldDur;
        double after = clips[i].end() - delta;
        for (auto& o : clips) {
            if (o.trackID == ch.track && o.id != ch.id && o.start >= after - 1e-6) o.start += delta;
        }
    }
}

void Project::moveClip(const Uuid& id, double newStart, const std::optional<Uuid>& newTrack) {
    int i = indexOf(id);
    if (i < 0 || isLocked(clips[i].trackID)) return;
    std::vector<Uuid> linked;
    if (clips[i].linkID) {
        for (auto& c : clips)
            if (c.linkID == clips[i].linkID) linked.push_back(c.id);
    } else linked.push_back(id);
    double delta = newStart - clips[i].start;
    if (newTrack && track(*newTrack) && track(*newTrack)->kind != trackKindOf(clips[i].kind)) return;
    for (auto& lid : linked) {
        int j = indexOf(lid);
        if (j < 0 || isLocked(clips[j].trackID)) continue;
        clips[j].start += delta;
        if (lid == id && newTrack) {
            const Track* dest = track(*newTrack);
            if (dest && dest->kind == trackKindOf(clips[j].kind)) clips[j].trackID = *newTrack;
        }
    }
    resolveOverlaps(linked);
}

bool Project::trimClip(const Uuid& id, const std::optional<double>& newStart, const std::optional<double>& newEnd) {
    int i = indexOf(id);
    if (i < 0 || isLocked(clips[i].trackID)) return false;
    double minDur = 0.5 / fps;
    if (newStart && *newStart < clips[i].end() - minDur) clips[i].trimHead(*newStart);
    if (newEnd && *newEnd > clips[i].start + minDur) clips[i].trimTail(*newEnd);
    if (clips[i].duration < minDur) return false;
    return true;
}

void Project::detachAudio(const Uuid& id) {
    int i = indexOf(id);
    if (i < 0) return;
    auto link = clips[i].linkID;
    if (!link) return;
    for (auto& c : clips)
        if (c.linkID == link) c.linkID.reset();
}

Uuid Project::duplicateClip(const Uuid& id, double at) {
    int i = indexOf(id);
    if (i < 0) return {};
    auto link = clips[i].linkID;
    Uuid newLink = link ? Uuid::create() : Uuid{};
    Uuid first;
    double delta = at - clips[i].start;
    std::vector<Uuid> created;
    for (const Clip& c : clips) {
        if (c.id != id && (!link || c.linkID != link)) continue;
        Clip n = c;
        n.id = Uuid::create();
        n.start += delta;
        if (link) n.linkID = newLink;
        if (first.isNil()) first = n.id;
        clips.push_back(n);
        created.push_back(n.id);
    }
    resolveOverlaps(created);
    return first;
}

void Project::placeClip(Clip clip) {
    if (isLocked(clip.trackID)) return;
    if (clip.duration < minClip) clip.duration = minClip;
    clips.push_back(clip);
    resolveOverlaps({clip.id});
}

void Project::closeGaps(const Uuid& track) {
    auto on = clips;
    std::vector<Clip*> row;
    for (auto& c : clips)
        if (c.trackID == track) row.push_back(&c);
    std::sort(row.begin(), row.end(), [](Clip* a, Clip* b) { return a->start < b->start; });
    double t = 0;
    for (auto* c : row) {
        c->start = t;
        t = c->end();
    }
}

void Project::setInOut(const std::optional<double>& inPt, const std::optional<double>& outPt) {
    inPoint = inPt;
    outPoint = outPt;
}

void Project::addMarker(double time, const std::string& name, Marker::Tint tint) {
    if (!markers) markers = std::vector<Marker>{};
    Marker m;
    m.time = snapFrame(time);
    m.name = name;
    m.tint = tint;
    markers->push_back(m);
}

void Project::deleteMarkers(const std::vector<Uuid>& ids, bool all) {
    if (!markers) return;
    if (all) {
        markers.reset();
        return;
    }
    markers->erase(std::remove_if(markers->begin(), markers->end(),
                                  [&](const Marker& m) { return std::find(ids.begin(), ids.end(), m.id) != ids.end(); }),
                   markers->end());
}

Project Project::croppedTo(double a, double b) const {
    Project p = *this;
    p.inPoint.reset();
    p.outPoint.reset();
    std::vector<Clip> kept;
    for (auto c : p.clips) {
        if (c.end() <= a + 1e-6 || c.start >= b - 1e-6) continue;
        if (c.start < a) c.trimHead(a);
        if (c.end() > b) c.trimTail(b);
        c.start -= a;
        kept.push_back(c);
    }
    p.clips = kept;
    return p;
}

void Project::stampRelativePaths(const std::string& projectDir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto rel = [&](const std::string& path) -> std::string {
        auto r = fs::relative(fs::path(path), fs::path(projectDir), ec);
        if (ec) return path;
        return r.generic_string();
    };
    for (auto& a : assets) a.relativePath = rel(a.path);
    if (folders)
        for (auto& f : *folders) f.relativePath = rel(f.path);
}

int Project::resolveMovedMedia(const std::string& projectDir) {
    namespace fs = std::filesystem;
    int found = 0;
    for (auto& a : assets) {
        if (fs::exists(a.path)) continue;
        if (!a.relativePath) continue;
        auto candidate = (fs::path(projectDir) / *a.relativePath).lexically_normal();
        if (fs::exists(candidate)) {
            a.path = candidate.string();
            ++found;
        }
    }
    return found;
}

bool operator==(const Project& a, const Project& b) {
    return a.width == b.width && a.height == b.height && a.fps == b.fps && a.hdr == b.hdr && a.settingsLocked == b.settingsLocked &&
           a.videoTracks == b.videoTracks && a.audioTracks == b.audioTracks && a.clips == b.clips && a.assets == b.assets &&
           a.exportName == b.exportName && a.exportDir == b.exportDir && a.markers == b.markers && a.inPoint == b.inPoint && a.outPoint == b.outPoint &&
           a.magicHistory == b.magicHistory && a.captions == b.captions && a.captionFixes == b.captionFixes && a.folders == b.folders &&
           a.hiddenMedia == b.hiddenMedia;
}

}  // namespace editroom
