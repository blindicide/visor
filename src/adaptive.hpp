#pragma once
#include <cstdint>
#include <vector>

namespace visor {
class Adaptive {
    struct Tap {
        int a, b, c, d;
        int wa, wb, wc, wd;
    };
    static std::vector<Tap> axis(int input, int output);
    int w, h, out_w, out_h;
    std::vector<Tap> xs, ys;
    std::vector<uint8_t> row, intermediate;
public:
    Adaptive(int width, int height, int target_w, int target_h);
    void scale(const uint8_t* src, int stride, uint8_t* dst, int pitch);
};
}
