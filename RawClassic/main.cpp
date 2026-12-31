#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <lcms2.h>
#include <libraw/libraw.h>
#include <memory>
#include <optional>
#include <tiffio.h>
#include <vector>
using namespace std;
using RGB = array<float, 3>;
float unit(float x) { return clamp(x, 0.f, 1.f); }
float smooth(float x) {
  x = unit(x);
  return x * x * (3 - 2 * x);
}
float luminance(RGB c) {
  return .28804f * c[0] + .71187f * c[1] + .00009f * c[2];
}
#include "nc_split.hpp"
// D50 Lab on the neutral rendering. Reduce cyan drift of warm colours only.
float warmGuard(RGB base, RGB styled) {
  auto f = [](float x) {
    return x > .00885645f ? cbrtf(x) : 7.787037f * x + 16.f / 116;
  };
  float Y = luminance(base), Ys = luminance(styled);
  float fy = f(Y), L = 116 * fy - 16;
  float a =
      500 * (f((.797675f * base[0] + .135192f * base[1] + .031353f * base[2]) /
               .96422f) -
             fy);
  float b = 200 * (fy - f(base[2]));
  if (a <= 0 || b <= 0)
    return 0;
  float c = sqrtf(a * a + b * b);
  float h = atan2f(b, a) * 57.29578f;
  float w = smooth((h - 5) / 24) * smooth((84 - h) / 27) * smooth((c - 2) / 7) *
            smooth((44 - c) / 20) * smooth((L - 10) / 23) *
            smooth((90 - L) / 25);
  if (w <= 0)
    return 0;
  // Compare red minus green at matched luminance. Keep intentional warm shifts.
  float loss = (base[0] - base[1]) * Ys / Y - (styled[0] - styled[1]);
  return w * smooth(loss / (.095f * Ys + .002f));
}
#include "stages/decoded.hpp"
#include "stages/stage16.hpp"
RGB firstStage(RGB in, bool nc) {
  auto [r, g, b] = in;
  float y = .288f * r + .712f * g;
  float warm = smooth((r - g) * 12) * smooth((g - b) * 14);
  float sky = smooth((b - r) * 8) * smooth((b - g) * 12);
  float leaf = smooth((g - r) * 12) * smooth((g - b) * 9);
  float fade = 4 * y * (1 - y);
  float sat = nc ? .98f + .08f * warm : .77f + .17f * warm + .06f * sky;
  RGB v = {unit(y + (r - y) * sat - fade * .022f * leaf),
           unit(y + (g - y) * sat + fade * .014f * sky),
           unit(y + (b - y) * sat + fade * (nc ? .037f : .019f) * leaf)};
  return v;
}
RGB curveStage(RGB v, bool nc, float dr) {
  for (int i = 0; i < 3; ++i) {
    float x = v[i], f = x * (1 - x);
    float bias = f * (nc ? .034f : .017f) * (1 - .3f * dr);
    v[i] = unit(x +
                f * ((nc ? .80f : .41f) * (2 * x - 1) - .065f +
                     dr * (.21f - .67f * smooth((x - .32f) / .52f))) +
                (1 - i) * bias * (2 * x - 1));
  }
  return v;
}
RGB lastStage(RGB v, bool nc, float dr) {
  auto [r, g, b] = v;
  float y, warm, sky;
  y = .288f * r + .712f * g;
  warm = smooth((r - g) * 12) * smooth((g - b) * 14);
  sky = smooth((b - r) * 8) * smooth((b - g) * 12);
  float shade = 1 - smooth((y - .18f) / .45f),
        light = smooth((y - .42f) / .44f);
  float k = 4 * y * (1 - y) * (1 - .25f * dr), a = nc ? .047f : .020f;
  v = {unit(r + k * (a * (.64f * light - shade) + .014f * warm - .014f * sky)),
       unit(g + k * (a * .24f * shade - .006f * warm)),
       unit(b + k * (a * (.46f * shade - .61f * light) + .008f * sky))};
  return v;
}
RGB style(RGB rgb, bool nc, float dr, float strength) {
  auto v = lastStage(
      curveStage(firstStage({sqrtf(rgb[0]), sqrtf(rgb[1]), sqrtf(rgb[2])}, nc),
                 nc, dr),
      nc, dr);
  for (int i = 0; i < 3; i++)
    rgb[i] += strength * (v[i] * v[i] - rgb[i]);
  return rgb;
}
// Our own style functions and encoding. Neither the grids nor the colour
// coordinates below are assumed to be the vendor's.
struct Sampled {
  static constexpr unsigned n = 32;
  vector<uint16_t> first, last;
  array<array<uint16_t, 1025>, 3> curves;
  static uint16_t code(float x) { return uint16_t(unit(x) * 65535 + .5f); }
  Sampled(bool nc, float dr) {
    for (unsigned r = 0; r <= n; r++)
      for (unsigned g = 0; g <= n; g++)
        for (unsigned b = 0; b <= n; b++) {
          RGB x = {float(r) / n, float(g) / n, float(b) / n};
          for (float v : firstStage(x, nc))
            first.push_back(code(v));
          for (float v : lastStage(x, nc, dr))
            last.push_back(code(v));
        }
    for (int i = 0; i <= 1024; i++) {
      float x = i / 1024.f;
      auto y = curveStage({x, x, x}, nc, dr);
      for (int c = 0; c < 3; c++)
        curves[c][i] = code(y[c]);
    }
  }
  rc16::Pipeline view() const {
    return {{n, first}, {{curves[0], curves[1], curves[2]}}, {n, last}};
  }
  static RGB apply(const rc16::Pipeline &pipe, RGB x) {
    auto t = pipe({code(sqrtf(x[0])), code(sqrtf(x[1])), code(sqrtf(x[2]))});
    for (int c = 0; c < 3; c++) {
      float v = t[c] / 65535.f;
      x[c] = v * v;
    }
    return x;
  }
};
void require(bool ok, const string &message) {
  if (!ok)
    throw runtime_error(message);
}
vector<unsigned char> profile() {
  cmsCIExyY white = {.3457, .3585, 1};
  cmsCIExyYTRIPLE prim = {
      {.7347, .2653, 1}, {.1596, .8404, 1}, {.0366, .0001, 1}};
  auto gamma = cmsBuildGamma(nullptr, 1.8);
  cmsToneCurve *curves[] = {gamma, gamma, gamma};
  auto p = cmsCreateRGBProfile(&white, &prim, curves);
  require(p, "ICC creation");
  cmsFreeToneCurve(gamma);
  auto desc = cmsMLUalloc(nullptr, 1);
  cmsMLUsetASCII(desc, "en", "US", "RawClassic ProPhoto RGB gamma 1.8");
  cmsWriteTag(p, cmsSigProfileDescriptionTag, desc);
  cmsMLUfree(desc);
  cmsUInt32Number n = 0;
  require(cmsSaveProfileToMem(p, nullptr, &n), "ICC size");
  vector<unsigned char> data(n);
  require(cmsSaveProfileToMem(p, data.data(), &n), "ICC write");
  cmsCloseProfile(p);
  return data;
}
void save(const string &path, int w, int h, vector<uint16_t> &data) {
  unique_ptr<TIFF, decltype(&TIFFClose)> t(TIFFOpen(path.c_str(), "w"),
                                           TIFFClose);
  require(bool(t), path);
  auto icc = profile();
  TIFFSetField(t.get(), TIFFTAG_IMAGEWIDTH, w);
  TIFFSetField(t.get(), TIFFTAG_IMAGELENGTH, h);
  TIFFSetField(t.get(), TIFFTAG_SAMPLESPERPIXEL, 3);
  TIFFSetField(t.get(), TIFFTAG_BITSPERSAMPLE, 16);
  TIFFSetField(t.get(), TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
  TIFFSetField(t.get(), TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
  TIFFSetField(t.get(), TIFFTAG_ROWSPERSTRIP, 32);
  require(TIFFSetField(t.get(), TIFFTAG_ICCPROFILE, unsigned(icc.size()),
                       icc.data()),
          "ICC tag");
  for (int j = 0; j < h; j++)
    require(TIFFWriteScanline(t.get(), data.data() + size_t(j) * w * 3, j) >= 0,
            path);
  require(TIFFFlush(t.get()), "TIFF flush");
}
float number(string s, float lo, float hi) {
  size_t n;
  float x = stof(s, &n);
  require(n == s.size() && x >= lo && x <= hi, "invalid number " + s);
  return x;
}
int main(int argc, char **argv) try {
  // Keep the original path intact for comparisons. Match the neutral
  // response at the previous automatic exposure key across encodings.
  bool encodedOut = argc >= 3 && string(argv[argc - 2]) == "--decoded-out18";
  bool encodedBoth = argc >= 3 && string(argv[argc - 2]) == "--decoded-io18";
  filesystem::path tableDir;
  bool decoded = encodedOut || encodedBoth ||
                 (argc >= 3 && string(argv[argc - 2]) == "--decoded");
  if (decoded) {
    tableDir = argv[argc - 1];
    argc -= 2;
    require(argc >= 3 && argc <= 5 && !tableDir.empty(),
            "--decoded needs RAW OUT [auto|EV] [100|200|400] --decoded DIR");
  }
  bool strict = !decoded && argc > 1 && string(argv[argc - 1]) == "--stages16";
  if (strict) {
    --argc;
    require(argc <= 5,
            "--stages16 accepts only RAW OUT [auto|EV] [100|200|400]");
  }
  float guard = 0.f;
  float split = 0.f;
  if (!decoded && argc >= 3 && string(argv[argc - 2]) == "--nc-split") {
    split = number(argv[argc - 1], 0, 1);
    argc -= 2;
    require(argc <= 6, "--nc-split runs without a mask or warm guard");
  }
  if (!decoded && argc >= 3 && string(argv[argc - 2]) == "--warm-guard") {
    guard = number(argv[argc - 1], 0, 1);
    argc -= 2;
  }
  require(argc >= 3 && argc <= 8,
          "rawclassic INPUT.ARW NEW_DIR [auto|EV] [100|200|400] [strength "
          "0..1] [skin.pgm] [protection 0..1] [--warm-guard 0..1] OR "
          "--nc-split 0..1 OR --stages16 OR "
          "--decoded|--decoded-out18|--decoded-io18 DIR");
  string ev = argc > 3 ? argv[3] : "auto", dr = argc > 4 ? argv[4] : "100";
  require(dr == "100" || dr == "200" || dr == "400", "invalid DR");
  std::optional<rc16::Decoded> chrome, negative;
  if (decoded) {
    chrome.emplace(tableDir, false, dr);
    negative.emplace(tableDir, true, dr);
    cout << "XT3 CC/CN: "
         << (encodedOut    ? "output gamma 1.8"
             : encodedBoth ? "input and output gamma 1.8"
                           : "linear")
         << ", ST1 -> ST2 "
            "-> ST3"
         << endl;
  }
  float range = dr == "100" ? 0 : dr == "200" ? .5f : 1.f;
  float mix = argc > 5 ? number(argv[5], 0, 1) : 1;
  float gain = ev == "auto" ? 1 : exp2f(number(ev, -10, 10));
  filesystem::path dir = argv[2];
  require(!filesystem::exists(dir), "use a new output directory");
  LibRaw decoder;
  auto &p = decoder.imgdata.params;
  p.use_camera_wb = 1;
  p.no_auto_bright = 1;
  p.output_color = 4;
  p.output_bps = 16;
  p.gamm[0] = p.gamm[1] = 1;
  p.user_qual = 3;
  auto check = [](int status) {
    if (status)
      throw runtime_error(libraw_strerror(status));
  };
  check(decoder.open_file(argv[1]));
  check(decoder.unpack());
  check(decoder.dcraw_process());
  int err = 0;
  unique_ptr<libraw_processed_image_t, decltype(&LibRaw::dcraw_clear_mem)> im(
      decoder.dcraw_make_mem_image(&err), LibRaw::dcraw_clear_mem);
  check(err);
  require(im && im->type == LIBRAW_IMAGE_BITMAP && im->colors == 3 &&
              im->bits == 16,
          "expected RGB16");
  int w = im->width, h = im->height;
  long n = long(w) * h;
  auto raw = reinterpret_cast<const uint16_t *>(im->data);
  vector<unsigned char> mask;
  float protect = argc > 7 ? number(argv[7], 0, 1) : .75f;
  if (argc > 6) {
    ifstream in(argv[6], ios::binary);
    string magic;
    int mw, mh, depth;
    require(bool(in >> magic >> mw >> mh >> depth) && magic == "P5" && mw > 0 &&
                mh > 0 && mw <= 16384 && mh <= 16384 && depth == 255 &&
                in.get() == '\n',
            "expected binary PGM8");
    require(abs(double(mw) * h / mh - w) < max(3., double(h) / mh),
            "mask aspect mismatch");
    vector<unsigned char> pixels(long(mw) * mh);
    require(
        bool(in.read(reinterpret_cast<char *>(pixels.data()), pixels.size())),
        "truncated mask");
    mask.resize(n);
    for (long i = 0; i < n; i++)
      mask[i] = pixels[(i / w * mh / h) * mw + i % w * mw / w];
  }
  if (ev == "auto") {
    double sum = 0;
    long count = 0;
    for (long i = 0; i < n; i += 37) {
      sum +=
          log(max(.0001, (.288 * raw[i * 3] + .712 * raw[i * 3 + 1]) / 65535));
      count++;
    }
    gain = clamp(float((decoded ? .10 : .20) / exp(sum / count)), .125f, 64.f);
  }
  cout << decoder.imgdata.idata.model << " " << w << "x" << h << " EV "
       << log2f(gain) << " DR " << dr << " strength " << mix << " guard "
       << guard << " split " << split << " stages16 " << strict << endl;
  auto matchKey = [](const rc16::Pipeline &p) {
    auto y = [&](int x, float gamma) {
      auto v = static_cast<uint16_t>(x);
      auto t = p({v, v, v});
      return luminance({powf(t[0] / 65535.f, gamma),
                        powf(t[1] / 65535.f, gamma),
                        powf(t[2] / 65535.f, gamma)});
    };
    float goal = y(6554, 1);
    int lo = 0, hi = 65535;
    while (lo < hi) {
      int mid = (lo + hi) / 2;
      if (y(mid, 1.8f) < goal)
        lo = mid + 1;
      else
        hi = mid;
    }
    return lo / 65535.f;
  };
  require(filesystem::create_directories(dir), "output directory");
  vector<uint16_t> data(n * 3);
  for (string name : {"neutral", "cc", "nc"}) {
    bool apply = name != "neutral" && mix > 0, nc = name == "nc";
    unique_ptr<Sampled> tables;
    std::optional<rc16::Pipeline> pipe;
    if (decoded && apply)
      pipe = (nc ? negative : chrome)->view();
    if (strict && apply) {
      tables = make_unique<Sampled>(nc, range);
      pipe = tables->view();
    }
    float key = pipe && (encodedOut || encodedBoth) ? matchKey(*pipe) : .1f;
    if (pipe && (encodedOut || encodedBoth))
      cout << name << " input anchor " << key << endl;
#pragma omp parallel for
    for (long i = 0; i < n; i++) {
      RGB rgb;
      for (int c = 0; c < 3; c++) {
        float x = raw[3 * i + c] * (gain / 65535.f);
        if (decoded && apply && (encodedOut || encodedBoth))
          rgb[c] =
              unit(key * (encodedBoth ? powf(x / .1f, 1.f / 1.8f) : x / .1f));
        else
          rgb[c] = decoded && apply ? unit(x) : x / (x + .82f);
      }
      if (decoded && pipe) {
        auto out = (*pipe)({Sampled::code(rgb[0]), Sampled::code(rgb[1]),
                            Sampled::code(rgb[2])});
        for (int c = 0; c < 3; c++)
          rgb[c] = (encodedOut || encodedBoth) ? powf(out[c] / 65535.f, 1.8f)
                                               : out[c] / 65535.f;
      } else if (pipe)
        rgb = Sampled::apply(*pipe, rgb);
      else if (apply) {
        RGB base = rgb;
        rgb = style(base, nc, range, mix);
        if (nc && split > 0) {
          RGB separated = ncSplit(base, style(base, true, range, 1.f), split);
          for (int c = 0; c < 3; c++)
            rgb[c] = base[c] + mix * (separated[c] - base[c]);
        }
        float semantic = mask.empty() ? 0.f : protect * (mask[i] / 255.f);
        float selective = guard > 0 ? guard * warmGuard(base, rgb) : 0.f;
        float k =
            mask.empty() ? selective : semantic * (1.f - guard + selective);
        if (k > 0) {
          float scale = luminance(rgb) / max(luminance(base), 1e-6f);
          // Stay in gamut without clipping individual channels.
          for (int c = 0; c < 3; c++) {
            float delta = base[c] * scale - rgb[c];
            if (delta > 0)
              k = min(k, (1 - rgb[c]) / delta);
          }
          for (int c = 0; c < 3; c++)
            rgb[c] += k * (base[c] * scale - rgb[c]);
        }
      }
      for (int c = 0; c < 3; c++)
        data[3 * i + c] =
            uint16_t(powf(unit(rgb[c]), 1.f / 1.8f) * 65535 + .5f);
    }
    save((dir / (name + ".tif")).string(), w, h, data);
    cout << name << endl;
  }
  auto srgb = cmsCreate_sRGBProfile();
  require(cmsSaveProfileToFile(srgb, (dir / "srgb.icc").c_str()),
          "sRGB profile");
  cmsCloseProfile(srgb);
  return 0;
} catch (const exception &ex) {
  cerr << ex.what() << endl;
  return 1;
}
