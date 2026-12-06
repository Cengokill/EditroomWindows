#include "analysis/Analysis.h"
#include "audio/AudioMath.h"
#include "core/Captions.h"
#include "core/ColorMath.h"
#include "core/History.h"
#include "magic/LocalMagic.h"
#include "persist/RoomDocument.h"
#include "render/CpuCompositor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>

namespace {

int g_failed = 0;

void check(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL %s:%d %s\n", file, line, expr);
        ++g_failed;
    }
}

#define CHECK(c) check((c), #c, __FILE__, __LINE__)

bool run(const std::string& name, const std::string& filter) { return filter.empty() || name.find(filter) != std::string::npos; }

void testRoom(const std::string& filter) {
    if (!run("room", filter) && !run("defaults", filter)) return;
    if (run("room_defaults", filter) || filter.empty()) {
        auto doc = editroom::readRoom(R"({"version":1,"project":{}})");
        CHECK(doc.version == 1);
        CHECK(doc.project.width == 1920);
        CHECK(doc.project.videoTracks.size() == 2);
        CHECK(doc.project.hdr == std::nullopt);
        bool threw = false;
        try { editroom::readRoom(R"({"project":{}})"); } catch (...) { threw = true; }
        CHECK(threw);
        threw = false;
        try { editroom::readRoom(R"({"version":1,"project":[]})"); } catch (...) { threw = true; }
        CHECK(threw);
    }
    if (run("room_roundtrip", filter) || filter.empty()) {
        editroom::SavedDocument doc;
        editroom::Clip clip;
        clip.trackID = doc.project.videoTracks[0].id;
        clip.kind = editroom::ClipKind::solid;
        clip.start = 0;
        clip.duration = 2;
        clip.color = {1, 0, 0, 1};
        editroom::ColorGrade grade;
        grade.look = "Faded";
        grade.exposure = 0.25;
        clip.grade = grade;
        editroom::ClipTransform tf;
        tf.scale = 1.5;
        tf.x = 0.1;
        tf.rotation = -90;
        tf.zoom = editroom::ZoomMove{1.5, 2.0};
        clip.transform = tf;
        doc.project.clips.push_back(clip);
        doc.project.hdr = false;
        auto again = editroom::readRoom(editroom::writeRoom(doc));
        CHECK(again.project.clips.size() == 1);
        CHECK(again.project.clips[0].grade->look == "Faded");
        CHECK(again.project.clips[0].grade->exposure == 0.25);
        CHECK(again.project.clips[0].transform.has_value() && *again.project.clips[0].transform == tf);
        {
            // A file with absurd values (hand-edited) is brought back inside the inspector's ranges.
            auto wild = doc;
            wild.project.clips[0].transform->scale = 1e9;
            wild.project.clips[0].transform->x = -1e9;
            wild.project.clips[0].transform->rotation = 1000;
            auto clamped = editroom::readRoom(editroom::writeRoom(wild)).project.clips[0].transform;
            CHECK(clamped.has_value() && clamped->scale == editroom::ClipTransform::scaleMax && clamped->x == -10 && clamped->rotation == 360);
        }
        CHECK(again.project.hdr == false);
        CHECK(again.project.videoTracks[0].id == doc.project.videoTracks[0].id);
    }
}

