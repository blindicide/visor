#include "media.hpp"
#include <QFileInfo>
#include <QLocale>
#include <memory>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace {
template<auto release, class T> auto own(T* p) {
    return std::unique_ptr<T, decltype([](T* ptr){ release(&ptr); })>(p);
}
QString name(const char* text) { return text ? QString::fromUtf8(text) : QStringLiteral("Unknown"); }
QString rate(int64_t n) { return n > 0 ? QString::number(n/1000) + " kb/s" : "Unknown"; }
QString duration(int s) {
    if (!s) return "—";
    return QString("%1:%2:%3").arg(s/3600).arg(s/60%60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'));
}
QImage preview(AVFormatContext* input, int index, const AVCodec* codec) {
    auto dec = own<avcodec_free_context>(avcodec_alloc_context3(codec));
    auto pkt = own<av_packet_free>(av_packet_alloc());
    auto frame = own<av_frame_free>(av_frame_alloc());
    if (!dec || !pkt || !frame || avcodec_parameters_to_context(dec.get(),input->streams[index]->codecpar)<0
        || avcodec_open2(dec.get(),codec,nullptr)<0) return {};
    if (input->duration > 5*AV_TIME_BASE)
        av_seek_frame(input,-1,std::min<int64_t>(input->duration/5,30*AV_TIME_BASE),AVSEEK_FLAG_BACKWARD);
    for (int i=0; i<300 && av_read_frame(input,pkt.get())>=0; ++i) {
        bool sent = pkt->stream_index == index && avcodec_send_packet(dec.get(),pkt.get())>=0;
        av_packet_unref(pkt.get());
        if (!sent || avcodec_receive_frame(dec.get(),frame.get())<0) continue;
        auto size = QSize(frame->width,frame->height).scaled(320,180,Qt::KeepAspectRatio);
        QImage img(size,QImage::Format_RGB32);
        if (img.isNull()) break;
        std::unique_ptr<SwsContext,decltype(&sws_freeContext)> scale(sws_getContext(frame->width,frame->height,
            AVPixelFormat(frame->format),img.width(),img.height(),AV_PIX_FMT_BGRA,SWS_BILINEAR,
            nullptr,nullptr,nullptr),sws_freeContext);
        uint8_t* pixels[] = {img.bits(),nullptr,nullptr,nullptr};
        int stride[] = {int(img.bytesPerLine()),0,0,0};
        if (scale && sws_scale(scale.get(),frame->data,frame->linesize,0,frame->height,pixels,stride)==img.height()) return img;
        break;
    }
    return {};
}
}

Media inspect(const QString& path) {
    Media m;
    m.path = path;
    AVFormatContext* raw = nullptr;
    if (avformat_open_input(&raw,path.toUtf8().constData(),nullptr,nullptr)<0) {
        m.error = "Cannot open media file";
        return m;
    }
    auto input = own<avformat_close_input>(raw);
    const AVCodec* codec = nullptr;
    int vi = avformat_find_stream_info(raw,nullptr)<0 ? -1 : av_find_best_stream(raw,AVMEDIA_TYPE_VIDEO,-1,-1,&codec,0);
    if (vi<0) { m.error = "No decodable video stream"; return m; }
    auto* stream = raw->streams[vi];
    auto* v = stream->codecpar;
    auto fps = av_guess_frame_rate(raw,stream,nullptr);
    auto sar = av_guess_sample_aspect_ratio(raw,stream,nullptr);
    m.width = v->width;
    m.height = v->height;
    m.seconds = raw->duration>0 ? double(raw->duration)/AV_TIME_BASE : 0;
    int ai = av_find_best_stream(raw,AVMEDIA_TYPE_AUDIO,-1,vi,nullptr,0);
    m.summary = QString("%1 × %2     ·     %3 fps     ·     %4\n%5     ·     %6     ·     %7")
        .arg(m.width).arg(m.height).arg(fps.num ? QString::number(av_q2d(fps),'f',3) : "—")
        .arg(duration(qRound(m.seconds)),name(codec->name).toUpper(),
             ai<0 ? "No audio" : name(avcodec_get_name(raw->streams[ai]->codecpar->codec_id)).toUpper(),
             QLocale().formattedDataSize(QFileInfo(path).size()));
    m.extended = m.summary + QString("\n\nContainer: %1  ·  %2\nPixel format: %3  ·  %4\nColor: %5  /  %6  /  %7\nFrame rate: %8/%9  ·  Pixel aspect: %10\n")
        .arg(name(raw->iformat->long_name),rate(raw->bit_rate),name(av_get_pix_fmt_name(AVPixelFormat(v->format))),
             name(av_color_range_name(v->color_range)),name(av_color_space_name(v->color_space)),
             name(av_color_primaries_name(v->color_primaries)),name(av_color_transfer_name(v->color_trc)))
        .arg(fps.num).arg(fps.den).arg(sar.num ? QString("%1:%2").arg(sar.num).arg(sar.den) : "Unknown");
    for (unsigned i=0; i<raw->nb_streams; ++i) {
        auto* s = raw->streams[i];
        auto* p = s->codecpar;
        auto* lang = av_dict_get(s->metadata,"language",nullptr,0);
        m.extended += QString("\n#%1  %2  ·  %3  ·  %4").arg(i).arg(name(av_get_media_type_string(p->codec_type)),
            name(avcodec_get_name(p->codec_id)),rate(p->bit_rate));
        if (p->codec_type==AVMEDIA_TYPE_AUDIO)
            m.extended += QString("  ·  %1 Hz  ·  %2 ch").arg(p->sample_rate).arg(p->ch_layout.nb_channels);
        if (lang) m.extended += "  ·  " + name(lang->value);
    }
    m.extended += "\n\n" + path;
    if (v->format != AV_PIX_FMT_YUV420P || !fps.num) m.error = "Requires 8-bit yuv420p and a known frame rate";
    m.thumbnail = preview(raw,vi,codec);
    return m;
}
