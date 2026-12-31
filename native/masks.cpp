#include "basic.hpp"
#include "detail.hpp"
#include "editors.hpp"
#include "research.hpp"
const map<string, string> usage = {
    {"mask", "IMAGE NEW_DIR PART... [--backend ort|opencv] [--size W H] "
             "[--feather 1.25] [--root DIR]\n    face skin body hair clothes "
             "person subject background"},
    {"face", "IMAGE NEW_DIR [--index N] [--parse]"},
    {"point", "IMAGE NEW_DIR (--point X Y 1 [--point X Y 0 ...] [--candidate "
              "0|1|2] | --interactive)"},
    {"pack", "IMAGE NEW_DIR MASK_DIR..."},
    {"rank", "IMAGE NEW_DIR --compare PHOTO..."},
    {"calibrate", "NEW_DIR IMAGE IMAGE IMAGE ..."},
    {"import-lc",
     "IMAGE MASK_DIR BACKUP.json PART... [--addr 127.0.0.1:7980] [--brush]"},
    {"import-alpha", "IMAGE REVISION ALPHA.png LABEL"},
    {"import-pc", "IMAGE REVISION MASK_DIR PART..."},
    {"verify", "[--root DIR] [--all]"}};
int main(int argc, char **argv) try {
  signal(SIGPIPE, SIG_IGN);
  cv::setNumThreads(4);
  Args args(argv, argv + argc);
  string cmd = argc > 1 ? argv[1] : "--help";
  if (cmd == "--help" || cmd == "-h") {
    cout << "PhotoMasks C++ | local sRGB previews | ORT "
         << Ort::GetVersionString() << " | OpenCV " << CV_VERSION << endl;
    cout << "Weights are not bundled. C1_MODELS points to an authorized "
            "AIModels directory (Capture One 16.7.3.3328 for Windows).\n";
    cout << "Inference accepts --root DIR. verify checks installed models, "
            "--all requires the full manifest.\n"
            "Exit 2: partial mask or face results. See unavailable in the "
            "output JSON.\n";
    for (auto &[k, v] : usage)
      cout << "photomasks " << k << " " << v << endl;
    return 0;
  }
  check(usage.contains(cmd), "Run photomasks --help");
  string hint = cmd + " " + usage.at(cmd);
  Args a;
  bool strict = false;
  bool parse = false, interactive = false, brush = false, compare = false;
  int idx = 0, candidate = -1;
  J points = J::array();
  string addr = "127.0.0.1:7980", backend = "ort";
  optional<Size> size;
  double feather = 1.25;
  for (int i = 2; i < argc; i++) {
    auto x = args[i];
    auto eq = x.find('=');
    if (x.starts_with("--") && eq != string::npos) {
      auto key = x.substr(0, eq);
      static const set<string> single = {"--backend",   "--root",
                                         "--addr",      "--index",
                                         "--candidate", "--feather"};
      check(single.contains(key), hint);
      args.insert(args.begin() + i + 1, x.substr(eq + 1));
      argc++;
      x = key;
    }
    auto next = [&]() {
      check(++i < argc, hint);
      return args[i];
    };
    if (x == "-h" || x == "--help") {
      cout << hint << endl;
      return 0;
    }
    if (cmd == "verify" && x == "--all")
      strict = true;
    else if (cmd != "pack" && !cmd.starts_with("import-") && x == "--root")
      root = next();
    else if (cmd == "mask" && x == "--size") {
      int w = integer(next());
      size = Size(w, integer(next()));
    } else if (cmd == "mask" && x == "--backend")
      backend = next();
    else if (cmd == "mask" && x == "--feather")
      feather = number(next());
    else if (cmd == "face" && x == "--parse")
      parse = true;
    else if (cmd == "face" && x == "--index")
      idx = integer(next());
    else if (cmd == "point" && x == "--candidate") {
      candidate = integer(next());
      check(candidate >= 0 && candidate <= 2, hint);
    } else if (cmd == "point" && x == "--interactive")
      interactive = true;
    else if (cmd == "point" && x == "--point")
      points.push_back(
          J::array({integer(next()), integer(next()), integer(next())}));
    else if (cmd == "rank" && x == "--compare" && a.size() == 2)
      compare = true;
    else if (cmd == "import-lc" && x == "--addr")
      addr = next();
    else if (cmd == "import-lc" && x == "--brush")
      brush = true;
    else {
      check(!x.starts_with("-"), hint);
      a.push_back(x);
    }
  }
  if (cmd != "pack" && !cmd.starts_with("import-"))
    loadManifest();
  if (cmd == "verify") {
    check(a.empty(), hint);
    return verifyModels(strict);
  }
  report = {{"ort", Ort::GetVersionString()},
            {"providers", Ort::GetAvailableProviders()},
            {"command", args},
            {"models", J::object()}};
  if (cmd == "import-alpha") {
    check(a.size() == 4 && !a[3].empty() &&
              fs::path(a[2]).extension() == ".png",
          hint);
    auto file = fs::canonical(a[0]);
    importPC(file, {}, dimensions(readRGB(file)), {a[3]}, integer(a[1]), a[2]);
    return 0;
  }
  if (cmd.starts_with("import-")) {
    check(a.size() >= 4, hint);
    editor(cmd, a, addr, brush);
    return 0;
  }
  if (cmd == "calibrate") {
    check(a.size() >= 4, hint);
    requireFeature(cmd);
    fresh(a[0]);
    calibrate(a);
    saveJson(fs::path(a[0]) / "report.json", report);
    return 0;
  }
  check((cmd == "face" || cmd == "point") ? a.size() == 2 : a.size() >= 3,
        hint);
  check(cmd != "rank" || compare, hint);
  fs::path d = a[1];
  check(!fs::exists(d), "Choose a new directory");
  Mat im = readRGB(a[0]);
  auto info = photo(a[0], im);
  Args rest(a.begin() + 2, a.end());
  if (cmd == "mask")
    return basic(im, d, info, rest, size.value_or(im.size()), feather, backend);
  else if (cmd == "pack")
    pack(d, rest, info);
  else {
    requireFeature(cmd);
    if (parse) {
      auto reason = unavailable("face:parse");
      if (!reason.empty()) {
        report["unavailable"]["parse"] = reason;
        cerr << "face --parse: " << reason << "\n" << modelHelp << endl;
        parse = false;
      }
    }
    fresh(d);
    report.update(info);
    try {
      if (cmd == "point")
        point(im, d, points, candidate, interactive);
      if (cmd == "face")
        face(im, d, idx, parse);
      if (cmd == "rank")
        ranking(im, rest);
    } catch (exception &e) {
      report["error"] = e.what();
      saveJson(d / "report.json", report);
      throw;
    }
    saveJson(d / "report.json", report);
    if (report.contains("unavailable"))
      return 2;
  }
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
