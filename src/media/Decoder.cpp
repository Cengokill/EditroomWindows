#include "media/Decoder.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <d3d11.h>

#include <algorithm>
#include <cmath>

namespace editroom {
namespace {

SourceColorKind colorFrom(AVCodecParameters* par) {
    switch (par->color_trc) {
    case AVCOL_TRC_ARIB_STD_B67: return SourceColorKind::hlg;
    case AVCOL_TRC_SMPTE2084: return SourceColorKind::pq;
    default: return SourceColorKind::standard;
    }
}

}  // namespace

bool pathAllowed(const std::string& path) {
    if (path.rfind("\\\\.\\", 0) == 0) return false;
    if (path.find("..") != std::string::npos) {
        // Allow ".." only when it does not appear as a path segment after normalization is skipped.
        // Reject explicit parent segments.
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            if (path[i] == '.' && path[i + 1] == '.' && (i == 0 || path[i - 1] == '\\' || path[i - 1] == '/') &&
                (i + 2 == path.size() || path[i + 2] == '\\' || path[i + 2] == '/'))
                return false;
        }
    }
    return !path.empty();
}

namespace {
// Reads the stream summary from an already opened and probed format context.
ProbeInfo probeContext(AVFormatContext* fmt) {
    ProbeInfo info;
    info.duration = fmt->duration > 0 ? fmt->duration / (double)AV_TIME_BASE : 0;
    for (unsigned i = 0; i < fmt->nb_streams; ++i) {
        auto* par = fmt->streams[i]->codecpar;
        if (par->codec_type == AVMEDIA_TYPE_VIDEO && !info.hasVideo) {
            info.hasVideo = true;
            info.width = par->width;
            info.height = par->height;
            AVRational rate = fmt->streams[i]->avg_frame_rate;
            info.fps = rate.num && rate.den ? av_q2d(rate) : 0;
            info.color = colorFrom(par);
            if (auto* c = avcodec_find_decoder(par->codec_id)) info.codec = c->name;
        } else if (par->codec_type == AVMEDIA_TYPE_AUDIO && !info.hasAudio) {
            info.hasAudio = true;
            info.audioRate = par->sample_rate;
        }
    }
    if (info.duration <= 0 && info.hasVideo) info.duration = 1.0 / std::max(1.0, info.fps);
    return info;
}
}  // namespace

std::optional<ProbeInfo> probeMedia(const std::string& path, std::string* error) {
    if (!pathAllowed(path)) {
        if (error) *error = "path rejected";
        return std::nullopt;
    }
    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, path.c_str(), nullptr, nullptr) < 0) {
        if (error) *error = "could not open media";
        return std::nullopt;
    }
    if (avformat_find_stream_info(fmt, nullptr) < 0) {
        avformat_close_input(&fmt);
        if (error) *error = "could not read media";
        return std::nullopt;
    }
    ProbeInfo info = probeContext(fmt);
    avformat_close_input(&fmt);
    return info;
}

struct Decoder::Impl {
    AVFormatContext* fmt = nullptr;
    AVCodecContext* video = nullptr;
    AVCodecContext* audio = nullptr;
    SwsContext* sws = nullptr;
    int videoIndex = -1, audioIndex = -1;
    AVFrame* frame = nullptr;
    AVPacket* packet = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11Texture2D* uploaded = nullptr;
    bool hardware = false, lastKeyOnly = false;
    double lastPts = -1, cachePts = -1;
    int cacheWidth = 0;
    Frame cache;
    ~Impl() {
        if (uploaded) uploaded->Release();
        sws_freeContext(sws);
        avcodec_free_context(&video);
        avcodec_free_context(&audio);
        avformat_close_input(&fmt);
        av_frame_free(&frame);
        av_packet_free(&packet);
    }
};

Decoder::Decoder() : impl_(new Impl) {}
Decoder::~Decoder() { delete impl_; }

bool Decoder::usesHardware() const { return impl_ && impl_->hardware; }

void Decoder::close() {
    delete impl_;
    impl_ = new Impl;
    info_ = {};
}