void testEdits(const std::string& filter) {
    if (filter.find("edit") == std::string::npos && !filter.empty()) return;
    editroom::Project p;
    editroom::Clip a;
    a.trackID = p.videoTracks[0].id;
    a.kind = editroom::ClipKind::video;
    a.start = 0;
    a.duration = 4;
    a.speed = 1;
    editroom::Clip b = a;
    b.id = editroom::Uuid::create();
    b.start = 2;
    b.duration = 2;
    p.clips = {a, b};
    p.resolveOverlaps({b.id});
    CHECK(p.clips.size() >= 1);
    bool covered = false;
    for (auto& c : p.clips)
        if (c.id == a.id) covered = c.end() <= 2 + 1e-4;
    CHECK(covered);
    editroom::History history(p);
    auto before = history.current();
    history.mutate([](editroom::Project& project) { project.split({project.clips[0].id}, 1.0); });
    CHECK(history.undo());
    CHECK(history.current().clips.size() == before.clips.size());
    editroom::Project linked;
    editroom::Uuid link = editroom::Uuid::create();
    editroom::Clip v;
    v.trackID = linked.videoTracks[0].id;
    v.kind = editroom::ClipKind::video;
    v.start = 0;
    v.duration = 4;
    v.linkID = link;
    editroom::Clip au;
    au.trackID = linked.audioTracks[0].id;
    au.kind = editroom::ClipKind::audio;
    au.start = 0;
    au.duration = 4;
    au.linkID = link;
    linked.clips = {v, au};
    linked.moveClip(v.id, 1.5, std::nullopt);
    CHECK(std::abs(linked.clips[0].start - 1.5) < 1e-6);
    CHECK(std::abs(linked.clips[1].start - 1.5) < 1e-6);
    linked.videoTracks[0].locked = true;
    double start = linked.clips[0].start;
    linked.moveClip(v.id, 3, std::nullopt);
    CHECK(linked.clips[0].start == start);
}

void testMath(const std::string& filter) {
    if (!filter.empty() && filter.find("grade") == std::string::npos && filter.find("speed") == std::string::npos &&
        filter.find("lut") == std::string::npos && filter.find("fade") == std::string::npos)
        return;
    CHECK(std::abs(editroom::fadeApply(editroom::FadeCurve::linear, 0)) < 1e-12);
    CHECK(std::abs(editroom::fadeApply(editroom::FadeCurve::smooth, 1) - 1) < 1e-12);
    editroom::SpeedRamp ramp;
    ramp.inFrom = 0;
    ramp.inTo = 0;
    ramp.outFrom = 10;
    ramp.outTo = 10;
    ramp.startSpeed = 2;
    ramp.endSpeed = 2;
    CHECK(std::abs(ramp.source(0, 1, 2) - 2) < 1e-3);
    auto lut = editroom::CubeLut::parse("LUT_3D_SIZE 2\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n0 0 1\n1 0 1\n0 1 1\n1 1 1\n");
    CHECK(lut.has_value());
    auto id = lut->sample({0.5, 0.5, 0.5});
    CHECK(std::abs(id.r - 0.5) < 1e-6 && std::abs(id.g - 0.5) < 1e-6 && std::abs(id.b - 0.5) < 1e-6);
    CHECK(!editroom::CubeLut::parse("LUT_3D_SIZE 2\n0 0 0\n"));
    editroom::ColorGrade neutral;
    CHECK(!editroom::GradeBaker::cube(&neutral, nullptr));
    editroom::ColorGrade mono;
    mono.look = "Mono";
    auto cube = editroom::GradeBaker::cube(&mono, nullptr);
    CHECK(cube.has_value());
    editroom::Rgb red{1, 0, 0};
    auto looked = editroom::BuiltInLook::named("Mono")->apply(red);
    CHECK(std::abs(looked.r - looked.g) < 1e-6 && std::abs(looked.g - looked.b) < 1e-6);
    editroom::AudioCrossfade cross;
    cross.fadeIn = editroom::AudioCrossfade::Fade{0, 1, true};
    CHECK(std::abs(cross.gain(0.5) - std::sin(3.14159265358979323846 / 4)) < 1e-6);
}

