#include "media/Decoder.h"
#include "media/Encoder.h"
#include "play/Playback.h"
#include "present/GpuCompositor.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {

int g_failed = 0;
void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL %d %s\n", line, expr);
        ++g_failed;
    }
}
#define CHECK(c) check((c), #c, __LINE__)

std::filesystem::path tempDir() {
    auto dir = std::filesystem::temp_directory_path() / "editroom-tests";
    std::filesystem::create_directories(dir);
    return dir;
}

void testDecode(const std::string& filter) {
    if (!filter.empty() && filter.find("decode") == std::string::npos && filter.find("export") == std::string::npos) return;
    auto dir = tempDir();
    editroom::Frame red;
    red.width = 64;
    red.height = 48;
    red.rgba.assign(64 * 48 * 4, 255);
    for (int i = 0; i < 64 * 48; ++i) {
        red.rgba[i * 4] = 255;
        red.rgba[i * 4 + 1] = 0;
        red.rgba[i * 4 + 2] = 0;
    }
    editroom::EncodeRequest request;
    request.width = 64;
    request.height = 48;
    request.fpsNum = 25;
    request.fpsDen = 1;
    request.videoBitrate = 500000;
    auto mp4 = (dir / "solid.mp4").string();
    std::string error;
    CHECK(editroom::encodeMp4(mp4, request, {red, red}, &error));
    if (!error.empty()) std::fprintf(stderr, "encode %s\n", error.c_str());
    editroom::Decoder decoder;
    editroom::Frame back;
    CHECK(decoder.open(mp4, nullptr, false, &error));
    CHECK(decoder.frameAt(0, back, &error));
    if (back.width > 0) {
        auto* px = back.pixel(back.width / 2, back.height / 2);
        CHECK(px[0] > 247 && px[1] < 8 && px[2] < 8);
    }
    std::vector<float> sine(4800 * 2);
    for (int i = 0; i < 4800; ++i) sine[i * 2] = sine[i * 2 + 1] = 0.2f * std::sin(2 * 3.14159265358979323846 * 440 * i / 48000);
    auto wav = (dir / "tone.wav").string();
    CHECK(editroom::encodeWav(wav, sine.data(), 4800, 48000, &error));
    editroom::Decoder audio;
    std::vector<float> pcm;
    int rate = 0;
    CHECK(audio.open(wav, nullptr, false, &error));
    CHECK(audio.readPcm(pcm, rate, &error));
    CHECK(!pcm.empty());
}

void testPlay(const std::string& filter) {
    if (!filter.empty() && filter.find("play") == std::string::npos && filter.find("grade_gpu") == std::string::npos) return;
    editroom::Project project;
    editroom::Clip clip;
    clip.trackID = project.videoTracks[0].id;
    clip.kind = editroom::ClipKind::video;
    clip.start = 0;
    clip.duration = 4;
    clip.speed = 1;
    project.clips = {clip};
    editroom::Playback playback;
    playback.setProject(&project);
    playback.seek(0);
    playback.play();
    playback.advance(1);
    CHECK(std::abs(playback.time() - 1) < 1e-6);
    CHECK(std::abs(clip.sourceTime(playback.time()) - 1) < 1e-6);
    editroom::GpuCompositor gpu;
    std::string error;
    if (!gpu.init(nullptr, 32, 32, &error)) {
        std::puts("skip gpu");
        return;
    }
    editroom::Frame frame;
    frame.width = 8;
    frame.height = 8;
    frame.rgba.assign(8 * 8 * 4, 255);
    CHECK(gpu.uploadAndDraw(frame, 1));
    CHECK(gpu.cpuReadbacks() == 0);
}

}  // namespace

int main(int argc, char** argv) {
    std::string filter = argc > 1 ? argv[1] : "";
    try {
        testDecode(filter);
        testPlay(filter);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "EX %s\n", ex.what());
        return 1;
    }
    if (g_failed) return 1;
    std::puts("ok");
    return 0;
}
