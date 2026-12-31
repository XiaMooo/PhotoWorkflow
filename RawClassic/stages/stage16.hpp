#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
namespace rc16 {
using U = uint16_t;
using P = std::array<U, 3>;
using I = std::array<unsigned, 3>;
struct Axis {
  unsigned lo, hi, f;
  Axis(U x, unsigned n) {
    unsigned p = unsigned(x) * n;
    unsigned t = p + ((p + 0x8020u) >> 16);
    lo = t >> 16;
    hi = std::min(lo + 1, n);
    f = t & 65535;
  }
};
struct Volume {
  unsigned n;
  std::span<const U> data;
  Volume(unsigned intervals, std::span<const U> values)
      : n(intervals), data(values) {
    if (!n || n > 129 || values.size() != 3 * (n + 1) * (n + 1) * (n + 1))
      throw std::invalid_argument("invalid cubic LUT");
  }
  P operator()(P x) const {
    Axis a[] = {Axis(x[0], n), Axis(x[1], n), Axis(x[2], n)};
    I order = {0, 1, 2};
    std::sort(order.begin(), order.end(),
              [&](unsigned i, unsigned j) { return a[i].f > a[j].f; });
    I stride = {3 * (n + 1) * (n + 1), 3 * (n + 1), 3};
    unsigned at =
        a[0].lo * stride[0] + a[1].lo * stride[1] + a[2].lo * stride[2];
    unsigned remaining = 65536;
    I sum = {32767, 32767, 32767};
    for (auto k : order) {
      unsigned w = remaining - a[k].f;
      for (int c = 0; c < 3; c++)
        sum[c] += w * data[at + c];
      at += (a[k].hi - a[k].lo) * stride[k];
      remaining = a[k].f;
    }
    P out{};
    for (int c = 0; c < 3; c++)
      out[c] = (sum[c] + remaining * data[at + c]) >> 16;
    return out;
  }
};
struct Curves {
  std::array<std::span<const U>, 3> rows;
  P operator()(P x) const {
    for (int c = 0; c < 3; c++) {
      auto row = rows[c];
      if (row.size() < 2 || row.size() > 65536)
        throw std::invalid_argument("invalid curve");
      Axis t(x[c], row.size() - 1);
      x[c] = ((65536 - t.f) * row[t.lo] + t.f * row[t.hi] + 32767u) >> 16;
    }
    return x;
  }
};
struct Pipeline {
  Volume first;
  Curves curves;
  Volume last;
  P operator()(P x) const { return last(curves(first(x))); }
};
} // namespace rc16
