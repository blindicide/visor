#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <functional>

namespace visor {
// Snapshot of conversion progress. All values are monotonic within one run.
struct Progress {
    int64_t frames = 0;          // frames decoded and scaled so far
    double media_seconds = 0;    // processed media time, in seconds
    double wall_seconds = 0;     // monotonic elapsed wall time since run() started
    double scale_ms_total = 0;   // cumulative CPU scaling time, in milliseconds
    std::string filter;          // resolved filter/backend name once selected
    bool finalizing = false;     // encoder drain / output close and save phase
};
struct Options {
    std::string input, output;
    int seconds = 0;
    std::string filter = "auto";
    int width = 1920, height = 1080;
    int crf = 18;
    std::string speed = "veryfast";
    bool copy_audio = true;
    // Called on the processing thread. Return false to cancel.
    std::function<bool(const Progress&)> progress;
};
struct Report {
    int width, height;
    double media_seconds, wall_seconds;
    std::vector<double> scale_ms;
    std::string filter;
};
Report run(const Options& options);
}
