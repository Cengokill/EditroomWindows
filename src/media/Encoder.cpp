#include "media/Encoder.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cmath>
#include <fstream>

namespace editroom {
namespace {

bool receive(AVCodecContext* ctx, AVFormatContext* fmt, AVStream* stream) {
    AVPacket* packet = av_packet_alloc();
    while (true) {
        int result = avcodec_receive_packet(ctx, packet);
        if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
            av_packet_free(&packet);
            return true;
        }
        if (result < 0) {
            av_packet_free(&packet);
            return false;
        }
        av_packet_rescale_ts(packet, ctx->time_base, stream->time_base);
        packet->stream_index = stream->index;
        if (av_interleaved_write_frame(fmt, packet) < 0) {
            av_packet_free(&packet);
            return false;
        }
        av_packet_unref(packet);
    }
}

}  // namespace

bool encodeWav(const std::string& path, const float* stereo, int frames, int rate, std::string* error) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        if (error) *error = "could not write wav";
        return false;
    }
    int dataBytes = frames * 4;
    int riff = 36 + dataBytes;
    auto write32 = [&](uint32_t v) { out.write(reinterpret_cast<char*>(&v), 4); };
    auto write16 = [&](uint16_t v) { out.write(reinterpret_cast<char*>(&v), 2); };
    out.write("RIFF", 4);
    write32(riff);
    out.write("WAVEfmt ", 8);
    write32(16);
    write16(1);
    write16(2);
    write32(rate);
    write32(rate * 4);
    write16(4);
    write16(16);
    out.write("data", 4);
    write32(dataBytes);
    for (int i = 0; i < frames * 2; ++i) {
        float s = std::clamp(stereo[i], -1.f, 1.f);
        int16_t pcm = (int16_t)std::lround(s * 32767);
        write16((uint16_t)pcm);
    }
    return true;
}

bool encodeMp4(const std::string& path, const EncodeRequest& request, const std::vector<Frame>& frames, std::string* error) {
    EncodeStream stream;
    stream.frameCount = (int)frames.size();
    stream.frame = [&](int i, Frame& out) {
        out = frames[i];
        return true;
    };
    return encodeMp4Stream(path, request, stream, error);
}

