#include "../src/adaptive.hpp"
#include <array>
#include <stdexcept>

int main() {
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
