#include "magic/ClaudeBackend.h"

#include "third_party/nlohmann/json.hpp"
#include "ui/EditOps.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace editroom {
namespace {
using json = nlohmann::json;

const char* kTools =
    "Tools (each edit is an object with a \"tool\" field):\n"
    "- {\"tool\":\"add_title\",\"text\":str,\"start\":seconds,\"duration\":seconds}  text title on the top video track\n"
    "- {\"tool\":\"split_clip\",\"clip\":id,\"at\":seconds}  cut a clip in two\n"
    "- {\"tool\":\"delete_clip\",\"clip\":id,\"ripple\":bool}  remove a clip (ripple closes the gap)\n"
    "- {\"tool\":\"set_speed\",\"clip\":id,\"percent\":25..3000}  100 = normal\n"
    "- {\"tool\":\"set_volume\",\"clip\":id,\"db\":number}  0 = unchanged, negative = quieter\n"
    "- {\"tool\":\"move_clip\",\"clip\":id,\"start\":seconds}\n"
    "- {\"tool\":\"trim_clip\",\"clip\":id,\"start\":seconds,\"end\":seconds}  either one optional\n"
    "- {\"tool\":\"set_fades\",\"clip\":id,\"fade_in\":seconds,\"fade_out\":seconds}\n"
    "- {\"tool\":\"set_rotation\",\"clip\":id,\"degrees\":-360..360}  rotate the picture clockwise around its centre (0 = upright)\n"
    "- {\"tool\":\"set_marker\",\"time\":seconds,\"name\":str}\n";

// The first balanced {...} in the text (Claude may wrap its answer in a code fence).
std::string firstObject(const std::string& text) {
    size_t start = text.find('{');
    if (start == std::string::npos) return {};
    int depth = 0;
    bool inString = false, escape = false;
    for (size_t i = start; i < text.size(); ++i) {
        char c = text[i];
        if (inString) {
            if (escape) escape = false;
            else if (c == '\\') escape = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) return text.substr(start, i - start + 1);
    }
    return {};
}
}  // namespace

ClaudeRequest buildClaudeRequest(const Project& project, const std::vector<Uuid>& selection, double playhead, const std::string& request) {
    ClaudeRequest out;
    json clips = json::array();
    for (const Clip& c : project.clips) {
        out.clipIds.push_back(c.id);
        std::string name;
        if (c.kind == ClipKind::text) name = c.text.string;
        else if (const MediaAsset* a = project.asset(c.assetID)) name = a->name;
        const Track* t = project.track(c.trackID);
        clips.push_back({{"id", "c" + std::to_string(out.clipIds.size())},
                         {"kind", c.kind == ClipKind::video ? "video" : c.kind == ClipKind::audio ? "audio" : c.kind == ClipKind::image ? "image" : c.kind == ClipKind::solid ? "solid" : "text"},
                         {"name", name},
                         {"track", t ? (t->kind == TrackKind::video ? "video" : "audio") : ""},
                         {"start", std::round(c.start * 100) / 100},
                         {"duration", std::round(c.duration * 100) / 100},
                         {"speed", c.speed},
                         {"volume_db", c.gainDB},
                         {"selected", std::find(selection.begin(), selection.end(), c.id) != selection.end()}});
    }
    json library = json::array();
    for (const MediaAsset& a : project.assets) {
        out.assetIds.push_back(a.id);
        library.push_back({{"id", "m" + std::to_string(out.assetIds.size())},
                           {"name", a.name},
                           {"kind", a.kind == MediaKind::video ? "video" : a.kind == MediaKind::audio ? "audio" : "image"},
                           {"duration", std::round(a.duration * 100) / 100},
                           {"width", a.width},
                           {"height", a.height},
                           {"has_audio", a.hasAudio}});
    }
    json ctx = {{"library", library}, {"sequence", {{"width", project.width}, {"height", project.height}, {"fps", project.fps}, {"duration", std::round(project.duration() * 100) / 100}}},
                {"playhead", std::round(playhead * 100) / 100},
                {"clips", clips}};
    out.brief =
        "You are Magic, the editing assistant of Editroom, a video editor. The user describes an edit in plain language. "
        "Work out the edits and answer with ONLY one JSON object, no other text and no code fence:\n"
        "{\"say\": \"one short sentence for the user, in the user's language\", \"edits\": [ ... ]}\n"
        "You have no callable tools and cannot read files: do not try to call anything. The \"tools\" below are only the kinds of edit you may write in your JSON answer, and Editroom applies them for you. They are all available, including add_media for the library items. "
        "Use only the edit kinds below. Times are in seconds on the timeline. 'selected' clips are what the user means by 'this clip'. "
        "'playhead' is 'here' or 'now'. The timeline can be empty while the library holds media the user imported: then build the edit from the library with add_media. Give each add_media an \"as\" name (for example \"n1\") and later edits in the same answer can use that name as \"clip\" (its audio part is \"n1_audio\"). Make only the edits that were asked for. If nothing can be done, return an empty edits list and explain in \"say\".\n\n" +
        std::string(kTools) + "\nProject:\n" + ctx.dump() + "\n\nRequest: " + request + "\n";
    return out;
}