void testCompose(const std::string& filter) {
    if (!filter.empty() && filter.find("compose") == std::string::npos) return;
    editroom::CpuCompositor compositor;
    editroom::Project solid;
    editroom::Clip clip;
    clip.trackID = solid.videoTracks[0].id;
    clip.kind = editroom::ClipKind::solid;
    clip.start = 0;
    clip.duration = 1;
    clip.color = {1, 0, 0, 1};
    solid.clips = {clip};
    auto frame = compositor.render(solid, 0.2, 320, 180, [](const editroom::MediaAsset&, double) { return editroom::Frame{}; });
    auto* px = frame.pixel(160, 90);
    CHECK(px[0] > 250 && px[1] < 5 && px[2] < 5);
    editroom::Project stack;
    editroom::Clip low = clip;
    low.color = {0, 0, 1, 1};
    editroom::Clip high = clip;
    high.id = editroom::Uuid::create();
    high.trackID = stack.videoTracks[1].id;
    high.color = {0, 1, 0, 1};
    stack.clips = {low, high};
    auto stacked = compositor.render(stack, 0.2, 32, 18, [](const editroom::MediaAsset&, double) { return editroom::Frame{}; });
    auto* g = stacked.pixel(16, 9);
    CHECK(g[1] > 250 && g[0] < 5);
    editroom::Frame src;
    src.width = 100;
    src.height = 100;
    src.rgba.assign(100 * 100 * 4, 255);
    for (int i = 0; i < 100 * 100; ++i) {
        src.rgba[i * 4] = 255;
        src.rgba[i * 4 + 1] = 255;
        src.rgba[i * 4 + 2] = 0;
    }
    // Rotation: a full-frame red solid turned 90 degrees becomes a centred portrait band.
    {
        editroom::Project turned;
        editroom::Clip red = clip;
        red.trackID = turned.videoTracks[0].id;
        editroom::ClipTransform tf;
        tf.rotation = 90;
        red.transform = tf;
        turned.clips = {red};
        auto none = [](const editroom::MediaAsset&, double) { return editroom::Frame{}; };
        auto r = compositor.render(turned, 0.2, 160, 90, none);
        CHECK(r.pixel(80, 45)[0] > 250);   // centre stays covered
        CHECK(r.pixel(80, 5)[0] > 250);    // inside the band, near the top
        CHECK(r.pixel(10, 45)[0] == 0);    // left of the band: nothing
        turned.clips[0].transform->rotation = 0;
        auto straight = compositor.render(turned, 0.2, 160, 90, none);
        CHECK(straight.pixel(10, 45)[0] > 250);
    }
    // Direction: a red block left of the centre of a blue picture. Clockwise turns carry it up, anticlockwise down.
    {
        editroom::Project p;
        editroom::MediaAsset asset;
        asset.kind = editroom::MediaKind::video;
        asset.duration = 1;
        asset.width = 160;
        asset.height = 90;
        p.assets = {asset};
        editroom::Clip video;
        video.kind = editroom::ClipKind::video;
        video.trackID = p.videoTracks[0].id;
        video.assetID = asset.id;
        video.start = 0;
        video.duration = 1;
        p.clips = {video};
        editroom::Frame picture;
        picture.width = 160;
        picture.height = 90;
        picture.rgba.assign(160 * 90 * 4, 255);
        for (int y = 0; y < 90; ++y)
            for (int x = 0; x < 160; ++x) {
                uint8_t* px = picture.pixel(x, y);
                bool block = x >= 40 && x < 60 && y >= 35 && y < 55;
                px[0] = block ? 255 : 0;
                px[1] = 0;
                px[2] = block ? 0 : 255;
            }
        auto lookup = [&](const editroom::MediaAsset&, double) { return picture; };
        auto redAt = [&](double degrees, int x, int y) {
            editroom::ClipTransform tf;
            tf.rotation = degrees;
            p.clips[0].transform = tf;
            auto f = compositor.render(p, 0.2, 160, 90, lookup);
            return f.pixel(x, y)[0] > 200 && f.pixel(x, y)[2] < 60;
        };
        CHECK(redAt(0, 50, 45));
        CHECK(redAt(90, 80, 15));
        CHECK(!redAt(90, 80, 75));
        CHECK(redAt(-90, 80, 75));
        CHECK(!redAt(-90, 80, 15));
        CHECK(redAt(45, 59, 24));  // not a quarter turn: exercises the bilinear sampling
    }
    auto fitted = editroom::fitContain(src, 200, 100, 0, 0, 0);
    CHECK(fitted.pixel(0, 50)[0] == 0);
    CHECK(fitted.pixel(100, 50)[0] == 255);
}