bool Decoder::open(const std::string& path, ID3D11Device* device, bool allowHardware, std::string* error) {
    close();
    if (!pathAllowed(path)) {
        if (error) *error = "path rejected";
        return false;
    }
    if (avformat_open_input(&impl_->fmt, path.c_str(), nullptr, nullptr) < 0 || avformat_find_stream_info(impl_->fmt, nullptr) < 0) {
        if (error) *error = "could not open media";
        close();
        return false;
    }
    impl_->device = device;
    impl_->frame = av_frame_alloc();
    impl_->packet = av_packet_alloc();
    for (unsigned i = 0; i < impl_->fmt->nb_streams; ++i) {
        auto type = impl_->fmt->streams[i]->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && impl_->videoIndex < 0) impl_->videoIndex = (int)i;
        if (type == AVMEDIA_TYPE_AUDIO && impl_->audioIndex < 0) impl_->audioIndex = (int)i;
    }
    auto openCodec = [&](int index, AVCodecContext** ctx) {
        if (index < 0) return true;
        auto* par = impl_->fmt->streams[index]->codecpar;
        const AVCodec* codec = avcodec_find_decoder(par->codec_id);
        if (!codec) return false;
        *ctx = avcodec_alloc_context3(codec);
        avcodec_parameters_to_context(*ctx, par);
        // Hardware decoding (D3D11VA) needs no D3D device from the caller: FFmpeg creates its own. Codecs or
        // profiles the GPU cannot decode silently stay on the software path.
        if (allowHardware && par->codec_type == AVMEDIA_TYPE_VIDEO && par->codec_id != AV_CODEC_ID_MJPEG && par->codec_id != AV_CODEC_ID_PNG) {
            AVBufferRef* hw = nullptr;
            if (av_hwdevice_ctx_create(&hw, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) >= 0) {
                (*ctx)->hw_device_ctx = av_buffer_ref(hw);
                av_buffer_unref(&hw);
                impl_->hardware = true;
            }
        }
        if (par->codec_type == AVMEDIA_TYPE_VIDEO && !impl_->hardware) {
            // Software H.264/HEVC decoding scales with cores: let FFmpeg pick the thread count.
            (*ctx)->thread_count = 0;
            (*ctx)->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        }
        if (avcodec_open2(*ctx, codec, nullptr) < 0) return false;
        return true;
    };
    if (!openCodec(impl_->videoIndex, &impl_->video) || !openCodec(impl_->audioIndex, &impl_->audio)) {
        if (error) *error = "could not open decoder";
        close();
        return false;
    }
    info_ = probeContext(impl_->fmt);  // no second open of the file
    return true;
}

