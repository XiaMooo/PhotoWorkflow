#pragma once
#include "stage16.hpp"
#include <cmath>
namespace rc16 {
inline float deviceEncode(float x) {
  return x <= .01947f ? 3.852099895f * x
                      : 1.07500005f * std::sqrt(x) - .07500005f;
}
inline float s4(float x) {
  float a = (x + .07500005f) * .930232525f;
  float l = x <= .07500039f ? .2595986724f * x : a * a;
  return std::max(0.f, 1.15470052f * std::sqrt(l + 1.f / 48) - 1.f / 6);
}
struct Precurve {
  std::array<U, 260> table;
  Precurve() {
    for (int i = 0; i < 260; i++)
      table[i] = U(std::lround(s4(i / 259.f) * 65535));
  }
  P operator()(P x) const { return Curves{{table, table, table}}(x); }
};
// Phase One RGB 1998 -> D50 XYZ -> linear ProPhoto, matrices combined.
inline std::array<float, 3> fromRGB98(P x) {
  auto linear = [](U v) {
    float t = v / 65535.f;
    return std::max(t / 32, std::pow(t, 2.19921875f));
  };
  float r = linear(x[0]), g = linear(x[1]), b = linear(x[2]);
  return {.74015926f * r + .11325207f * g + .14658120f * b,
          .13754457f * r + .83307854f * g + .02937996f * b,
          .02359425f * r + .07375978f * g + .90227684f * b};
}
} // namespace rc16
