#include "pipeline.hpp"
#include "adaptive.hpp"
#include <chrono>
#include <cstdio>
#include <memory>
#include <stdexcept>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}

namespace visor {
namespace {
using Clock = std::chrono::steady_clock;
void check(int rc, const char* operation) {
    if (rc >= 0) return;
    char msg[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(rc, msg, sizeof msg);
    throw std::runtime_error(std::string(operation) + ": " + msg);
}
template<auto release, class T> auto own(T* p) {
    if (!p) throw std::bad_alloc();
    return std::unique_ptr<T, decltype([](T* ptr){ release(&ptr); })>(p);
}
struct Mux {
    AVFormatContext* out = nullptr;
    AVStream *video = nullptr, *audio = nullptr;
    AVCodecContext* encoder = nullptr;
    std::string output_path;
    bool keep = false;
    ~Mux() {
        avcodec_free_context(&encoder);
        if (out) {
            avio_closep(&out->pb);
            avformat_free_context(out);
        }
        if (!keep && !output_path.empty()) std::remove(output_path.c_str());
    }
    void open(const Options& opt, AVStream* v, AVStream* a, AVRational fps, AVRational sar) {
        output_path = opt.output;
        const auto& path = opt.output;
        const auto* codec = avcodec_find_encoder_by_name("libx264");
        if (!codec) throw std::runtime_error("FFmpeg needs libx264 support");
        check(avformat_alloc_output_context2(&out, nullptr, "mp4", path.c_str()), "MP4");
        video = avformat_new_stream(out, nullptr);
        encoder = avcodec_alloc_context3(codec);
        if (!video || !encoder) throw std::bad_alloc();
        encoder->width = opt.width;
        encoder->height = opt.height;
        encoder->pix_fmt = AV_PIX_FMT_YUV420P;
        encoder->time_base = video->time_base = v->time_base;
        encoder->framerate = video->avg_frame_rate = fps;
        encoder->sample_aspect_ratio = video->sample_aspect_ratio = sar;
        encoder->color_range = v->codecpar->color_range;
        encoder->colorspace = v->codecpar->color_space;
        encoder->color_primaries = v->codecpar->color_primaries;
        encoder->color_trc = v->codecpar->color_trc;
        encoder->flags |= AV_CODEC_FLAG_GLOBAL_HEADER | AV_CODEC_FLAG_FRAME_DURATION;
        check(av_opt_set(encoder->priv_data, "preset", opt.speed.c_str(), 0), "preset");
        check(av_opt_set_int(encoder->priv_data, "crf", opt.crf, 0), "crf");
        check(avcodec_open2(encoder, codec, nullptr), "encoder");
        check(avcodec_parameters_from_context(video->codecpar, encoder), "video parameters");
        if (a && opt.copy_audio) {
            audio = avformat_new_stream(out, nullptr);
            if (!audio) throw std::bad_alloc();
            check(avcodec_parameters_copy(audio->codecpar, a->codecpar), "audio parameters");
            audio->codecpar->codec_tag = 0;
            if (!audio->codecpar->frame_size)
                audio->codecpar->frame_size = av_get_audio_frame_duration2(audio->codecpar, 0);
            audio->time_base = a->time_base;
        }
        check(avio_open(&out->pb, path.c_str(), AVIO_FLAG_WRITE), "output");
        check(avformat_write_header(out, nullptr), "MP4 header (check audio compatibility)");
    }
    void write(AVPacket* packet, AVRational base, AVStream* stream) {
        av_packet_rescale_ts(packet, base, stream->time_base);
        packet->stream_index = stream->index;
        packet->pos = -1;
        check(av_interleaved_write_frame(out, packet), "mux");
    }
    void encode(AVFrame* frame, AVPacket* packet) {
        check(avcodec_send_frame(encoder, frame), "encode");
        for (;;) {
            int rc = avcodec_receive_packet(encoder, packet);
            if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return;
            check(rc, "encoded packet");
            write(packet, encoder->time_base, video);
        }
    }
};
}

Report run(const Options& opt) {
    const int width = opt.width, height = opt.height;
    if (width < 2 || height < 2 || width%2 || height%2 || width > 8192 || height > 8192)
        throw std::invalid_argument("Output dimensions must be even and between 2 and 8192");
    auto start = Clock::now();
    av_log_set_level(AV_LOG_WARNING);
    AVFormatContext* raw = nullptr;
    check(avformat_open_input(&raw, opt.input.c_str(), nullptr, nullptr), "input");
    auto in = own<avformat_close_input>(raw);
    check(avformat_find_stream_info(raw, nullptr), "stream info");
    const AVCodec* codec = nullptr;
    int vi = av_find_best_stream(raw, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    check(vi, "video stream");
    int ai = av_find_best_stream(raw, AVMEDIA_TYPE_AUDIO, -1, vi, nullptr, 0);
    auto* v = raw->streams[vi];
    auto* a = ai < 0 ? nullptr : raw->streams[ai];
    auto dec = own<avcodec_free_context>(avcodec_alloc_context3(codec));
    check(avcodec_parameters_to_context(dec.get(), v->codecpar), "decoder parameters");
    dec->pkt_timebase = v->time_base;
    check(avcodec_open2(dec.get(), codec, nullptr), "decoder");
    auto fps = av_guess_frame_rate(raw, v, nullptr);
    if (fps.num <= 0 || dec->pix_fmt != AV_PIX_FMT_YUV420P)
        throw std::runtime_error("Expected 8-bit yuv420p with known frame rate");
    Report r{dec->width, dec->height, 0, 0, {}, opt.filter};
    const bool shrinking = width < r.width || height < r.height;
    const bool growing = width > r.width || height > r.height;
    if (r.filter == "auto") r.filter = shrinking && !growing ? "area" : "bicubic";
    int flags = SWS_BICUBIC;
    if (r.filter == "area") flags = SWS_AREA;
    else if (r.filter == "lanczos") flags = SWS_LANCZOS;
    else if (r.filter != "bicubic" && r.filter != "visor" && r.filter != "visor-scalar")
        throw std::invalid_argument("Unknown filter: " + r.filter);
    auto sar = av_guess_sample_aspect_ratio(raw, v, nullptr);
    if (!sar.num) sar = {1,1};
    sar = av_mul_q(sar, av_mul_q({r.width, r.height}, {height, width}));
    av_reduce(&sar.num, &sar.den, sar.num, sar.den, 65535);
    auto src = own<av_frame_free>(av_frame_alloc());
    auto dst = own<av_frame_free>(av_frame_alloc());
    dst->format = AV_PIX_FMT_YUV420P;
    dst->width = width;
    dst->height = height;
    dst->sample_aspect_ratio = sar;
    check(av_frame_get_buffer(dst.get(), 32), "frame buffer");
    std::unique_ptr<SwsContext, decltype(&sws_freeContext)> scale(
        sws_getContext(r.width, r.height, dec->pix_fmt, width, height, AV_PIX_FMT_YUV420P,
                       flags, nullptr, nullptr, nullptr), sws_freeContext);
    if (!scale) throw std::runtime_error("Cannot initialize scaler");
    std::unique_ptr<Adaptive> adaptive;
    if (r.filter == "visor" || r.filter == "visor-scalar") {
        if (shrinking)
            throw std::runtime_error("Visor filter supports upscaling only");
        adaptive = std::make_unique<Adaptive>(r.width, r.height, width, height, r.filter == "visor");
        r.filter = adaptive->uses_avx2() ? "visor-avx2" : "visor-scalar";
    }
    auto packet = own<av_packet_free>(av_packet_alloc());
    auto encoded = own<av_packet_free>(av_packet_alloc());
    Mux mux;
    if (!opt.output.empty()) mux.open(opt, v, a, fps, sar);
    const int64_t origin = v->start_time == AV_NOPTS_VALUE ? 0 : v->start_time;
    const int64_t limit = origin + av_rescale_q(opt.seconds, {1,1}, v->time_base);
    int64_t first = AV_NOPTS_VALUE;
    double scale_ms_total = 0;
    auto progress = [&](bool finalizing = false) {
        if (!opt.progress) return true;
        Progress state;
        state.frames = static_cast<int64_t>(r.scale_ms.size());
        state.media_seconds = r.media_seconds;
        state.wall_seconds = std::chrono::duration<double>(Clock::now() - start).count();
        state.scale_ms_total = scale_ms_total;
        state.filter = r.filter;
        state.finalizing = finalizing;
        return opt.progress(state);
    };
    bool video_done = false, audio_done = !mux.audio;
    auto decode = [&](AVPacket* input) {
        check(avcodec_send_packet(dec.get(), input), "decode");
        for (;;) {
            int rc = avcodec_receive_frame(dec.get(), src.get());
            if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return;
            check(rc, "decoded frame");
            auto pts = src->best_effort_timestamp;
            if (pts == AV_NOPTS_VALUE || src->width != r.width || src->height != r.height ||
                src->format != dst->format || (src->flags & AV_FRAME_FLAG_INTERLACED))
                throw std::runtime_error("Expected timestamped, progressive, fixed-format video");
            if (opt.seconds && pts >= limit) { video_done = true; return; }
            if (first == AV_NOPTS_VALUE) first = pts;
            check(av_frame_make_writable(dst.get()), "writable frame");
            auto before = Clock::now();
            int rows = sws_scale(scale.get(), src->data, src->linesize, 0, r.height, dst->data, dst->linesize);
            // Keep swscale chroma handling; replace only the luma plane.
            if (adaptive) adaptive->scale(src->data[0], src->linesize[0], dst->data[0], dst->linesize[0]);
            auto elapsed = Clock::now() - before;
            if (rows != height) throw std::runtime_error("Incomplete scaled frame");
            const double scale_ms = std::chrono::duration<double, std::milli>(elapsed).count();
            r.scale_ms.push_back(scale_ms);
            scale_ms_total += scale_ms;
            dst->pts = pts;
            dst->duration = src->duration > 0 ? src->duration : av_rescale_q(1, av_inv_q(fps), v->time_base);
            r.media_seconds = (pts - first + dst->duration) * av_q2d(v->time_base);
            if (!progress()) throw std::runtime_error("Cancelled");
            if (mux.out) mux.encode(dst.get(), encoded.get());
        }
    };
    while (!video_done || !audio_done) {
        int rc = av_read_frame(raw, packet.get());
        if (rc == AVERROR_EOF) break;
        check(rc, "read packet");
        if (!video_done && packet->stream_index == vi) decode(packet.get());
        if (!audio_done && packet->stream_index == ai) {
            if (opt.seconds && av_compare_ts(packet->pts, a->time_base, limit, v->time_base) >= 0)
                audio_done = true;
            else mux.write(packet.get(), a->time_base, mux.audio);
        }
        av_packet_unref(packet.get());
    }
    if (!video_done) decode(nullptr);
    if (r.scale_ms.empty()) throw std::runtime_error("No video frames");
    if (mux.out) {
        if (!progress(true)) throw std::runtime_error("Cancelled");
        mux.encode(nullptr, encoded.get());
        check(av_write_trailer(mux.out), "MP4 trailer");
        check(avio_closep(&mux.out->pb), "close output");
        mux.keep = true;
    }
    r.wall_seconds = std::chrono::duration<double>(Clock::now() - start).count();
    return r;
}
}