bool encodeMp4Stream(const std::string& path, const EncodeRequest& request, const EncodeStream& source, std::string* error) {
    if (source.frameCount <= 0) {
        if (error) *error = "duration is zero";
        return false;
    }
    const AVCodec* codec = avcodec_find_encoder_by_name(request.hevc ? "hevc_mf" : "h264_mf");
    if (!codec) {
        if (error) *error = "Media Foundation encoder is missing";
        return false;
    }
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    ctx->width = request.width;
    ctx->height = request.height;
    ctx->pix_fmt = AV_PIX_FMT_NV12;
    ctx->time_base = AVRational{request.fpsDen, request.fpsNum};
    ctx->framerate = AVRational{request.fpsNum, request.fpsDen};
    ctx->bit_rate = request.videoBitrate;
    ctx->gop_size = request.fpsNum / std::max(1, request.fpsDen);
    if (avcodec_open2(ctx, codec, nullptr) < 0) {
        avcodec_free_context(&ctx);
        if (error) *error = "could not open the Media Foundation encoder";
        return false;
    }
    AVFormatContext* fmt = nullptr;
    if (avformat_alloc_output_context2(&fmt, nullptr, "mp4", path.c_str()) < 0) {
        avcodec_free_context(&ctx);
        if (error) *error = "could not create mp4";
        return false;
    }
    AVStream* stream = avformat_new_stream(fmt, nullptr);
    avcodec_parameters_from_context(stream->codecpar, ctx);
    stream->time_base = ctx->time_base;

    // Optional AAC track.
    AVCodecContext* actx = nullptr;
    AVStream* astream = nullptr;
    SwrContext* swr = nullptr;
    AVFrame* aframe = nullptr;
    int audioFrames = (int)(request.audio.size() / 2);
    int audioDone = 0;
    int64_t audioPts = 0;
    if (audioFrames > 0) {
        if (const AVCodec* acodec = avcodec_find_encoder_by_name("aac_mf")) {
            actx = avcodec_alloc_context3(acodec);
            actx->sample_rate = request.audioRate;
            av_channel_layout_default(&actx->ch_layout, 2);
            actx->sample_fmt = AV_SAMPLE_FMT_S16;
            {
                const void* formats = nullptr;
                int count = 0;
                if (avcodec_get_supported_config(nullptr, acodec, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, &formats, &count) >= 0 && formats && count > 0)
                    actx->sample_fmt = static_cast<const AVSampleFormat*>(formats)[0];
            }
            actx->bit_rate = 192000;
            actx->time_base = AVRational{1, request.audioRate};
            if (avcodec_open2(actx, acodec, nullptr) < 0) {
                avcodec_free_context(&actx);
            } else {
                astream = avformat_new_stream(fmt, nullptr);
                avcodec_parameters_from_context(astream->codecpar, actx);
                astream->time_base = actx->time_base;
                AVChannelLayout inLayout;
                av_channel_layout_default(&inLayout, 2);
                swr_alloc_set_opts2(&swr, &actx->ch_layout, actx->sample_fmt, request.audioRate, &inLayout, AV_SAMPLE_FMT_FLT, request.audioRate, 0, nullptr);
                if (!swr || swr_init(swr) < 0) swr_free(&swr);
                aframe = av_frame_alloc();
            }
        }
    }
    if (!(fmt->oformat->flags & AVFMT_NOFILE) && avio_open(&fmt->pb, path.c_str(), AVIO_FLAG_WRITE) < 0) {
        avformat_free_context(fmt);
        avcodec_free_context(&ctx);
        if (actx) avcodec_free_context(&actx);
        if (error) *error = "could not write mp4";
        return false;
    }
    if (avformat_write_header(fmt, nullptr) < 0) {
        if (error) *error = "could not write mp4 header";
        avio_closep(&fmt->pb);
        avformat_free_context(fmt);
        avcodec_free_context(&ctx);
        if (actx) avcodec_free_context(&actx);
        return false;
    }
    SwsContext* sws = sws_getContext(request.width, request.height, AV_PIX_FMT_RGBA, request.width, request.height, AV_PIX_FMT_NV12, SWS_BILINEAR,
                                     nullptr, nullptr, nullptr);
    AVFrame* frame = av_frame_alloc();
    frame->format = AV_PIX_FMT_NV12;
    frame->width = request.width;
    frame->height = request.height;
    av_frame_get_buffer(frame, 32);

    int chunk = actx && actx->frame_size > 0 ? actx->frame_size : 1024;
    auto feedAudio = [&](int upTo, bool final) {
        if (!actx || !swr) return true;
        while (audioDone < upTo || (final && audioDone < audioFrames)) {
            int n = std::min(chunk, audioFrames - audioDone);
            if (n <= 0) break;
            av_frame_unref(aframe);
            aframe->nb_samples = chunk;
            aframe->format = actx->sample_fmt;
            aframe->sample_rate = actx->sample_rate;
            av_channel_layout_copy(&aframe->ch_layout, &actx->ch_layout);
            if (av_frame_get_buffer(aframe, 0) < 0) return false;
            std::vector<float> padded((size_t)chunk * 2, 0.f);
            std::copy(request.audio.begin() + (size_t)audioDone * 2, request.audio.begin() + (size_t)(audioDone + n) * 2, padded.begin());
            const uint8_t* in[1] = {reinterpret_cast<const uint8_t*>(padded.data())};
            if (swr_convert(swr, aframe->data, chunk, in, chunk) < 0) return false;
            aframe->pts = audioPts;
            audioPts += chunk;
            audioDone += n;
            if (avcodec_send_frame(actx, aframe) < 0 || !receive(actx, fmt, astream)) return false;
        }
        return true;
    };

    bool ok = true;
    Frame picture;
    for (int i = 0; i < source.frameCount; ++i) {
        if (source.progress && !source.progress(double(i) / source.frameCount)) {
            ok = false;
            if (error) *error = "cancelled";
            break;
        }
        if (!source.frame(i, picture) || picture.rgba.size() != (size_t)request.width * request.height * 4) {
            ok = false;
            break;
        }
        const uint8_t* srcData[4] = {picture.rgba.data(), nullptr, nullptr, nullptr};
        int srcStride[4] = {request.width * 4, 0, 0, 0};
        av_frame_make_writable(frame);
        sws_scale(sws, srcData, srcStride, 0, request.height, frame->data, frame->linesize);
        frame->pts = i;
        if (avcodec_send_frame(ctx, frame) < 0 || !receive(ctx, fmt, stream)) {
            ok = false;
            break;
        }
        int upTo = (int)((double)(i + 1) * request.fpsDen / request.fpsNum * request.audioRate);
        if (!feedAudio(upTo, false)) {
            ok = false;
            break;
        }
    }
    if (ok) {
        avcodec_send_frame(ctx, nullptr);
        ok = receive(ctx, fmt, stream);
    }
    if (ok && actx && swr) {
        ok = feedAudio(audioFrames, true);
        if (ok) {
            avcodec_send_frame(actx, nullptr);
            ok = receive(actx, fmt, astream);
        }
    }
    if (ok && av_write_trailer(fmt) < 0) ok = false;
    av_frame_free(&frame);
    av_frame_free(&aframe);
    swr_free(&swr);
    sws_freeContext(sws);
    avio_closep(&fmt->pb);
    avformat_free_context(fmt);
    avcodec_free_context(&ctx);
    if (actx) avcodec_free_context(&actx);
    if (!ok && error && error->empty()) *error = "encode failed";
    return ok;
}

}  // namespace editroom
