#include "pipeline.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>

constexpr auto usage =
    "visor benchmark INPUT [--seconds N] [--filter bicubic|lanczos]\n"
    "visor convert INPUT OUTPUT.mp4 [--seconds N] [--filter bicubic|lanczos]\n";

int main(int argc, char** argv) try {
    using namespace std::string_view_literals;
    if (argc == 1 || argv[1] == "--help"sv) {
        std::cout << usage;
        return 0;
    }
    bool convert = argv[1] == "convert"sv;
    int i = convert ? 4 : 3;
    if (argc < i || (!convert && argv[1] != "benchmark"sv))
        throw std::invalid_argument(usage);
    visor::Options opt{argv[2], convert ? argv[3] : ""};
    if (!std::filesystem::is_regular_file(opt.input))
        throw std::invalid_argument("Expected a local input file");
    if (convert) {
        std::filesystem::path path(opt.output);
        if (path.extension() != ".mp4" || std::filesystem::exists(path) || std::filesystem::is_symlink(path))
            throw std::invalid_argument("Choose a new .mp4 output file");
        opt.output = std::filesystem::absolute(path).string();
    }
    for (; i < argc; i += 2) {
        if (i + 1 == argc) throw std::invalid_argument(usage);
        std::string_view value(argv[i+1]);
        if (argv[i] == "--seconds"sv) {
            auto end = value.data() + value.size();
            auto [ptr, error] = std::from_chars(value.data(), end, opt.seconds);
            if (ptr != end || error != std::errc{} || opt.seconds <= 0)
                throw std::invalid_argument("Expected a positive whole number of seconds");
        } else if (argv[i] == "--filter"sv && (value == "bicubic" || value == "lanczos")) {
            opt.lanczos = value == "lanczos";
        } else throw std::invalid_argument(usage);
    }
    auto report = visor::run(opt);
    auto& t = report.scale_ms;
    std::sort(t.begin(), t.end());
    auto percentile = [&](double q) { return t.at(size_t(std::ceil(q*t.size()))-1); };
    std::cout << argv[1] << " " << report.width << 'x' << report.height << " -> 1920x1080 "
              << (opt.lanczos ? "lanczos" : "bicubic") << std::fixed << std::setprecision(3)
              << "\nframes=" << t.size() << " media_s=" << report.media_seconds
              << " wall_s=" << report.wall_seconds << " fps=" << t.size()/report.wall_seconds
              << " realtime=" << report.media_seconds/report.wall_seconds
              << "\nscale_mean_ms=" << std::accumulate(t.begin(), t.end(), 0.0)/t.size()
              << " scale_p95_ms=" << percentile(.95) << " scale_p99_ms=" << percentile(.99) << '\n';
} catch (const std::exception& e) {
    std::cerr << "visor: " << e.what() << '\n';
    return 1;
}
