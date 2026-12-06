#include "persist/RoomDocument.h"

#include "third_party/nlohmann/json.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace editroom {
namespace {

using json = nlohmann::json;

Uuid reqId(const json& j, const char* key) {
    if (!j.contains(key) || !j[key].is_string()) throw RoomError(std::string("missing uuid ") + key);
    auto id = Uuid::parse(j[key].get<std::string>());
    if (!id) throw RoomError(std::string("invalid uuid ") + key);
    return *id;
}

std::optional<Uuid> optId(const json& j, const char* key) {
    if (!j.contains(key) || j[key].is_null()) return std::nullopt;
    if (!j[key].is_string()) throw RoomError(std::string("invalid uuid ") + key);
    auto id = Uuid::parse(j[key].get<std::string>());
    if (!id) throw RoomError(std::string("invalid uuid ") + key);
    return *id;
}

template <class T>
T getOr(const json& j, const char* key, T fallback) {
    if (!j.contains(key) || j[key].is_null()) return fallback;
    return j[key].get<T>();
}

Rgba rgba(const json& j) {
    Rgba c;
    c.r = getOr(j, "r", 0.0);
    c.g = getOr(j, "g", 0.0);
    c.b = getOr(j, "b", 0.0);
    c.a = getOr(j, "a", 1.0);
    return c;
}

json rgbaJ(const Rgba& c) { return json{{"r", c.r}, {"g", c.g}, {"b", c.b}, {"a", c.a}}; }

const char* kindStr(ClipKind k) {
    switch (k) {
    case ClipKind::video: return "video";
    case ClipKind::audio: return "audio";
    case ClipKind::image: return "image";
    case ClipKind::solid: return "solid";
    case ClipKind::text: return "text";
    }
    return "video";
}
ClipKind kindOf(const std::string& s) {
    if (s == "audio") return ClipKind::audio;
    if (s == "image") return ClipKind::image;
    if (s == "solid") return ClipKind::solid;
    if (s == "text") return ClipKind::text;
    if (s == "video") return ClipKind::video;
    throw RoomError("unknown clip kind");
}

const char* fadeStr(FadeCurve c) {
    switch (c) {
    case FadeCurve::linear: return "linear";
    case FadeCurve::easeIn: return "easeIn";
    case FadeCurve::easeOut: return "easeOut";
    case FadeCurve::smooth: return "smooth";
    }
    return "linear";
}
FadeCurve fadeOf(const std::string& s) {
    if (s == "easeIn") return FadeCurve::easeIn;
    if (s == "easeOut") return FadeCurve::easeOut;
    if (s == "smooth") return FadeCurve::smooth;
    return FadeCurve::linear;
}

Track trackOf(const json& j, TrackKind expected) {
    Track t{expected};
    t.id = reqId(j, "id");
    if (j.contains("kind")) t.kind = j["kind"] == "audio" ? TrackKind::audio : TrackKind::video;
    t.hidden = getOr(j, "hidden", false);
    t.muted = getOr(j, "muted", false);
    t.gainDB = getOr(j, "gainDB", 0.0);
    t.solo = getOr(j, "solo", false);
    t.locked = getOr(j, "locked", false);
    t.duckUnder = optId(j, "duckUnder");
    t.duckDB = getOr(j, "duckDB", -12.0);
    t.name = getOr(j, "name", std::string());
    return t;
}

json trackJ(const Track& t) {
    json j{{"id", t.id.str()}, {"kind", t.kind == TrackKind::audio ? "audio" : "video"}, {"hidden", t.hidden}, {"muted", t.muted},
           {"gainDB", t.gainDB}, {"solo", t.solo}, {"locked", t.locked}, {"duckDB", t.duckDB}};
    if (t.duckUnder) j["duckUnder"] = t.duckUnder->str();
    if (!t.name.empty()) j["name"] = t.name;
    return j;
}

TextStyle textOf(const json& j) {
    TextStyle t;
    if (!j.is_object()) return t;
    t.string = getOr(j, "string", t.string);
    t.fontName = getOr(j, "fontName", t.fontName);
    t.bold = getOr(j, "bold", t.bold);
    t.size = getOr(j, "size", t.size);
    if (j.contains("color")) t.color = rgba(j["color"]);
    t.x = getOr(j, "x", t.x);
    t.y = getOr(j, "y", t.y);
    if (j.contains("outline") && j["outline"].is_object()) {
        TextOutline o;
        o.on = getOr(j["outline"], "on", true);
        if (j["outline"].contains("color")) o.color = rgba(j["outline"]["color"]);
        o.width = getOr(j["outline"], "width", 6.0);
        t.outline = o;
    }
    if (j.contains("shadow") && j["shadow"].is_object()) {
        TextShadow s;
        s.on = getOr(j["shadow"], "on", true);
        if (j["shadow"].contains("color")) s.color = rgba(j["shadow"]["color"]);
        s.opacity = getOr(j["shadow"], "opacity", 0.6);
        s.blur = getOr(j["shadow"], "blur", 14.0);
        s.distance = getOr(j["shadow"], "distance", 5.0);
        t.shadow = s;
    }
    return t;
}

json textJ(const TextStyle& t) {
    json j{{"string", t.string}, {"fontName", t.fontName}, {"bold", t.bold}, {"size", t.size}, {"color", rgbaJ(t.color)}, {"x", t.x}, {"y", t.y}};
    if (t.outline)
        j["outline"] = json{{"on", t.outline->on}, {"color", rgbaJ(t.outline->color)}, {"width", t.outline->width}};
    if (t.shadow)
        j["shadow"] = json{{"on", t.shadow->on}, {"color", rgbaJ(t.shadow->color)}, {"opacity", t.shadow->opacity}, {"blur", t.shadow->blur},
                           {"distance", t.shadow->distance}};
    return j;
}

ColorGrade gradeOf(const json& j) {
    ColorGrade g;
    if (j.contains("look") && j["look"].is_string()) g.look = j["look"].get<std::string>();
    g.lookIntensity = getOr(j, "lookIntensity", 1.0);
    g.exposure = getOr(j, "exposure", 0.0);
    g.contrast = getOr(j, "contrast", 0.0);
    g.saturation = getOr(j, "saturation", 0.0);
    g.temperature = getOr(j, "temperature", 0.0);
    g.tint = getOr(j, "tint", 0.0);
    auto wheel = [](const json& w) {
        WheelPoint p;
        p.x = getOr(w, "x", 0.0);
        p.y = getOr(w, "y", 0.0);
        return p;
    };
    if (j.contains("shadows")) g.shadows = wheel(j["shadows"]);
    if (j.contains("midtones")) g.midtones = wheel(j["midtones"]);
    if (j.contains("highlights")) g.highlights = wheel(j["highlights"]);
    g.shadowsLevel = getOr(j, "shadowsLevel", 0.0);
    g.midtonesLevel = getOr(j, "midtonesLevel", 0.0);
    g.highlightsLevel = getOr(j, "highlightsLevel", 0.0);
    g.off = getOr(j, "off", false);
    return g;
}

json gradeJ(const ColorGrade& g) {
    json j{{"lookIntensity", g.lookIntensity},
           {"exposure", g.exposure},
           {"contrast", g.contrast},
           {"saturation", g.saturation},
           {"temperature", g.temperature},
           {"tint", g.tint},
           {"shadows", {{"x", g.shadows.x}, {"y", g.shadows.y}}},
           {"midtones", {{"x", g.midtones.x}, {"y", g.midtones.y}}},
           {"highlights", {{"x", g.highlights.x}, {"y", g.highlights.y}}},
           {"shadowsLevel", g.shadowsLevel},
           {"midtonesLevel", g.midtonesLevel},
           {"highlightsLevel", g.highlightsLevel},
           {"off", g.off}};
    if (g.look) j["look"] = *g.look;
    return j;
}

Clip clipOf(const json& j) {
    if (!j.is_object()) throw RoomError("clip must be an object");
    Clip c;
    c.id = reqId(j, "id");
    c.trackID = reqId(j, "trackID");
    if (!j.contains("kind")) throw RoomError("clip missing kind");
    c.kind = kindOf(j["kind"].get<std::string>());
    c.assetID = optId(j, "assetID");
    if (!j.contains("start") || !j.contains("duration")) throw RoomError("clip missing time");
    c.start = j["start"].get<double>();
    c.duration = j["duration"].get<double>();
    c.sourceStart = getOr(j, "sourceStart", 0.0);
    c.speed = getOr(j, "speed", 1.0);
    c.fadeIn = getOr(j, "fadeIn", 0.0);
    c.fadeOut = getOr(j, "fadeOut", 0.0);
    if (j.contains("fadeInCurve") && j["fadeInCurve"].is_string()) c.fadeInCurve = fadeOf(j["fadeInCurve"]);
    if (j.contains("fadeOutCurve") && j["fadeOutCurve"].is_string()) c.fadeOutCurve = fadeOf(j["fadeOutCurve"]);
    c.gainDB = getOr(j, "gainDB", 0.0);
    c.linkID = optId(j, "linkID");
    if (j.contains("color")) c.color = rgba(j["color"]);
    if (j.contains("text")) c.text = textOf(j["text"]);
    if (j.contains("grade") && j["grade"].is_object()) c.grade = gradeOf(j["grade"]);
    if (j.contains("transform") && j["transform"].is_object()) {
        const json& t = j["transform"];
        ClipTransform tf;
        // A hand-edited file must not drive the compositor outside what the inspector allows.
        tf.scale = clampd(getOr(t, "scale", 1.0), ClipTransform::scaleMin, ClipTransform::scaleMax);
        tf.x = clampd(getOr(t, "x", 0.0), -10, 10);
        tf.y = clampd(getOr(t, "y", 0.0), -10, 10);
        tf.rotation = clampd(getOr(t, "rotation", 0.0), -360, 360);
        auto axis = [&](const char* key) -> std::optional<AxisMove> {
            if (!t.contains(key) || !t[key].is_object()) return std::nullopt;
            return AxisMove{clampd(getOr(t[key], "from", 0.0), -10, 10), clampd(getOr(t[key], "to", 0.0), -10, 10)};
        };
        if (t.contains("zoom") && t["zoom"].is_object())
            tf.zoom = ZoomMove{clampd(getOr(t["zoom"], "from", 1.0), ClipTransform::scaleMin, ClipTransform::scaleMax),
                               clampd(getOr(t["zoom"], "to", 1.0), ClipTransform::scaleMin, ClipTransform::scaleMax)};
        tf.xMove = axis("xMove");
        tf.yMove = axis("yMove");
        c.transform = tf;
    }
    if (j.contains("freeze") && j["freeze"].is_boolean()) c.freeze = j["freeze"].get<bool>();
    if (j.contains("reversed") && j["reversed"].is_boolean()) c.reversed = j["reversed"].get<bool>();
    if (j.contains("captioned") && j["captioned"].is_boolean()) c.captioned = j["captioned"].get<bool>();
    if (j.contains("transitionIn") && j["transitionIn"].is_object()) {
        Transition tr;
        std::string k = getOr(j["transitionIn"], "kind", std::string("dissolve"));
        tr.kind = k == "wipe" ? TransitionKind::wipe : k == "dipToBlack" ? TransitionKind::dipToBlack : TransitionKind::dissolve;
        tr.duration = getOr(j["transitionIn"], "duration", 0.5);
        c.transitionIn = tr;
    }
    if (j.contains("ramp") && j["ramp"].is_object()) {
        SpeedRamp r;
        r.inFrom = getOr(j["ramp"], "inFrom", 0.0);
        r.inTo = getOr(j["ramp"], "inTo", 0.0);
        r.outFrom = getOr(j["ramp"], "outFrom", 0.0);
        r.outTo = getOr(j["ramp"], "outTo", 0.0);
        r.startSpeed = getOr(j["ramp"], "startSpeed", 1.0);
        r.endSpeed = getOr(j["ramp"], "endSpeed", 1.0);
        c.ramp = r;
    }
    return c;
}

json clipJ(const Clip& c) {
    json j{{"id", c.id.str()},
           {"trackID", c.trackID.str()},
           {"kind", kindStr(c.kind)},
           {"start", c.start},
           {"duration", c.duration},
           {"sourceStart", c.sourceStart},
           {"speed", c.speed},
           {"fadeIn", c.fadeIn},
           {"fadeOut", c.fadeOut},
           {"gainDB", c.gainDB},
           {"color", rgbaJ(c.color)},
           {"text", textJ(c.text)}};
    if (c.assetID) j["assetID"] = c.assetID->str();
    if (c.fadeInCurve) j["fadeInCurve"] = fadeStr(*c.fadeInCurve);
    if (c.fadeOutCurve) j["fadeOutCurve"] = fadeStr(*c.fadeOutCurve);
    if (c.linkID) j["linkID"] = c.linkID->str();
    if (c.grade) j["grade"] = gradeJ(*c.grade);
    if (c.transform) {
        const ClipTransform& t = *c.transform;
        json tj{{"scale", t.scale}, {"x", t.x}, {"y", t.y}, {"rotation", t.rotation}};
        if (t.zoom) tj["zoom"] = json{{"from", t.zoom->from}, {"to", t.zoom->to}};
        if (t.xMove) tj["xMove"] = json{{"from", t.xMove->from}, {"to", t.xMove->to}};
        if (t.yMove) tj["yMove"] = json{{"from", t.yMove->from}, {"to", t.yMove->to}};
        j["transform"] = tj;
    }
    if (c.freeze) j["freeze"] = *c.freeze;
    if (c.reversed) j["reversed"] = *c.reversed;
    if (c.captioned) j["captioned"] = *c.captioned;
    if (c.transitionIn) {
        const char* k = c.transitionIn->kind == TransitionKind::wipe ? "wipe" : c.transitionIn->kind == TransitionKind::dipToBlack ? "dipToBlack" : "dissolve";
        j["transitionIn"] = json{{"kind", k}, {"duration", c.transitionIn->duration}};
    }
    if (c.ramp)
        j["ramp"] = json{{"inFrom", c.ramp->inFrom}, {"inTo", c.ramp->inTo}, {"outFrom", c.ramp->outFrom}, {"outTo", c.ramp->outTo},
                         {"startSpeed", c.ramp->startSpeed}, {"endSpeed", c.ramp->endSpeed}};
    return j;
}

MediaAsset assetOf(const json& j) {
    MediaAsset a;
    a.id = reqId(j, "id");
    a.path = getOr(j, "path", std::string());
    a.name = getOr(j, "name", std::string());
    if (j.contains("relativePath") && j["relativePath"].is_string()) a.relativePath = j["relativePath"].get<std::string>();
    if (j.contains("playablePath") && j["playablePath"].is_string()) a.playablePath = j["playablePath"].get<std::string>();
    std::string k = getOr(j, "kind", std::string("video"));
    a.kind = k == "audio" ? MediaKind::audio : k == "image" ? MediaKind::image : MediaKind::video;
    a.duration = getOr(j, "duration", 0.0);
    a.width = getOr(j, "width", 0);
    a.height = getOr(j, "height", 0);
    a.fps = getOr(j, "fps", 0.0);
    a.hasAudio = getOr(j, "hasAudio", false);
    return a;
}

json assetJ(const MediaAsset& a) {
    json j{{"id", a.id.str()}, {"path", a.path}, {"name", a.name}, {"kind", a.kind == MediaKind::audio ? "audio" : a.kind == MediaKind::image ? "image" : "video"},
           {"duration", a.duration}, {"width", a.width}, {"height", a.height}, {"fps", a.fps}, {"hasAudio", a.hasAudio}};
    if (a.relativePath) j["relativePath"] = *a.relativePath;
    if (a.playablePath) j["playablePath"] = *a.playablePath;
    return j;
}

Project projectOf(const json& j) {
    if (!j.is_object()) throw RoomError("project must be an object");
    Project p;
    p.width = getOr(j, "width", 1920);
    p.height = getOr(j, "height", 1080);
    p.fps = getOr(j, "fps", 30.0);
    if (j.contains("hdr") && j["hdr"].is_boolean()) p.hdr = j["hdr"].get<bool>();
    p.settingsLocked = getOr(j, "settingsLocked", false);
    if (j.contains("videoTracks")) {
        if (!j["videoTracks"].is_array()) throw RoomError("videoTracks must be an array");
        p.videoTracks.clear();
        for (auto& t : j["videoTracks"]) p.videoTracks.push_back(trackOf(t, TrackKind::video));
    }
    if (j.contains("audioTracks")) {
        if (!j["audioTracks"].is_array()) throw RoomError("audioTracks must be an array");
        p.audioTracks.clear();
        for (auto& t : j["audioTracks"]) p.audioTracks.push_back(trackOf(t, TrackKind::audio));
    }
    if (j.contains("clips")) {
        if (!j["clips"].is_array()) throw RoomError("clips must be an array");
        for (auto& c : j["clips"]) p.clips.push_back(clipOf(c));
    }
    if (j.contains("assets")) {
        if (!j["assets"].is_array()) throw RoomError("assets must be an array");
        for (auto& a : j["assets"]) p.assets.push_back(assetOf(a));
    }
    if (j.contains("exportName") && j["exportName"].is_string()) p.exportName = j["exportName"].get<std::string>();
    if (j.contains("exportDir") && j["exportDir"].is_string()) p.exportDir = j["exportDir"].get<std::string>();
    if (j.contains("inPoint") && j["inPoint"].is_number()) p.inPoint = j["inPoint"].get<double>();
    if (j.contains("outPoint") && j["outPoint"].is_number()) p.outPoint = j["outPoint"].get<double>();
    if (j.contains("markers") && j["markers"].is_array()) {
        p.markers = std::vector<Marker>{};
        for (auto& m : j["markers"]) {
            Marker mk;
            mk.id = reqId(m, "id");
            mk.time = getOr(m, "time", 0.0);
            mk.name = getOr(m, "name", std::string());
            std::string tint = getOr(m, "tint", std::string("yellow"));
            if (tint == "white") mk.tint = Marker::Tint::white;
            else if (tint == "green") mk.tint = Marker::Tint::green;
            else if (tint == "blue") mk.tint = Marker::Tint::blue;
            else if (tint == "purple") mk.tint = Marker::Tint::purple;
            else if (tint == "red") mk.tint = Marker::Tint::red;
            p.markers->push_back(mk);
        }
    }
    return p;
}

json projectJ(const Project& p) {
    json j{{"width", p.width}, {"height", p.height}, {"fps", p.fps}, {"settingsLocked", p.settingsLocked}};
    if (p.hdr) j["hdr"] = *p.hdr;
    j["videoTracks"] = json::array();
    for (auto& t : p.videoTracks) j["videoTracks"].push_back(trackJ(t));
    j["audioTracks"] = json::array();
    for (auto& t : p.audioTracks) j["audioTracks"].push_back(trackJ(t));
    j["clips"] = json::array();
    for (auto& c : p.clips) j["clips"].push_back(clipJ(c));
    j["assets"] = json::array();
    for (auto& a : p.assets) j["assets"].push_back(assetJ(a));
    if (p.exportName) j["exportName"] = *p.exportName;
    if (p.exportDir) j["exportDir"] = *p.exportDir;
    if (p.inPoint) j["inPoint"] = *p.inPoint;
    if (p.outPoint) j["outPoint"] = *p.outPoint;
    if (p.markers) {
        j["markers"] = json::array();
        for (auto& m : *p.markers) {
            const char* tint = "yellow";
            switch (m.tint) {
            case Marker::Tint::white: tint = "white"; break;
            case Marker::Tint::green: tint = "green"; break;
            case Marker::Tint::blue: tint = "blue"; break;
            case Marker::Tint::purple: tint = "purple"; break;
            case Marker::Tint::red: tint = "red"; break;
            default: break;
            }
            j["markers"].push_back(json{{"id", m.id.str()}, {"time", m.time}, {"name", m.name}, {"tint", tint}});
        }
    }
    return j;
}

}  // namespace

