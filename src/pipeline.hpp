#pragma once
#include <string>
#include <vector>

namespace visor {
struct Options {
    std::string input, output;
    int seconds = 0;
    std::string filter = "bicubic";
};
struct Report {
    int width, height;
    double media_seconds, wall_seconds;
    std::vector<double> scale_ms;
};
Report run(const Options& options);
}
