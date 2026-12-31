#include "common.hpp"
int main(int argc, char **argv) try {
  Args a;
  string dr;
  fs::path job;
  string ev = "0", stage = "lightcraft";
  for (int i = 1; i < argc; i++) {
    string x = argv[i];
    if (x == "--help" || x == "-h") {
      cout << "rawclassic RAW cc|nc --dr 100|200|400 -o NEW_JOB [--ev -10..10] "
              "[--no-lens]\n"
              "  --dr is required. It selects the tables without changing --ev "
              "(default 0).\n";
      return 0;
    }
    if (x == "--dr" || x.starts_with("--dr=")) {
      check(dr.empty(), "Specify --dr only once");
      check(x != "--dr" || i + 1 < argc,
            "Missing --dr value (100, 200 or 400)");
      dr = x == "--dr" ? argv[++i] : x.substr(5);
      check(dr == "100" || dr == "200" || dr == "400",
            "Expected --dr 100, 200 or 400");
    } else if (x == "--no-lens")
      stage = "off";
    else if ((x == "-o" || x == "--output") && i + 1 < argc)
      job = argv[++i];
    else if (x.starts_with("--output="))
      job = x.substr(9);
    else if (x == "--ev" && i + 1 < argc)
      ev = argv[++i];
    else if (x.starts_with("--ev="))
      ev = x.substr(5);
    else
      a.push_back(x);
  }
  check(!dr.empty(), "Required: --dr 100, 200 or 400");
  check(a.size() == 2 && (a[1] == "nc" || a[1] == "cc") && !job.empty() &&
            abs(number(ev)) <= 10,
        "Run rawclassic --help");
  auto raw = fs::canonical(a[0]);
  check(fs::is_regular_file(raw), "Expected RAW file");
  job = fs::absolute(job);
  string style = a[1];
  auto target = job / "source" / raw.filename(),
       dir = job / ("RawClassic-" + style),
       master = job / "masters" /
                (raw.stem().string() + "-RawClassic-" +
                 (style == "cc" ? "CC" : "NC") + ".tif");
  fresh(job);
  fresh(target.parent_path());
  fresh(master.parent_path());
  fs::copy_file(raw, target);
  fs::current_path(homeDir);
  cerr << run({homeDir / "study", target, dir, ev, style, dr});
  Args tags = {
      "-EXIF:Make",         "-EXIF:Model",       "-EXIF:LensModel",
      "-EXIF:LensMake",     "-EXIF:FocalLength", "-EXIF:FNumber",
      "-EXIF:ExposureTime", "-EXIF:ISO",         "-EXIF:DateTimeOriginal"};
  auto exif = [&](Args cmd, fs::path f) {
    cmd.insert(cmd.end(), tags.begin(), tags.end());
    cmd.push_back(f);
    return run(cmd);
  };
  cerr << exif({"exiftool", "-o", master, "-TagsFromFile", target},
               dir / (style + "-s4.tif"));
  auto meta = [&](fs::path f) {
    return J::parse(exif({"exiftool", "-j", "-n"}, f)).at(0);
  };
  auto src = meta(target), m = meta(master);
  for (auto k : {"Make", "Model", "LensModel", "FocalLength", "FNumber"})
    check(src.value(k, J()) == m.value(k, J()), k);
  saveJson(dir / "handoff.json", {{"raw", target},
                                  {"style", style},
                                  {"dr", stoi(dr)},
                                  {"ev", number(ev)},
                                  {"lensCorrection", false},
                                  {"metadata", m}});
  saveJson(job / (master.filename().string() + ".lens.json"),
           {{"stage", stage}, {"sha256", sha(master)}});
  cout << J{{"job", job},         {"source", raw},  {"master", master},
            {"style", style},     {"dr", stoi(dr)}, {"ev", number(ev)},
            {"lens_stage", stage}}
       << endl;
} catch (exception &e) {
  cerr << e.what() << endl;
  return 1;
}