bool Decoder::frameAt(double seconds, Frame& out, std::string* error) {
    if (!impl_->video) {
        if (error) *error = "no video";
        return false;
    }
    auto* stream = impl_->fmt->streams[impl_->videoIndex];
    double tb = av_q2d(stream->time_base);
    double offset = stream->start_time != AV_NOPTS_VALUE ? stream->start_time * tb : 0;
    double fps = info_.fps > 0 ? info_.fps : 30;
    double tol = 0.5 / fps;
    seconds = std::max(0.0, seconds);
    if (impl_->cachePts >= 0 && impl_->cacheWidth == maxWidth_ && std::abs(seconds - impl_->cachePts) <= tol) {
        out = impl_->cache;
        return true;
    }
    const bool keyOnly = keyframesOnly_;
    bool seek = keyOnly || impl_->lastKeyOnly || !(impl_->lastPts >= 0 && seconds > impl_->lastPts && seconds - impl_->lastPts < 1.5);
    impl_->lastKeyOnly = keyOnly;  // leaving keyframe mode must re-seek: the decoder skipped the reference frames
    impl_->video->skip_frame = keyOnly ? AVDISCARD_NONKEY : AVDISCARD_DEFAULT;
    if (seek) {
        av_seek_frame(impl_->fmt, impl_->videoIndex, (int64_t)((seconds + offset) / tb), AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(impl_->video);
        impl_->lastPts = -1;
    }
    auto emit = [&](AVFrame* frame, double pts) {
        AVFrame* src = frame;
        AVFrame* sw = nullptr;
        if (src->format == AV_PIX_FMT_D3D11 || src->hw_frames_ctx) {
            sw = av_frame_alloc();
            ++cpuReadbacks_;
            if (av_hwframe_transfer_data(sw, src, 0) < 0) {
                av_frame_free(&sw);
                return false;
            }
            src = sw;
        }
        int dw = src->width, dh = src->height;
        if (maxWidth_ > 0 && dw > maxWidth_) {
            dh = std::max(2, (int)std::lround(double(dh) * maxWidth_ / dw) & ~1);
            dw = maxWidth_ & ~1;
        }
        impl_->sws = sws_getCachedContext(impl_->sws, src->width, src->height, (AVPixelFormat)src->format, dw, dh, AV_PIX_FMT_RGBA,
                                          SWS_BILINEAR, nullptr, nullptr, nullptr);
        out.width = dw;
        out.height = dh;
        out.rgba.resize((size_t)dw * dh * 4);
        uint8_t* dest[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
        int stride[4] = {dw * 4, 0, 0, 0};
        sws_scale(impl_->sws, src->data, src->linesize, 0, src->height, dest, stride);
        av_frame_free(&sw);
        impl_->cache = out;
        impl_->cachePts = pts;
        impl_->cacheWidth = maxWidth_;
        return true;
    };
    AVFrame* last = av_frame_alloc();
    double lastSeen = -1;
    bool have = false, done = false, flushed = false;
    auto drain = [&]() {
        while (avcodec_receive_frame(impl_->video, impl_->frame) >= 0) {
            double pts = impl_->frame->best_effort_timestamp != AV_NOPTS_VALUE
                             ? impl_->frame->best_effort_timestamp * tb - offset
                             : (impl_->lastPts >= 0 ? impl_->lastPts + 1.0 / fps : seconds);
            impl_->lastPts = pts;
            if (keyOnly || pts + tol >= seconds) {  // keyframe mode: the first keyframe at or before the time is good enough
                done = emit(impl_->frame, pts);
                av_frame_unref(impl_->frame);
                if (done) return;
            } else {
                av_frame_unref(last);
                av_frame_ref(last, impl_->frame);
                lastSeen = pts;
                have = true;
                av_frame_unref(impl_->frame);
            }
        }
    };
    if (!seek) drain();  // frames the decoder already holds (frame threading) come first, so no packet is refused below
    while (!done) {
        int read = av_read_frame(impl_->fmt, impl_->packet);
        if (read < 0) {
            if (flushed) break;
            flushed = true;
            avcodec_send_packet(impl_->video, nullptr);
            drain();
            break;
        }
        if (impl_->packet->stream_index != impl_->videoIndex) {
            av_packet_unref(impl_->packet);
            continue;
        }
        int sent = avcodec_send_packet(impl_->video, impl_->packet);
        av_packet_unref(impl_->packet);
        if (sent < 0 && sent != AVERROR(EAGAIN)) continue;
        drain();
    }
    if (!done && have) done = emit(last, lastSeen);
    av_frame_free(&last);
    if (done) return true;
    impl_->lastPts = -1;
    if (error) *error = "no frame";
    return false;
}

bool Decoder::textureAt(double seconds, ID3D11Texture2D** texture, int* subresource, int* width, int* height, std::string* error) {
    if (!impl_->device) {
        if (error) *error = "no device";
        return false;
    }
    Frame cpu;
    if (impl_->hardware) {
        int64_t ts = (int64_t)(seconds * AV_TIME_BASE);
        av_seek_frame(impl_->fmt, -1, ts, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(impl_->video);
        while (av_read_frame(impl_->fmt, impl_->packet) >= 0) {
            if (impl_->packet->stream_index != impl_->videoIndex) {
                av_packet_unref(impl_->packet);
                continue;
            }
            avcodec_send_packet(impl_->video, impl_->packet);
            av_packet_unref(impl_->packet);
            if (avcodec_receive_frame(impl_->video, impl_->frame) < 0) continue;
            if (impl_->frame->format == AV_PIX_FMT_D3D11 && impl_->frame->data[0]) {
                *texture = reinterpret_cast<ID3D11Texture2D*>(impl_->frame->data[0]);
                *subresource = (int)reinterpret_cast<intptr_t>(impl_->frame->data[1]);
                *width = impl_->frame->width;
                *height = impl_->frame->height;
                return true;
            }
            break;
        }
    }
    if (!frameAt(seconds, cpu, error)) return false;
    if (impl_->uploaded) {
        impl_->uploaded->Release();
        impl_->uploaded = nullptr;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = cpu.width;
    desc.Height = cpu.height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = cpu.rgba.data();
    data.SysMemPitch = cpu.width * 4;
    if (FAILED(impl_->device->CreateTexture2D(&desc, &data, &impl_->uploaded))) {
        if (error) *error = "upload failed";
        return false;
    }
    *texture = impl_->uploaded;
    *subresource = 0;
    *width = cpu.width;
    *height = cpu.height;
    return true;
}

bool Decoder::readPcm(std::vector<float>& interleavedStereo, int& rate, std::string* error) {
    if (!impl_->audio) {
        if (error) *error = "no audio";
        return false;
    }
    rate = impl_->audio->sample_rate > 0 ? impl_->audio->sample_rate : 48000;
    SwrContext* swr = nullptr;
    AVChannelLayout inLayout = impl_->audio->ch_layout;
    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, 2);
    if (swr_alloc_set_opts2(&swr, &outLayout, AV_SAMPLE_FMT_FLT, rate, &inLayout, impl_->audio->sample_fmt, impl_->audio->sample_rate, 0, nullptr) < 0 ||
        swr_init(swr) < 0) {
        swr_free(&swr);
        if (error) *error = "could not convert audio";
        return false;
    }
    av_seek_frame(impl_->fmt, -1, 0, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(impl_->audio);
    interleavedStereo.clear();
    while (av_read_frame(impl_->fmt, impl_->packet) >= 0) {
        if (impl_->packet->stream_index != impl_->audioIndex) {
            av_packet_unref(impl_->packet);
            continue;
        }
        if (avcodec_send_packet(impl_->audio, impl_->packet) < 0) {
            av_packet_unref(impl_->packet);
            continue;
        }
        av_packet_unref(impl_->packet);
        while (avcodec_receive_frame(impl_->audio, impl_->frame) >= 0) {
            int outCount = (int)av_rescale_rnd(swr_get_delay(swr, rate) + impl_->frame->nb_samples, rate, impl_->audio->sample_rate, AV_ROUND_UP);
            std::vector<float> chunk((size_t)outCount * 2);
            uint8_t* outData = reinterpret_cast<uint8_t*>(chunk.data());
            int got = swr_convert(swr, &outData, outCount, (const uint8_t**)impl_->frame->extended_data, impl_->frame->nb_samples);
            if (got > 0) interleavedStereo.insert(interleavedStereo.end(), chunk.begin(), chunk.begin() + got * 2);
        }
    }
    swr_free(&swr);
    av_channel_layout_uninit(&outLayout);
    return !interleavedStereo.empty();
}

}  // namespace editroom
