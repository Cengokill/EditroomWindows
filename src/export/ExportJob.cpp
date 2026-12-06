#include "export/ExportJob.h"

#include "media/Encoder.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace editroom {
namespace {

std::string xmlEscape(const std::string& in) {
    std::string out;
    for (char c : in) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}

std::string fileUri(const std::string& path) {
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    std::string out = "file:///";
    for (unsigned char c : p) {
        if (std::isalnum(c) || c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
        else {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

void rate(double fps, int& num, int& den) {
    num = (int)std::lround(fps);
    den = 1;
    if (std::abs(fps - 23.976) < 0.01) { num = 24000; den = 1001; }
    else if (std::abs(fps - 29.97) < 0.01) { num = 30000; den = 1001; }
    else if (std::abs(fps - 59.94) < 0.01) { num = 60000; den = 1001; }
    else if (std::abs(fps - 119.88) < 0.02) { num = 120000; den = 1001; }
}

Frame cropCenter(const Frame& src, int w, int h) {
    Frame out;
    out.width = w;
    out.height = h;
    out.rgba.assign((size_t)w * h * 4, 0);
    int ox = (src.width - w) / 2, oy = (src.height - h) / 2;
    for (int y = 0; y < h; ++y) {
        int sy = y + oy;
        if (sy < 0 || sy >= src.height) continue;
        for (int x = 0; x < w; ++x) {
            int sx = x + ox;
            if (sx < 0 || sx >= src.width) continue;
            std::copy_n(src.pixel(sx, sy), 4, out.pixel(x, y));
        }
    }
    return out;
}

}  // namespace

int ExportSettings::videoBitrate(int width, int height, double fps) const {
    double bpp = quality == Quality::high ? 0.2 : 0.085;
    if (codec == Codec::hevc) bpp *= 0.62;
    return (int)(double(width * height) * std::min(fps, 60.0) * bpp);
}

void ExportSettings::renderSize(const Project& project, int& width, int& height) const {
    auto even = [](double v) { return std::max(2, (int)std::lround(v / 2.0) * 2); };
    double tall = 0;
    if (shape == Shape::vertical) tall = 16.0 / 9.0;
    else if (shape == Shape::square) tall = 1;
    else if (shape == Shape::portrait) tall = 5.0 / 4.0;
    if (tall > 0) {
        double shortSide = this->height ? *this->height : std::min(project.width, project.height);
        width = even(shortSide);
        height = even(shortSide * tall);
        return;
    }
    int h = this->height.value_or(project.height);
    width = even(h * double(project.width) / std::max(1, project.height));
    height = even(h);
}

bool exportSequence(const Project& project, const ExportSettings& settings, const std::string& path, const FrameLookup& frames, std::string* error) {
    if (project.duration() <= 0) {
        if (error) *error = "Nothing to export";
        return false;
    }
    Project cut = project;
    if (settings.rangeOnly && project.inPoint && project.outPoint && *project.outPoint > *project.inPoint)
        cut = project.croppedTo(*project.inPoint, *project.outPoint);
    double total = cut.duration();

    // Audio mix, shared by WAV and MP4.
    std::vector<float> audio;
    if (settings.includeAudio && settings.pcm) {
        auto share = [&](double a, double b) {
            return [&settings, a, b](double p) { return settings.progress ? settings.progress(a + (b - a) * p) : true; };
        };
        bool video = settings.format == ExportSettings::Format::mp4;
        audio = mixdown(cut, settings.pcm, 0, total, share(0, video ? 0.1 : 0.9));
        if (audio.empty() && total > 0) {
            if (error) *error = "cancelled";
            return false;
        }
        int n = (int)(audio.size() / 2);
        if (settings.loudness && n >= 48000) {
            if (auto measured = measureLoudness(audio.data(), n)) {
                float gain = (float)dbToLinear(*settings.loudness - measured->lufs);
                for (float& s : audio) s *= gain;
            }
        }
        {
            PeakLimiter limiter(-1.0);
            std::vector<float> limited = audio;
            limiter.process(limited.data(), n);
            auto tail = limiter.flush();
            limited.insert(limited.end(), tail.begin(), tail.end());
            int lat = limiter.latency();
            audio.assign(limited.begin() + (size_t)lat * 2, limited.begin() + (size_t)(lat + n) * 2);
        }
    }

    if (settings.format == ExportSettings::Format::wav) {
        if (audio.empty()) {
            if (error) *error = "There is no audio to export";
            return false;
        }
        return encodeWav(path, audio.data(), (int)(audio.size() / 2), 48000, error);
    }

    int w = 0, h = 0;
    settings.renderSize(cut, w, h);
    // Reframing: render the sequence at its own aspect, then crop the centre.
    int canvasW = w, canvasH = h;
    double outAspect = double(w) / h, seqAspect = cut.aspect();
    bool crop = settings.shape != ExportSettings::Shape::original;
    if (crop) {
        if (outAspect < seqAspect) {
            canvasH = h;
            canvasW = std::max(w, (int)std::lround(h * seqAspect / 2.0) * 2);
        } else {
            canvasW = w;
            canvasH = std::max(h, (int)std::lround(w / seqAspect / 2.0) * 2);
        }
    }
    int fpsNum, fpsDen;
    rate(cut.fps, fpsNum, fpsDen);
    int framesN = std::max(1, (int)std::lround(total * fpsNum / (double)fpsDen));
    CpuCompositor compositor;
    compositor.textRenderer = settings.textRenderer;
    EncodeRequest request;
    request.width = w;
    request.height = h;
    request.fpsNum = fpsNum;
    request.fpsDen = fpsDen;
    request.hevc = settings.codec == ExportSettings::Codec::hevc || cut.isHDR();
    request.videoBitrate = settings.videoBitrate(w, h, cut.fps);
    request.audio = std::move(audio);
    EncodeStream stream;
    stream.frameCount = framesN;
    stream.frame = [&](int i, Frame& out) {
        Frame picture = compositor.render(cut, i * (double)fpsDen / fpsNum, canvasW, canvasH, frames);
        out = crop ? cropCenter(picture, w, h) : std::move(picture);
        // The compositor leaves empty areas transparent; the encoder wants opaque black.
        for (size_t k = 3; k < out.rgba.size(); k += 4) out.rgba[k] = 255;
        return true;
    };
    stream.progress = [&](double p) { return settings.progress ? settings.progress(0.1 + 0.9 * p) : true; };
    bool ok = encodeMp4Stream(path, request, stream, error);
    if (!ok) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    return ok;
}

std::string exportFcpxml(const Project& project, const std::string& title) {
    int num, den;
    rate(project.fps, num, den);
    auto tc = [&](double t) {
        long long frames = std::llround(std::max(0.0, t) * num / (double)den);
        return std::to_string(frames * den) + "/" + std::to_string(num) + "s";
    };
    double total = project.duration();
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE fcpxml>\n<fcpxml version=\"1.10\">\n<resources>\n";
    xml << "<format id=\"r1\" name=\"FFVideoFormat" << project.height << "p\" frameDuration=\"" << den << "/" << num << "s\" width=\"" << project.width
        << "\" height=\"" << project.height << "\"/>\n";
    int index = 2;
    std::vector<std::pair<Uuid, std::string>> refs;
    for (auto& asset : project.assets) {
        bool used = std::any_of(project.clips.begin(), project.clips.end(), [&](const Clip& c) { return c.assetID == asset.id; });
        if (!used) continue;
        std::string ref = "r" + std::to_string(index++);
        refs.push_back({asset.id, ref});
        xml << "<asset id=\"" << ref << "\" name=\"" << xmlEscape(asset.name) << "\" start=\"0s\" duration=\"" << tc(std::max(asset.duration, 1.0 / project.fps))
            << "\" hasVideo=\"" << (asset.kind != MediaKind::audio ? 1 : 0) << "\" hasAudio=\"" << (asset.hasAudio || asset.kind == MediaKind::audio ? 1 : 0)
            << "\" format=\"r1\"><media-rep kind=\"original-media\" src=\"" << xmlEscape(fileUri(asset.path)) << "\"/></asset>\n";
    }
    xml << "</resources>\n<library><event name=\"Editroom\"><project name=\"" << xmlEscape(title) << "\">\n";
    xml << "<sequence format=\"r1\" duration=\"" << tc(total) << "\" tcStart=\"0s\" tcFormat=\"NDF\">\n<spine>\n";
    xml << "<gap name=\"Gap\" offset=\"0s\" start=\"0s\" duration=\"" << tc(total) << "\">\n";
    for (auto& clip : project.clips) {
        if (!clip.assetID) continue;
        auto it = std::find_if(refs.begin(), refs.end(), [&](auto& p) { return p.first == *clip.assetID; });
        if (it == refs.end()) continue;
        const MediaAsset* asset = project.asset(clip.assetID);
        int lane = 1;
        if (clip.kind == ClipKind::audio) {
            for (int i = 0; i < (int)project.audioTracks.size(); ++i)
                if (project.audioTracks[i].id == clip.trackID) lane = -(i + 1);
        } else {
            for (int i = 0; i < (int)project.videoTracks.size(); ++i)
                if (project.videoTracks[i].id == clip.trackID) lane = i + 1;
        }
        xml << "<asset-clip ref=\"" << it->second << "\" lane=\"" << lane << "\" name=\"" << xmlEscape(asset ? asset->name : "Clip") << "\" offset=\""
            << tc(clip.start) << "\" start=\"" << tc(clip.sourceStart) << "\" duration=\"" << tc(clip.duration) << "\"";
        if (clip.kind == ClipKind::audio) xml << " audioRole=\"dialogue\"";
        xml << "/>\n";
    }
    xml << "</gap>\n</spine></sequence></project></event></library></fcpxml>\n";
    return xml.str();
}

}  // namespace editroom
