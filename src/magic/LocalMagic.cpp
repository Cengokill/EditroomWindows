#include "magic/LocalMagic.h"

#include <algorithm>
#include <cctype>

namespace editroom {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::optional<std::string> quoted(const std::string& request) {
    auto a = request.find('"');
    if (a == std::string::npos) return std::nullopt;
    auto b = request.find('"', a + 1);
    if (b == std::string::npos || b == a + 1) return std::nullopt;
    return request.substr(a + 1, b - a - 1);
}

}  // namespace

const char* localBrainUnavailable() {
    return "Free-form descriptions are not available on Windows. Recognized local commands still run on this machine.";
}

MagicResult applyLocalMagic(Project& project, const std::string& request, double playhead) {
    MagicResult result;
    auto t = lower(request);
    bool refuses = t.find("no title") != std::string::npos || t.find("without a title") != std::string::npos;
    bool asksTitle = !refuses && (t.find("title") != std::string::npos || t.find("add text") != std::string::npos);
    bool hasPicture = std::any_of(project.clips.begin(), project.clips.end(), [](const Clip& c) {
        return c.kind == ClipKind::video || c.kind == ClipKind::image;
    });
    if (asksTitle && hasPicture) {
        double first = 1e300, last = 0;
        for (auto& c : project.clips)
            if (c.kind == ClipKind::video || c.kind == ClipKind::image) {
                first = std::min(first, c.start);
                last = std::max(last, c.end());
            }
        double length = std::min(3.0, std::max(1.0, (last - first) * 0.25));
        double start = first;
        if (t.find("at the end") != std::string::npos || t.find("end card") != std::string::npos) start = std::max(first, last - length);
        else if (t.find("playhead") != std::string::npos) start = clampd(playhead, first, std::max(first, last - length));
        Uuid track = project.videoTracks.size() > 1 ? project.videoTracks[1].id : project.addTrack(TrackKind::video);
        Clip clip;
        clip.trackID = track;
        clip.kind = ClipKind::text;
        clip.start = project.snapFrame(start);
        clip.duration = project.snapFrame(length);
        clip.text.string = quoted(request).value_or("Title");
        clip.text.size = 130;
        clip.fadeIn = 0.4;
        clip.fadeOut = 0.5;
        project.placeClip(clip);
        result.changed = true;
        result.note = "Added a title.";
        return result;
    }
    if (t.find("black and white") != std::string::npos || t.find("mono") != std::string::npos) {
        for (auto& c : project.clips)
            if (c.kind == ClipKind::video || c.kind == ClipKind::image) {
                if (!c.grade) c.grade = ColorGrade{};
                c.grade->look = "Mono";
                result.changed = true;
            }
        if (result.changed) result.note = "Applied Mono.";
        return result;
    }
    result.note = localBrainUnavailable();
    return result;
}

}  // namespace editroom
