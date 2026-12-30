#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>

namespace analytics {
// Rolling measurements use this short window, in wall seconds.
constexpr double kRollingWindow = 1.0;

struct Sample {
    double wall_seconds = 0;
    int64_t frames = 0;
    double media_seconds = 0;
};

struct Metrics {
    double elapsed = 0;
    int64_t frames = 0;
    double media_seconds = 0;

    bool has_avg_fps = false;
    double avg_fps = 0;
    bool has_avg_speed = false;
    double avg_speed = 0;

    bool has_rolling_fps = false;
    double rolling_fps = 0;
    bool has_rolling_speed = false;
    double rolling_speed = 0;

    bool has_eta = false;
    double eta_seconds = 0;

    bool has_scale = false;
    double scale_mean_ms = 0;
};

// Computes live conversion metrics from a monotonic progress snapshot.
// target_seconds <= 0 means the source/target duration is unknown.
inline Metrics compute(const std::deque<Sample>& samples, int64_t frames,
                       double media_seconds, double elapsed, double target_seconds,
                       double scale_ms_total, double rolling_window = kRollingWindow) {
    Metrics m;
    m.frames = frames;
    m.media_seconds = media_seconds > 0 ? media_seconds : 0;
    m.elapsed = elapsed > 0 ? elapsed : 0;

    if (m.elapsed > 0 && frames > 0) {
        m.has_avg_fps = true;
        m.avg_fps = frames / m.elapsed;
    }
    if (m.elapsed > 0 && m.media_seconds > 0) {
        m.has_avg_speed = true;
        m.avg_speed = m.media_seconds / m.elapsed;
    }
    if (frames > 0 && scale_ms_total >= 0) {
        m.has_scale = true;
        m.scale_mean_ms = scale_ms_total / frames;
    }

    if (samples.size() >= 2) {
        const Sample& latest = samples.back();
        const Sample* ref = &samples.front();
        for (size_t i = 0; i + 1 < samples.size(); ++i) {
            if (latest.wall_seconds - samples[i].wall_seconds >= rolling_window) {
                ref = &samples[i];
            } else {
                break;
            }
        }
        const double dt = latest.wall_seconds - ref->wall_seconds;
        const int64_t df = latest.frames - ref->frames;
        const double dm = latest.media_seconds - ref->media_seconds;
        if (dt > 0 && df > 0) {
            m.has_rolling_fps = true;
            m.rolling_fps = df / dt;
        }
        if (dt > 0 && dm > 0) {
            m.has_rolling_speed = true;
            m.rolling_speed = dm / dt;
        }
    }

    if (target_seconds > 0 && m.has_avg_speed && m.avg_speed > 0) {
        const double remaining = std::max(0.0, target_seconds - m.media_seconds);
        m.has_eta = true;
        m.eta_seconds = remaining / m.avg_speed;
    }
    return m;
}
}
