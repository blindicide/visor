#include "../src/adaptive.hpp"
#include <array>
#include <stdexcept>
#include <random>

static void compare(int w, int h, int width, int height) {
    std::mt19937 rng(173);
    int stride = w+3, pitch = width+5;
    std::vector<uint8_t> src(stride*h), expected(pitch*height, 123), actual(expected);
    visor::Adaptive reference(w,h,width,height,false), dispatched(w,h,width,height);
    for (int contrast : {256, 64}) {
        for (auto& pixel : src) pixel = rng()%contrast;
        reference.scale(src.data(),stride,expected.data(),pitch);
        dispatched.scale(src.data(),stride,actual.data(),pitch);
        if (expected != actual) throw std::runtime_error("accelerated output differs from scalar");
    }
}

int main() {
    for (int w=1; w<=67; ++w) compare(w,9,w*3/2+1,17);
    compare(1280,718,1920,1080);
    compare(1280,720,1920,1080);
    visor::Adaptive tiny(1,1,7,3);
    std::array<uint8_t,27> dst{};
    for (uint8_t v : {0, 127, 255}) {
        dst.fill(42);
        tiny.scale(&v, 1, dst.data(), 9);
        for (int i=0; i<27; ++i)
            if (dst[i] != (i%9 < 7 ? v : 42)) throw std::runtime_error("constant or padding");
    }
    visor::Adaptive step(4,2,7,3);
    uint8_t input[] = {16,16,235,235,0, 16,16,235,235,255};
    step.scale(input, 5, dst.data()+18, -9);
    for (int i=0; i<27; ++i) {
        int x = i%9;
        int expected = x<3 ? 16 : x==3 ? 126 : x<7 ? 235 : 42;
        if (dst[i] != expected) throw std::runtime_error("step overshoot or shifted edge");
    }
}
