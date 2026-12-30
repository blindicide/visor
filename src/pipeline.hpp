#pragma once
#include <string>
#include <vector>
#include <functional>

namespace visor {
struct Options {
    std::string input, output;
    int seconds = 0;
    std::string filter = "auto";
    int width = 1920, height = 1080;
    int crf = 18;
    std::string speed = "veryfast";
    bool copy_audio = true;
    // Called on the processing thread. Return false to cancel.
    std::function<bool(double)> progress;
};
struct Report {
    int width, height;
    double media_seconds, wall_seconds;
    std::vector<double> scale_ms;
    std::string filter;
};
Report run(const Options& options);
}
