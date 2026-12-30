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
    // One 16-byte source window produces eight adjacent output samples.
    struct Block {
        uint8_t ad[16], bc[16];
        int16_t outer[16], inner[16];
        int start;
    };
    std::vector<Block> blocks;
    bool accelerated = false;
    int enhance_avx2(const uint8_t* p, const uint8_t* up, const uint8_t* down);
    int horizontal_avx2(uint8_t* tmp) const;
    int vertical_avx2(const Tap&, const uint8_t*, const uint8_t*, const uint8_t*, const uint8_t*, uint8_t*) const;
    int w, h, out_w, out_h;
    std::vector<Tap> xs, ys;
    std::vector<uint8_t> row, intermediate;
public:
    Adaptive(int width, int height, int target_w, int target_h, bool allow_avx2 = true);
    bool uses_avx2() const { return accelerated; }
    void scale(const uint8_t* src, int stride, uint8_t* dst, int pitch);
};
}
