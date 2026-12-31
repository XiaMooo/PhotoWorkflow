#include "bridge.hpp"
#include <set>

const set<string> routes = {"lightcraft", "spektralab", "off"};
const set<string> styles = {"frontier", "noritsu", "neutral"};
J exif(fs::path file) {
  return J::parse(
             run({"exiftool", "-j", "-FileType", "-ImageSize", "-BitsPerSample",
                  "-SamplesPerPixel", "-PhotometricInterpretation",
                  "-Compression", "-ICC_Profile:ProfileDescription", "-Make",
                  "-Model", "-LensModel", "-FocalLength", "-FNumber",
                  fs::canonical(file)}))
      .at(0);
}
J opticsIssues(const J &data, string stage) {
  check(routes.contains(stage) && data.is_object() && data.value("ok", true),
        "Check lens stage or develop response");
  const auto &obj = data.contains("result") ? data.at("result") : data;
  const auto &o = obj.contains("optics") ? obj.at("optics") : obj;
  J issues = J::array();
  for (auto &[key, val] : J::object_t{{"lens_profile", stage == "lightcraft"},
                                      {"remove_ca", false},
                                      {"distortion", 0},
                                      {"vignetting", 0},
                                      {"ca_red", 0},
                                      {"ca_blue", 0},
                                      {"defringe_green_amount", 0},
                                      {"defringe_purple_amount", 0}})
    if (!o.contains(key) || o.at(key) != val)
      issues.push_back("Check optics." + key + " (expected " + val.dump() +
                       ")");
  return issues;
}
J inspect(fs::path f, fs::path dev = {}, string stage = {}) {
  J meta = exif(f), issues = J::array();
  auto expect = [&](string key, J options) {
    if (!meta.contains(key) ||
        find(options.begin(), options.end(), meta.at(key)) == options.end())
      issues.push_back("Check " + key);
  };
  expect("FileType", {"TIFF"});
  expect("SamplesPerPixel", {3});
  expect("BitsPerSample", {"16 16 16"});
  expect("PhotometricInterpretation", {"RGB"});
  expect("Compression",
         {"Uncompressed", "LZW", "Adobe Deflate", "Deflate", "PackBits"});
  expect("ProfileDescription",
         {"ProPhoto RGB (ROMM)", "ProPhoto RGB", "ROMM RGB",
          "RawClassic ProPhoto RGB gamma 1.8"});
  if (meta.value("ImageSize", "").empty())
    issues.push_back("Unknown dimensions");
  if (!dev.empty())
    for (auto &issue : opticsIssues(loadJson(dev), stage))
      issues.push_back(issue);
  return {{"metadata", meta},
          {"review", issues},
          {"optics_input", dev},
          {"expected_lens_stage", stage}};
}
void record(fs::path file, const J &data) {
  check(!fs::exists(file), "Existing record: " + file.string());
  saveJson(file, data);
}
void film(Args args) {
  fs::path raw = fs::canonical(args.at(0)), d = raw.parent_path().parent_path(),
           out = d / "SpektraLab";
  check(raw.parent_path().filename() == "source" &&
            fs::is_directory(d / "masters") && !fs::exists(out),
        "Use a fresh JOB/source and JOB/masters");
  bool off = false;
  int strength = 100;
  Args scans;
  for (size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--no-lens")
      off = true;
    else if (args[i] == "--strength")
      strength = integer(args.at(++i));
    else if (args[i] == "--scan") {
      check(i + 1 < args.size() && styles.contains(args[i + 1]),
            "Expected scan style");
      while (i + 1 < args.size() && styles.contains(args[i + 1])) {
        auto style = args[++i];
        if (find(scans.begin(), scans.end(), style) == scans.end())
          scans.push_back(style);
      }
    } else
      throw runtime_error("Unknown option " + args[i]);
  }
  check(strength >= 0 && strength <= 100 && (!scans.empty() || strength == 100),
        "Check --strength");
  Bridge sp({"spektralab-cli", "mcp", "--connect"}, true);
  J path = {{"path", raw}};
  auto current = [&]() {
    auto a = sp("get_active");
    check(a.at("path") == raw.string() && a.at("unsaved") == false &&
              a.at("conflict") == false,
          "Review active image");
    return sp("get_edit", path);
  };
  J e = current(), history = sp("get_history", path),
    info = sp("describe_image", path);
  check(history.at("undo").empty() && history.at("redo").empty(),
        "Use a fresh working copy");
  auto lens = info.at("metadata")["lens_correction"];
  bool enable = !off && lens.is_object() && lens.value("available", false) &&
                lens.contains("profile") && !lens.at("profile").empty() &&
                lens.at("profile") != "";
  auto p = e.at("params");
  check(!p.value("rgbScan", false) &&
            !p.at("digitalIntermediate").get<bool>() &&
            !p.at("scanFilm").get<bool>() && p.at("grainActive") == true &&
            p.at("filmStock") == "kodak_portra_400" &&
            p.at("printStock") == "kodak_supra_endura" &&
            p.at("exposureCompensationEV") == 0,
        "Review film defaults");
  fresh(out);
  record(d / "get_history.json", history);
  record(d / "describe_image.json", info);
  record(d / "create_checkpoint.json",
         sp("create_checkpoint",
            {{"path", raw}, {"label", "Normal development"}}));
  auto guard = [&]() { check(current() == e, "Edit changed"); };
  auto edit = [&](string section, J patch) {
    guard();
    J target = e;
    target.at(section).update(patch);
    sp("edit_image",
       {{"path", raw}, {"patch", {{section, patch}}}, {"preview", true}});
    sleep(4);
    e = current();
    check(e.at("params") == target.at("params") &&
              e.at("decode") == target.at("decode"),
          "Review changed settings");
  };
  if (e.at("decode").at("lensCorrection") != enable) {
    check(enable || off, "Check existing lens match");
    edit("decode", {{"lensCorrection", enable}});
  }
  if (scans.empty())
    scans.push_back("paper");
  for (auto &look : scans) {
    bool scan = look != "paper";
    string name = scan ? look : "film",
           suffix = scan ? "-Scan-" + look + "-" + to_string(strength) : "";
    auto folder = scan ? out / look : out,
         dest =
             d / "masters" /
             (raw.stem().string() + "-SpektraLab-Portra400" + suffix + ".tif");
    auto side = d / (dest.filename().string() + ".lens.json");
    check(!fs::exists(dest) && !fs::exists(side), "Existing master");
    if (scan) {
      fresh(folder);
      J patch = {
          {"rgbScan", true}, {"scanStyle", look}, {"scanStrength", strength}};
      if (p.contains("classicStyle"))
        patch["classicStyle"] = "off";
      edit("params", patch);
    }
    guard();
    sp("preview_image", {{"path", raw}, {"long_edge", 1400}},
       d / (name + "-preview.jpg"));
    guard();
    record(d / (name + "-edit.json"), e);
    auto result = sp("export_image", {{"path", raw},
                                      {"folder", folder},
                                      {"recipe", "TIFF 16-bit — ProPhoto"}});
    guard();
    check(result.at("files").size() == 1, "Expected one export");
    fs::path f = result.at("files").at(0).get<string>();
    check(f.parent_path() == folder && fs::is_regular_file(f) &&
              !fs::is_symlink(f) && inspect(f).at("review").empty(),
          "Check exported TIFF");
    fs::create_hard_link(f, dest);
    fs::remove(f);
    record(side, {{"sha256", sha(dest)},
                  {"stage", off      ? "off"
                            : enable ? "spektralab"
                                     : "lightcraft"}});
    record(d / (name + "-export.json"), {{"master", dest}, {"export", result}});
    cout << dest.string() << endl;
  }
}
void light(fs::path d) {
  map<string, string> jobs;
  string stem;
  set<string> scans;
  for (auto &entry : fs::directory_iterator(d / "masters")) {
    auto f = entry.path();
    if (f.extension() != ".tif")
      continue;
    string name = f.filename(),
           base = name.substr(
               0, min(name.find("-SpektraLab-"), name.find("-RawClassic-")));
    if (stem.empty())
      stem = base;
    check(!stem.empty() && stem == base && base != name && !entry.is_symlink(),
          "Review master names");
    auto side = loadJson(d / (name + ".lens.json"));
    string stage = side.at("stage");
    check(routes.contains(stage) && side.at("sha256") == sha(f) &&
              inspect(f).at("review").empty(),
          "Check handoff " + name);
    jobs[f] = stage;
    for (auto &s : styles)
      if (name.find("-Scan-" + s + "-") != string::npos)
        scans.insert(s);
  }
  check(!jobs.empty() &&
            (jobs.size() <= 2 || (jobs.size() == 3 && scans == styles)),
        "Check comparison group");
  Bridge lc({"lightcraft-cli", "mcp", "--connect", "127.0.0.1:7980"}, true);
  auto selection = [&]() {
    return lc("doc_inspect").at("library").at("selection");
  };
  auto before = selection();
  map<string, J> photos;
  auto query = [&]() {
    auto q = lc("query_photos", {{"filter", {{"text", stem}}}, {"limit", 500}});
    photos.clear();
    for (auto &x : q.at("photos"))
      photos[x.at("path").get<string>()] = x;
  };
  query();
  set<string> added;
  for (auto &[path, stage] : jobs)
    if (!photos.contains(path))
      added.insert(path);
  if (!added.empty()) {
    check(!fs::exists(d / "import.json"), "Review previous import");
    auto r = lc("import", {{"mode", "add"}, {"paths", added}});
    record(d / "import.json", r);
    check(r.at("failed").empty() && r.at("imported").size() == added.size(),
          "Review imports");
    query();
  }
  vector<int> ids;
  for (auto &[path, stage] : jobs) {
    auto &x = photos.at(path);
    int id = x.at("id");
    string key = to_string(id);
    auto dev = d / ("develop-" + key + ".json");
    check(!fs::exists(dev) && !fs::exists(d / ("check-" + key + ".json")),
          "Review existing handoff");
    auto get = [&]() { return lc("get_develop", {{"id", id}}); };
    auto settings = get();
    if (stage == "lightcraft" &&
        settings.at("optics").at("lens_profile") == false) {
      check(added.contains(path) && !x.value("edited", true) &&
                opticsIssues(settings, "off").empty(),
            "Review existing lens edits");
      auto meta = exif(path);
      for (auto k : {"Make", "Model", "LensModel", "FocalLength", "FNumber"})
        check(meta.contains(k) && !meta.at(k).empty() && meta.at(k) != "",
              "Incomplete lens EXIF");
      record(d / ("before-lens-" + key + ".json"), settings);
      lc("select_photos", {{"ids", {id}}, {"active", id}});
      check(selection().at("active") == id && get() == settings,
            "Photo changed");
      lc("set_develop", {{"id", id},
                         {"settings", {{"optics", {{"lens_profile", true}}}}},
                         {"label", "Lens correction"}});
      settings = get();
    }
    record(dev, settings);
    auto report = inspect(path, dev, stage);
    record(d / ("check-" + key + ".json"), report);
    check(report.at("review").empty(), report.at("review").dump());
    ids.push_back(id);
  }
  auto s = selection();
  check(s == before ||
            find(ids.begin(), ids.end(), s.at("active")) != ids.end(),
        "Selection changed");
  if (ids.size() == 3) {
    int i = 0;
    for (auto &[path, stage] : jobs) {
      if (path.find("-Scan-neutral-") != string::npos) {
        ids.erase(ids.begin() + i);
        break;
      }
      ++i;
    }
  }
  lc("select_photos", {{"ids", ids}, {"active", ids.front()}});
  check(selection().at("active") == ids.front(), "Selection changed");
  lc("set_ui", {{"state", {{"view", ids.size() == 2 ? "compare" : "detail"}}}});
  sleep(3);
  auto ui = lc("ui_inspect");
  check(ui.at("selection").get<set<int>>() == set<int>(ids.begin(), ids.end()),
        "Check selection");
  lc("ui_screenshot", {{"format", "jpeg"}, {"maxSize", 1000}}, d / "view.jpg");
  cout << ui.dump() << endl;
}
int main(int argc, char **argv) try {
  signal(SIGPIPE, SIG_IGN);
  Args a(argv + 1, argv + argc);
  string help = "photo-handoff check TIFF [--optics FILE --lens-stage "
                "lightcraft|spektralab|off]\nphoto-handoff film JOB/source/RAW "
                "[--no-lens] [--scan neutral frontier noritsu] [--strength "
                "0..100]\nphoto-handoff light JOB";
  if (a == Args{"--help"}) {
    cout << help << endl;
    return 0;
  }
  check(a.size() >= 2, help);
  if (a[0] == "film")
    film(Args(a.begin() + 1, a.end()));
  else if (a[0] == "light" && a.size() == 2)
    light(fs::canonical(a[1]));
  else {
    check(a[0] == "check" &&
              (a.size() == 2 ||
               (a.size() == 6 && a[2] == "--optics" && a[4] == "--lens-stage")),
          help);
    auto r = a.size() == 2 ? inspect(a[1]) : inspect(a[1], a[3], a[5]);
    cout << r.dump() << endl;
    return !r.at("review").empty();
  }
} catch (const exception &e) {
  cerr << e.what() << endl;
  return 2;
}
