#include "adaptive.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#ifdef VISOR_AVX2
extern "C" {
#include <libavutil/cpu.h>
}
#endif

namespace visor {
std::vector<Adaptive::Tap> Adaptive::axis(int input, int output) {
    std::vector<Tap> taps;
    taps.reserve(output);
    auto edge = [input](int i) { return std::clamp(i, 0, input-1); };
    for (int i = 0; i < output; ++i) {
        // Pixel centers, replicated borders. Keys cubic (a=-0.75) in Q10.
        double pos = (i + 0.5) * input / output - 0.5;
        int j = int(std::floor(pos));
        double t = pos-j, u = 1-t;
        int a = int(std::round(-768*t*u*u));
        int d = int(std::round(-768*u*t*t));
        int b = int(std::round(1024*(1+t*t*(1.25*t-2.25))));
        taps.push_back({edge(j-1), edge(j), edge(j+1), edge(j+2), a,b,1024-a-b-d,d});
    }
    return taps;
}

Adaptive::Adaptive(int width, int height, int target_w, int target_h, bool allow_avx2)
    : w(width), h(height), out_w(target_w), out_h(target_h),
      xs(axis(w,out_w)), ys(axis(h,out_h)), row(w), intermediate(size_t(h)*out_w) {
#ifdef VISOR_AVX2
    accelerated = allow_avx2 && (av_get_cpu_flags() & AV_CPU_FLAG_AVX2);
    if (!accelerated || w < 16) return;
    for (int x = 0; x+8 <= out_w; x += 8) {
        int start = std::min(xs[x].a, w-16);
        if (xs[x+7].d >= start+16) break;
        auto& block = blocks.emplace_back();
        block.start = start;
        for (int k = 0; k < 8; ++k) {
            const auto& t = xs[x+k];
            block.ad[2*k] = t.a-start;
            block.ad[2*k+1] = t.d-start;
            block.bc[2*k] = t.b-start;
            block.bc[2*k+1] = t.c-start;
            block.outer[2*k] = t.wa;
            block.outer[2*k+1] = t.wd;
            block.inner[2*k] = t.wb;
            block.inner[2*k+1] = t.wc;
        }
    }
#else
    (void)allow_avx2;
#endif
}

// Round to nearest (ties up), then forbid overshoot beyond the two inner taps.
static int interpolate(const auto& t, int a, int b, int c, int d) {
    int value = (a*t.wa + b*t.wb + c*t.wc + d*t.wd + 512) >> 10;
    return std::clamp(value, std::min(b,c), std::max(b,c));
}

void Adaptive::scale(const uint8_t* src, int stride, uint8_t* dst, int pitch) {
    for (int y = 0; y < h; ++y) {
        auto p = src + std::ptrdiff_t(y)*stride;
        auto up = y ? p-stride : p;
        auto down = y+1 < h ? p+stride : p;
        row.front() = p[0];
        row.back() = p[w-1];
        int x = 1;
#ifdef VISOR_AVX2
        if (accelerated) x = enhance_avx2(p, up, down);
#endif
        for (; x < w-1; ++x) {
            int l=p[x-1], r=p[x+1], u=up[x], d=down[x], v=p[x];
            int low = std::min(std::min(l,r), std::min(u,d));
            int high = std::max(std::max(l,r), std::max(u,d));
            // A small noise dead zone, with less gain on high-contrast edges.
            int detail = 4*v-l-r-u-d;
            int cap = std::clamp((128-(high-low))/8, 0, 10);
            int boost = std::clamp(detail/6, -cap, cap);
            row[x] = std::clamp(v+boost, std::min(v,low), std::max(v,high));
        }
        auto tmp = intermediate.data() + size_t(y)*out_w;
        x = 0;
#ifdef VISOR_AVX2
        if (accelerated) x = horizontal_avx2(tmp);
#endif
        for (; x < out_w; ++x) {
            const auto& t = xs[x];
            tmp[x] = interpolate(t, row[t.a], row[t.b], row[t.c], row[t.d]);
        }
    }
    auto line = [&](int y) { return intermediate.data() + size_t(y)*out_w; };
    for (int y = 0; y < out_h; ++y) {
        const auto& t = ys[y];
        auto a=line(t.a), b=line(t.b), c=line(t.c), d=line(t.d);
        auto out = dst + std::ptrdiff_t(y)*pitch;
        int x = 0;
#ifdef VISOR_AVX2
        if (accelerated) x = vertical_avx2(t,a,b,c,d,out);
#endif
        for (; x < out_w; ++x)
            out[x] = interpolate(t, a[x], b[x], c[x], d[x]);
    }
}
}