SavedDocument readRoom(const std::string& text) {
    json root = json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) throw RoomError("document must be a JSON object");
    if (!root.contains("version") || !root["version"].is_number()) throw RoomError("missing version");
    SavedDocument doc;
    doc.version = root["version"].get<int>();
    if (!root.contains("project")) throw RoomError("missing project");
    doc.project = projectOf(root["project"]);
    return doc;
}

std::string writeRoom(const SavedDocument& doc) {
    json root{{"version", doc.version}, {"project", projectJ(doc.project)}};
    return root.dump(2);
}

void saveRoomFile(const std::string& path, const SavedDocument& doc) {
    namespace fs = std::filesystem;
    fs::path dest(path);
    fs::path tmp = dest;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        if (!out) throw RoomError("could not write project");
        auto text = writeRoom(doc);
        out.write(text.data(), (std::streamsize)text.size());
        if (!out) throw RoomError("could not write project");
    }
    std::error_code ec;
    fs::rename(tmp, dest, ec);
    if (ec) {
        fs::remove(dest, ec);
        fs::rename(tmp, dest, ec);
        if (ec) throw RoomError("could not replace project file");
    }
}

SavedDocument loadRoomFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw RoomError("could not open project");
    std::stringstream buf;
    buf << in.rdbuf();
    return readRoom(buf.str());
}

}  // namespace editroom
