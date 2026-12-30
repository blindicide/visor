#include "adaptive.hpp"
#include <immintrin.h>

namespace visor {
namespace {
inline __m128i load(const uint8_t* p) {
    return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
}
inline __m256i weights(const int16_t* p) {
    return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
}
inline __m128i pack(__m256i v) {
    return _mm_packus_epi16(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
}
// Eight pairs per input. Multiply-add into 32 bits to preserve Q10 precision.
inline __m128i cubic(__m128i ad, __m128i bc, __m256i outer, __m256i inner) {
    auto sum = _mm256_add_epi32(_mm256_madd_epi16(_mm256_cvtepu8_epi16(ad), outer),
                                _mm256_madd_epi16(_mm256_cvtepu8_epi16(bc), inner));
    auto rounded = _mm256_srai_epi32(_mm256_add_epi32(sum, _mm256_set1_epi32(512)), 10);
    auto value = _mm_packs_epi32(_mm256_castsi256_si128(rounded), _mm256_extracti128_si256(rounded,1));
    auto b = _mm_and_si128(bc, _mm_set1_epi16(255));
    auto c = _mm_srli_epi16(bc, 8);
    return _mm_min_epi16(_mm_max_epi16(value, _mm_min_epi16(b,c)), _mm_max_epi16(b,c));
}
inline __m256i pair_weights(int a, int b) {
    return _mm256_set1_epi32(int(uint16_t(a) | (uint32_t(uint16_t(b)) << 16)));
}
}

int Adaptive::enhance_avx2(const uint8_t* p, const uint8_t* up, const uint8_t* down) {
    int x = 1;
    for (; x+16 < w; x+=16) {
        auto l = _mm256_cvtepu8_epi16(load(p+x-1));
        auto r = _mm256_cvtepu8_epi16(load(p+x+1));
        auto u = _mm256_cvtepu8_epi16(load(up+x));
        auto d = _mm256_cvtepu8_epi16(load(down+x));
        auto v = _mm256_cvtepu8_epi16(load(p+x));
        auto low = _mm256_min_epi16(_mm256_min_epi16(l,r), _mm256_min_epi16(u,d));
        auto high = _mm256_max_epi16(_mm256_max_epi16(l,r), _mm256_max_epi16(u,d));
        auto sum = _mm256_add_epi16(_mm256_add_epi16(l,r), _mm256_add_epi16(u,d));
        auto detail = _mm256_sub_epi16(_mm256_slli_epi16(v,2), sum);
        auto range = _mm256_sub_epi16(high,low);
        auto cap = _mm256_srli_epi16(_mm256_subs_epu16(_mm256_set1_epi16(128),range),3);
        cap = _mm256_min_epi16(cap, _mm256_set1_epi16(10));
        // floor(abs(detail)/6) exactly for 0..1020; restore sign for truncation toward zero.
        auto magnitude = _mm256_mulhi_epu16(_mm256_abs_epi16(detail), _mm256_set1_epi16(10923));
        auto boost = _mm256_sign_epi16(_mm256_min_epi16(magnitude,cap), detail);
        auto value = _mm256_max_epi16(_mm256_add_epi16(v,boost), _mm256_min_epi16(v,low));
        value = _mm256_min_epi16(value, _mm256_max_epi16(v,high));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(row.data()+x), pack(value));
    }
    return x;
}

int Adaptive::horizontal_avx2(uint8_t* tmp) const {
    int x = 0;
    for (const auto& block : blocks) {
        auto pixels = load(row.data()+block.start);
        auto value = cubic(_mm_shuffle_epi8(pixels,load(block.ad)),
                           _mm_shuffle_epi8(pixels,load(block.bc)),
                           weights(block.outer), weights(block.inner));
        _mm_storel_epi64(reinterpret_cast<__m128i*>(tmp+x), _mm_packus_epi16(value,value));
        x += 8;
    }
    return x;
}

int Adaptive::vertical_avx2(const Tap& t, const uint8_t* a, const uint8_t* b,
                            const uint8_t* c, const uint8_t* d, uint8_t* out) const {
    auto outer = pair_weights(t.wa,t.wd), inner = pair_weights(t.wb,t.wc);
    int x = 0;
    for (; x+16 <= out_w; x+=16) {
        auto va=load(a+x), vb=load(b+x), vc=load(c+x), vd=load(d+x);
        auto lo = cubic(_mm_unpacklo_epi8(va,vd), _mm_unpacklo_epi8(vb,vc), outer, inner);
        auto hi = cubic(_mm_unpackhi_epi8(va,vd), _mm_unpackhi_epi8(vb,vc), outer, inner);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+x), _mm_packus_epi16(lo,hi));
    }
    return x;
}
}