void testAudio(const std::string& filter) {
    if (!filter.empty() && filter.find("loud") == std::string::npos && filter.find("wave") == std::string::npos && filter.find("duck") == std::string::npos &&
        filter.find("peak") == std::string::npos)
        return;
    const int rate = 48000, frames = rate * 2;
    std::vector<float> sine(frames * 2);
    double amp = std::pow(10, -20.0 / 20);
    for (int i = 0; i < frames; ++i) {
        float s = (float)(amp * std::sin(2 * 3.14159265358979323846 * 1000 * i / rate));
        sine[i * 2] = sine[i * 2 + 1] = s;
    }
    auto loud = editroom::measureLoudness(sine.data(), frames);
    CHECK(loud.has_value());
    if (loud) {
        std::fprintf(stderr, "lufs %.3f peak %.3f tp %.3f\n", loud->lufs, loud->peakDb, loud->truePeakDb);
        CHECK(std::abs(loud->lufs - (-20.0)) < 0.3);
    }
    std::vector<float> click(rate);
    for (int i = 0; i < rate; i += rate / 4) click[i] = 1;
    auto wf = editroom::waveformFromPcm(sine.data(), frames, rate);
    CHECK(!wf.peaks.empty());
    CHECK(wf.peaks[0] > 0.05f);
    std::vector<float> inter(32, 0);
    inter[0] = 2;
    inter[1] = -2;
    editroom::PeakLimiter limiter(-1.5);
    limiter.process(inter.data(), 16);
    CHECK(std::abs(inter[0]) <= std::pow(10, -1.5 / 20) + 1e-3);
}

void testMagic(const std::string& filter) {
    if (!filter.empty() && filter.find("local") == std::string::npos && filter.find("caption") == std::string::npos && filter.find("tempo") == std::string::npos)
        return;
    editroom::Project p;
    editroom::Clip video;
    video.trackID = p.videoTracks[0].id;
    video.kind = editroom::ClipKind::video;
    video.start = 0;
    video.duration = 8;
    p.clips = {video};
    auto added = editroom::applyLocalMagic(p, "add a title saying \"Summer\"", 0);
    CHECK(added.changed);
    CHECK(std::any_of(p.clips.begin(), p.clips.end(), [](const editroom::Clip& c) { return c.kind == editroom::ClipKind::text && c.text.string == "Summer"; }));
    auto before = p;
    auto noop = editroom::applyLocalMagic(p, "please invent a spaceship", 0);
    CHECK(!noop.changed);
    CHECK(p.clips.size() == before.clips.size());
    std::vector<editroom::TranscriptWord> words{{0, 0.4, "one"}, {0.4, 0.8, "two"}, {0.8, 1.2, "three"}, {2.0, 2.4, "next"}};
    auto blocks = editroom::layoutCaptions(words);
    CHECK(blocks.size() >= 2);
    const int rate = 22050, seconds = 8;
    std::vector<float> clicks(rate * seconds);
    for (int i = 0; i < seconds * 2; ++i) clicks[i * rate / 2] = 1;
    auto music = editroom::detectTempo(clicks.data(), (int)clicks.size(), rate);
    CHECK(music.has_value());
    if (music) CHECK(std::abs(music->bpm - 120) <= 2.5);
}

}  // namespace

int main(int argc, char** argv) {
    std::string filter = argc > 1 ? argv[1] : "";
    try {
        testRoom(filter);
        testEdits(filter);
        testMath(filter);
        testCompose(filter);
        testAudio(filter);
        testMagic(filter);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "EX %s\n", ex.what());
        return 1;
    }
    if (g_failed) {
        std::fprintf(stderr, "%d checks failed\n", g_failed);
        return 1;
    }
    std::puts("ok");
    return 0;
}
