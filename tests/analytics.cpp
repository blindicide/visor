#include "../gui/analytics.hpp"
#include <cassert>
#include <cmath>
#include <deque>
#include <iostream>

using analytics::Sample;

static bool near(double a, double b, double eps = 1e-9) {
    return std::abs(a - b) <= eps;
}

int main() {
    // Empty / unmeasurable progress shows unavailable values.
    {
        auto m = analytics::compute({}, 0, 0, 0, 0, 0);
        assert(!m.has_avg_fps && !m.has_avg_speed);
        assert(!m.has_rolling_fps && !m.has_rolling_speed);
        assert(!m.has_eta && !m.has_scale);
    }
    // Averages, scaling mean and ETA from a known target (preview limit).
    {
        std::deque<Sample> samples{{1.0, 10, 2.0}, {2.0, 20, 4.0}};
        auto m = analytics::compute(samples, 20, 4.0, 2.0, 10.0, 100.0);
        assert(m.has_avg_fps && near(m.avg_fps, 10.0));
        assert(m.has_avg_speed && near(m.avg_speed, 2.0));
        assert(m.has_scale && near(m.scale_mean_ms, 5.0));
        assert(m.has_eta && near(m.eta_seconds, 3.0));
        assert(m.has_rolling_fps && near(m.rolling_fps, 14.0)); // 10 frames / 1.0s - 1.0s
        assert(m.has_rolling_speed && near(m.rolling_speed, 3.0));
    }
    // Rolling window uses a sample at least one second old, not the whole run.
    {
        std::deque<Sample> samples{
            {0.0, 0, 0.0}, {0.5, 10, 5.0}, {1.0, 20, 10.0}, {2.0, 60, 30.0}};
        auto m = analytics::compute(samples, 60, 30.0, 2.0, 60.0, 0.0);
        assert(m.has_rolling_fps && near(m.rolling_fps, 40.0)); // 60-20 over 1.0s
        assert(m.has_rolling_speed && near(m.rolling_speed, 20.0));
        assert(m.has_eta && near(m.eta_seconds, 2.0)); // 30 media s left / 15x avg? avg=30/2=15 => 2
    }
    // Unknown target hides ETA; reaching the target gives a zero ETA.
    {
        std::deque<Sample> samples{{0.2, 4, 0.1}, {0.4, 8, 0.2}};
        auto unknown = analytics::compute(samples, 8, 0.2, 0.4, 0.0, 10.0);
        assert(!unknown.has_eta);
        auto done = analytics::compute(samples, 8, 1.0, 0.4, 1.0, 10.0);
        assert(done.has_eta && near(done.eta_seconds, 0.0));
    }
    // A stalled or single-sample progress callback has no rolling rate.
    {
        std::deque<Sample> one{{1.0, 5, 1.0}};
        auto m = analytics::compute(one, 5, 1.0, 1.0, 5.0, 50.0);
        assert(!m.has_rolling_fps && !m.has_rolling_speed);
        assert(m.has_avg_fps && m.has_avg_speed && m.has_eta);
        std::deque<Sample> stalled{{1.0, 5, 1.0}, {2.0, 5, 1.0}};
        auto s = analytics::compute(stalled, 5, 1.0, 2.0, 5.0, 50.0);
        assert(!s.has_rolling_fps && !s.has_rolling_speed);
        assert(s.has_eta);
    }
    // A reset per-file snapshot does not inherit previous samples.
    {
        std::deque<Sample> fresh{{0.0, 0, 0.0}};
        auto m = analytics::compute(fresh, 1, 0.04, 0.1, 2.0, 2.0);
        assert(near(m.avg_fps, 10.0));
        assert(!m.has_rolling_fps);
    }
    std::cout << "analytics tests passed\n";
}
