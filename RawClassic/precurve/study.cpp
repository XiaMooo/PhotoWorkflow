#define main rawclassic_cli
#include "../main.cpp"
#undef main
#include "../stages/s4.hpp"
int main(int argc, char **argv) try {
  require(argc == 5 || (argc == 6 &&
                        (string(argv[4]) == "nc" || string(argv[4]) == "cc")),
          "study INPUT.ARW NEW_OUT EV [nc|cc] DR (run in RawClassic)");
  const string dr = argv[argc - 1];
  require(dr == "100" || dr == "200" || dr == "400",
          "DR must be 100, 200 or 400");
  float gain = exp2f(number(argv[3], -10, 10));
  filesystem::path dir = argv[2];
  require(!filesystem::exists(dir), "use a new output directory");
  LibRaw decoder;
  auto &p = decoder.imgdata.params;
  p.use_camera_wb = 1;
  p.no_auto_bright = 1;
  p.output_color = 0;
  p.output_bps = 16;
  p.gamm[0] = p.gamm[1] = 1;
  p.user_qual = 3;
  auto check = [](int n) {
    if (n)
      throw runtime_error(libraw_strerror(n));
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
          "expected 3-channel 16-bit device RGB");
  int w = im->width, h = im->height;
  long n = long(w) * h;
  auto raw = reinterpret_cast<const uint16_t *>(im->data);
  require(filesystem::create_directories(dir), "output directory");
  vector<uint16_t> data(n * 3);
  rc16::Precurve pre;
  for (bool nc : {true, false}) {
    if (argc == 6 && nc != (string(argv[4]) == "nc"))
      continue;
    rc16::Decoded tables("stages/decoded", nc, dr);
    auto pipe = tables.view();
    for (bool enabled : {false, true}) {
      if (argc == 6 && !enabled)
        continue;
#pragma omp parallel for
      for (long i = 0; i < n; i++) {
        rc16::P x;
        for (int c = 0; c < 3; c++)
          x[c] = Sampled::code(
              rc16::deviceEncode(unit(raw[i * 3 + c] * (gain / 65535.f))));
        RGB result = rc16::fromRGB98(pipe(enabled ? pre(x) : x));
        for (int c = 0; c < 3; c++)
          data[3 * i + c] = Sampled::code(powf(unit(result[c]), 1.f / 1.8f));
      }
      string name = string(nc ? "nc" : "cc") + (enabled ? "-s4" : "-bypass");
      save((dir / (name + ".tif")).string(), w, h, data);
      cout << name << " DR" << dr << " " << w << "x" << h << endl;
    }
  }
  auto srgb = cmsCreate_sRGBProfile();
  require(cmsSaveProfileToFile(srgb, (dir / "srgb.icc").c_str()), "profile");
  cmsCloseProfile(srgb);
  return 0;
} catch (const exception &e) {
  cerr << e.what() << endl;
  return 1;
}
