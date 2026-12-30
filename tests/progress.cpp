#include "../src/pipeline.hpp"
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    fs::path dir = fs::temp_directory_path() / ("visor-progress-" + std::to_string(::getpid()));
    fs::create_directories(dir);
    fs::path input = dir / "clip.mp4";
    std::string gen = "ffmpeg -v error -y -f lavfi -i testsrc2=size=320x180:rate=24 -t 2.0 "
                      "-c:v libx264 -preset ultrafast \"" + input.string() + "\"";
    if (std::system(gen.c_str()) != 0) return 2;
    struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); } } cleanup{dir};

    std::vector<visor::Progress> seen;
    visor::Options opt;
    opt.input = input.string();
    opt.output.clear();
    opt.width = 640;
    opt.height = 360;
    opt.seconds = 1; // preview limit: 1 second = 24 of 48 frames
    opt.filter = "visor-scalar";
    opt.progress = [&](const visor::Progress& p) {
        seen.push_back(p);
        return true;
    };
    auto report = visor::run(opt);
    assert(!seen.empty());
    assert(seen.back().finalizing == false); // benchmark has no encoder finalization
    const auto& last = seen.back();
    assert(last.frames == static_cast<int64_t>(report.scale_ms.size()));
    assert(last.frames == 24);
    assert(std::abs(last.media_seconds - report.media_seconds) < 1e-6);
    assert(last.wall_seconds <= report.wall_seconds);
    assert(last.filter == report.filter && report.filter == "visor-scalar");
    double scaleSum = 0;
    for (double ms : report.scale_ms) scaleSum += ms;
    assert(std::abs(last.scale_ms_total - scaleSum) < 1e-6);
    for (size_t i = 1; i < seen.size(); ++i) {
        assert(seen[i].frames >= seen[i-1].frames);
        assert(seen[i].media_seconds >= seen[i-1].media_seconds);
        assert(seen[i].wall_seconds >= seen[i-1].wall_seconds);
    }

    // Conversion reports finalizing after the last frame, before the report.
    fs::path output = dir / "out.mp4";
    opt.output = output.string();
    opt.progress = [&](const visor::Progress& p) {
        seen.push_back(p);
        return true;
    };
    seen.clear();
    auto converted = visor::run(opt);
    assert(!seen.empty() && seen.back().finalizing);
    assert(seen.back().frames == static_cast<int64_t>(converted.scale_ms.size()));
    assert(std::abs(seen.back().media_seconds - converted.media_seconds) < 1e-6);
    assert(seen.back().wall_seconds <= converted.wall_seconds);
    assert(fs::exists(output));

    // Cancellation stops promptly, reports an error and removes the partial file.
    int calls = 0;
    fs::path cancelledOutput = dir / "cancelled.mp4";
    opt.output = cancelledOutput.string();
    bool cancelled = false;
    opt.progress = [&](const visor::Progress&) {
        return ++calls < 4;
    };
    try { (void)visor::run(opt); }
    catch (const std::exception& e) { cancelled = std::string(e.what()) == "Cancelled"; }
    assert(cancelled);
    assert(calls == 4);
    assert(!fs::exists(cancelledOutput));
    opt.output.clear();

    // A second run starts its counters fresh (no carry-over between files).
    calls = 0;
    opt.progress = [&](const visor::Progress& p) {
        if (calls++ == 0) {
            assert(p.frames == 1);
            assert(p.media_seconds > 0 && p.media_seconds < 0.1);
        }
        return true;
    };
    auto again = visor::run(opt);
    assert(again.scale_ms.size() == 24);
    std::cout << "progress tests passed\n";
}
