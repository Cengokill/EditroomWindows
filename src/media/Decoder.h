#pragma once

#include "core/ColorMath.h"

#include <string>

struct ID3D11Device;
struct ID3D11Texture2D;

namespace editroom {

struct ProbeInfo {
    int width = 0, height = 0;
    double fps = 0, duration = 0, audioRate = 0;
    bool hasVideo = false, hasAudio = false;
    SourceColorKind color = SourceColorKind::standard;
    std::string codec;
};

std::optional<ProbeInfo> probeMedia(const std::string& path, std::string* error = nullptr);
bool pathAllowed(const std::string& path);

class Decoder {
public:
    Decoder();
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;
    bool open(const std::string& path, ID3D11Device* device, bool allowHardware, std::string* error = nullptr);
    void close();
    bool frameAt(double seconds, Frame& out, std::string* error = nullptr);
    bool textureAt(double seconds, ID3D11Texture2D** texture, int* subresource, int* width, int* height, std::string* error = nullptr);
    bool readPcm(std::vector<float>& interleavedStereo, int& rate, std::string* error = nullptr);
    void setMaxWidth(int width) { maxWidth_ = width; }
    // Thumbnails: seek to the nearest keyframe and decode only it (a few ms instead of a whole GOP).
    void setKeyframesOnly(bool on) { keyframesOnly_ = on; }
    int cpuReadbacks() const { return cpuReadbacks_; }
    bool usesHardware() const;  // true when a D3D11VA device was attached to the video decoder
    const ProbeInfo& info() const { return info_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    ProbeInfo info_;
    int cpuReadbacks_ = 0;
    int maxWidth_ = 0;
    bool keyframesOnly_ = false;
};

}  // namespace editroom
