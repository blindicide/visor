#pragma once
#include <string>
#include <vector>

namespace visor {
struct Options {
    std::string input, output;
    int seconds = 0;
    std::string filter = "auto";
    int width = 1920, height = 1080;
};
struct Report {
    int width, height;
    double media_seconds, wall_seconds;
    std::vector<double> scale_ms;
    std::string filter;
};
Report run(const Options& options);
}