MagicResult applyClaudeAnswer(Project& p, const ClaudeRequest& request, const std::string& cliOutput) {
    MagicResult r;
    json outer = json::parse(cliOutput, nullptr, false);
    std::string text;
    if (outer.is_object()) {
        if (outer.value("is_error", false)) {
            r.note = outer.value("result", std::string("Claude reported an error."));
            return r;
        }
        text = outer.value("result", std::string());
    } else text = cliOutput;
    json answer = json::parse(firstObject(text), nullptr, false);
    if (!answer.is_object()) {
        r.note = text.empty() ? "Claude sent no answer." : text.substr(0, 400);
        return r;
    }
    std::map<std::string, Uuid> aliases;
    auto lookup = [&](const json& in) -> std::optional<Uuid> {
        std::string id = in.value("clip", "");
        if (auto it = aliases.find(id); it != aliases.end()) return p.indexOf(it->second) >= 0 ? std::optional<Uuid>(it->second) : std::nullopt;
        if (id.size() < 2 || id[0] != 'c') return std::nullopt;
        int n = std::atoi(id.c_str() + 1);
        if (n < 1 || n > (int)request.clipIds.size()) return std::nullopt;
        Uuid u = request.clipIds[n - 1];
        return p.indexOf(u) >= 0 ? std::optional<Uuid>(u) : std::nullopt;
    };
    int done = 0, failed = 0;
    std::vector<std::string> reasons;
    if (answer.contains("edits") && answer["edits"].is_array())
        for (const json& original : answer["edits"]) {
            if (!original.is_object()) continue;
            json in = original;
            std::string name = in.value("tool", "");
            bool ok = true;
            std::string why;
            // Claude sometimes "moves" a library item (m3) instead of adding it: treat that as add_media.
            if (name != "add_media" && in.value("clip", "").rfind("m", 0) == 0 && !in.contains("asset")) {
                in["asset"] = in["clip"];
                name = "add_media";
            }
            if (name == "add_title") {
                Clip c;
                c.kind = ClipKind::text;
                c.start = std::max(0.0, in.value("start", 0.0));
                c.duration = std::max(0.2, in.value("duration", 3.0));
                c.text.string = in.value("text", "Text");
                c.fadeIn = c.fadeOut = 0.2;
                c.trackID = p.videoTracks.back().id;
                p.placeClip(c);
            } else if (name == "add_media") {
                std::string id;
                for (const char* key : {"asset", "media", "item", "id", "source", "clip"})
                    if (in.contains(key) && in[key].is_string()) {
                        id = in[key].get<std::string>();
                        break;
                    }
                int n = id.size() > 1 && id[0] == 'm' ? std::atoi(id.c_str() + 1) : 0;
                if (n >= 1 && n <= (int)request.assetIds.size()) {
                    auto created = ops::placeAssetIn(p, request.assetIds[n - 1], std::max(0.0, in.value("start", 0.0)));
                    ok = !created.empty();
                    std::string alias = in.value("as", "");
                    if (ok && !alias.empty()) {
                        aliases[alias] = created[0];
                        if (created.size() > 1) aliases[alias + "_audio"] = created[1];
                    }
                } else ok = false;
            } else if (name == "set_marker") {
                p.addMarker(std::max(0.0, in.value("time", 0.0)), in.value("name", ""), Marker::Tint::yellow);
            } else if (auto id = lookup(in)) {
                if (name == "split_clip") p.split({*id}, in.value("at", 0.0));
                else if (name == "delete_clip") p.removeClips({*id}, in.value("ripple", false));
                else if (name == "set_speed") p.setSpeed({*id}, clampd(in.value("percent", 100.0), 25, 3000) / 100.0);
                else if (name == "move_clip") p.moveClip(*id, std::max(0.0, in.value("start", 0.0)), std::nullopt);
                else if (name == "trim_clip") {
                    std::optional<double> s, e;
                    if (in.contains("start") && in["start"].is_number()) s = in["start"].get<double>();
                    if (in.contains("end") && in["end"].is_number()) e = in["end"].get<double>();
                    ok = p.trimClip(*id, s, e);
                } else {
                    Clip& c = p.clips[p.indexOf(*id)];
                    if (name == "set_rotation") {
                        if (!c.isTransformable() || !in.contains("degrees") || !in["degrees"].is_number()) ok = false;
                        else {
                            if (!c.transform) c.transform = ClipTransform{};
                            c.transform->rotation = clampd(in.value("degrees", 0.0), -360, 360);
                            if (c.transform->isIdentity()) c.transform.reset();
                        }
                    } else if (name == "set_volume") c.gainDB = clampd(in.value("db", 0.0), -60, 24);
                    else if (name == "set_fades") {
                        c.fadeIn = std::max(0.0, in.value("fade_in", c.fadeIn));
                        c.fadeOut = std::max(0.0, in.value("fade_out", c.fadeOut));
                        c.clampFades();
                    } else ok = false;
                }
            } else ok = false;
            if (ok) ++done;
            else {
                ++failed;
                reasons.push_back(original.dump().substr(0, 90));
            }
        }
    r.changed = done > 0;
    r.note = answer.value("say", std::string());
    if (done || failed) {
        if (!r.note.empty()) r.note += "\n";
        r.note += std::to_string(done) + (done == 1 ? " edit applied" : " edits applied");
        if (failed) r.note += ", " + std::to_string(failed) + " skipped";
        r.note += ".";
        for (size_t i = 0; i < reasons.size() && i < 3; ++i) r.note += std::string(1, '\n') + "  skipped: " + reasons[i];
    }
    if (outer.is_object() && outer.contains("modelUsage") && outer["modelUsage"].is_object() && !outer["modelUsage"].empty())
        r.note += std::string(1, '\n') + "(" + outer["modelUsage"].begin().key() + ")";
    if (r.note.empty()) r.note = "Claude made no edits.";
    return r;
}

}  // namespace editroom
