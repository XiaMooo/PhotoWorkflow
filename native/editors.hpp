#pragma once
#include "basic.hpp"
#include <zlib.h>
struct Bridge {
  Child child;
  string buffer;
  int id = 0;
  J rpc(string method, J params) {
    child.send(J{{"jsonrpc", "2.0"},
                 {"method", method},
                 {"id", ++id},
                 {"params", params}}
                   .dump() +
               "\n");
    alarm(300);
    for (;;) {
      size_t end = buffer.find('\n');
      while (end == string::npos) {
        char block[65536];
        auto n = read(child.out, block, sizeof block);
        if (n < 0 && errno == EINTR)
          continue;
        check(n > 0, "MCP disconnected");
        auto start = buffer.size();
        buffer.append(block, n);
        end = buffer.find('\n', start);
      }
      J r = J::parse(buffer.substr(0, end));
      buffer.erase(0, end + 1);
      if (r["id"] != id)
        continue;
      alarm(0);
      if (r.contains("error"))
        throw runtime_error(r["error"].dump().substr(0, 600));
      return r.at("result");
    }
  }
  Bridge(Args cmd, bool lc) : child(cmd) {
    rpc("initialize",
        {{"protocolVersion", lc ? "2025-06-18" : "2025-03-26"},
         {"capabilities", J::object()},
         {"clientInfo", {{"name", "PhotoMasks"}, {"version", "2"}}}});
    child.send(
        J{{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}.dump() +
        "\n");
    if (lc)
      rpc("tools/list", J::object());
  }
  J operator()(string tool, J args = J::object()) {
    auto r = rpc("tools/call", {{"name", tool}, {"arguments", args}});
    if (r.value("isError", false))
      throw runtime_error(r.dump().substr(0, 600));
    for (auto &item : r.at("content"))
      if (item.at("type") == "text") {
        string text = item.at("text");
        J x = J::parse(text, nullptr, false);
        if (x.is_discarded())
          return text;
        if (x.is_object() && ((x.contains("error") && x["error"] != false &&
                               !x["error"].empty()) ||
                              x.value("ok", true) == false ||
                              (x.contains("refused") && x["refused"] != false &&
                               !x["refused"].empty())))
          throw runtime_error(text.substr(0, 600));
        return x;
      }
    return J::object();
  }
};
void nonconstant(Mat m) {
  double lo, hi;
  cv::minMaxLoc(m, &lo, &hi);
  check(lo < hi, "Constant mask");
}
J shapeFor(fs::path path, J size, bool brush) {
  Mat m = cv::imread(path, cv::IMREAD_UNCHANGED);
  check(!m.empty() && m.type() == CV_8U && dimensions(m) == size,
        "Mask dimensions or format");
  int dim = max(m.cols, m.rows);
  string key = path.stem();
  if (brush) {
    int grid = (key == "eyes" || key == "lips") ? min(1536, dim) : 320;
    int w = max(1, cvRound(double(grid) * m.cols / dim)),
        h = max(1, cvRound(double(grid) * m.rows / dim));
    m = resample(m, {w, h}, Filter::Lanczos);
    m = m >= 128;
    nonconstant(m);
    J strokes = J::array();
    for (int y = 0; y < h; y++) {
      auto row = m.ptr(y);
      int x = 0;
      while (x < w) {
        if (!row[x]) {
          x++;
          continue;
        }
        int l = x;
        while (x < w && row[x])
          x++;
        auto pt = [&](double X) {
          return J{{"x", X / w}, {"y", (y + .5) / h}};
        };
        strokes.push_back({{"points", {pt(l + .5), pt(x - .5)}},
                           {"size", (grid == 320 ? 1.35 : 1.15) / grid},
                           {"flow", 100.},
                           {"density", 100.},
                           {"feather", 20.},
                           {"erase", false},
                           {"auto_mask", false}});
      }
    }
    return {{"kind", "brush"}, {"strokes", strokes}};
  }
  int side = min(dim, 1024);
  m = resample(m, {side, side}, Filter::Linear);
  nonconstant(m);
  vector<unsigned char> q(m.total());
  for (size_t i = 0; i < q.size(); i++) {
    double p = clamp(m.data[i] / 255., 1e-8, 1 - 1e-8);
    q[i] = clamp(cvRound(8 * log(p / (1 - p))), -127, 127);
  }
  z_stream z{};
  check(deflateInit2(&z, 8, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK,
        "deflate init");
  vector<unsigned char> data(deflateBound(&z, q.size()));
  z.next_in = q.data();
  z.avail_in = q.size();
  z.next_out = data.data();
  z.avail_out = data.size();
  auto rc = deflate(&z, Z_FINISH);
  deflateEnd(&z);
  check(rc == Z_STREAM_END, "deflate");
  string encoded(4 * ((z.total_out + 2) / 3) + 1, 0);
  encoded.resize(
      EVP_EncodeBlock(reinterpret_cast<unsigned char *>(encoded.data()),
                      data.data(), z.total_out));
  return {{"kind", "prompt"},
          {"text", "ONNX " + key},
          {"seg", {{"side", side}, {"data", encoded}}}};
}
void backup(fs::path path, J contents) {
  int fd = open(path.c_str(), O_CREAT | O_WRONLY | O_EXCL, 0600);
  check(fd >= 0, "Need a new backup file");
  string s = contents.dump();
  size_t i = 0;
  while (i < s.size()) {
    auto n = write(fd, s.data() + i, s.size() - i);
    if (n <= 0) {
      close(fd);
      throw runtime_error("Backup failed");
    }
    i += n;
  }
  int rc = fsync(fd);
  check(close(fd) == 0 && rc == 0, "Backup failed");
}
void importLC(fs::path f, fs::path dir, J size, Args keys, string addr,
              bool brush, fs::path dest) {
  Bridge c({"lightcraft-cli", "mcp", "--connect", addr}, true);
  auto active = [&]() {
    auto s = c("doc_inspect").at("library").at("selection");
    J i = s.at("active");
    check(!i.is_null() && s.at("ids") == J::array({i}), "Select one photo");
    return i;
  };
  J id = active();
  auto photos =
      c("query_photos", {{"filter", {{"text", f.stem()}}}, {"limit", 500}})
          .at("photos");
  int count = 0;
  for (auto &p : photos)
    if (p.at("id") == id && p.at("path") == J(f)) {
      check(J::array({p.at("width"), p.at("height")}) == size, "Size mismatch");
      count++;
    }
  check(count == 1, "Photo mismatch");
  auto develop = [&]() { return c("get_develop", {{"id", id}}); };
  J d = develop();
  const auto &crop = d.at("crop");
  auto &g = d.at("geometry");
  auto &optics = d.at("optics");
  J neutral = {{"angle", 0},
               {"rect", {{"x0", 0}, {"y0", 0}, {"x1", 1}, {"y1", 1}}}};
  check(crop.at("flip_h") == false && crop.at("flip_v") == false &&
            crop.at("geometry") == neutral && g.at("scale") == 100 &&
            g.at("upright") == "off" &&
            (g.at("upright_transform").empty() ||
             g.at("upright_transform") == false) &&
            d.at("orientation") == "Normal" &&
            optics.at("lens_profile") == false && optics.at("distortion") == 0,
        "Transformed image needs independent geometry verification");
  for (auto k :
       {"horizontal", "vertical", "rotate", "aspect", "offset_x", "offset_y"})
    check(g.at(k) == 0, "Geometry changed");
  auto old = d.at("masks"), masks = old;
  check(old.is_array() && old.size() + keys.size() <= 62, "Mask count");
  for (auto k : keys) {
    string name = "ONNX " + k;
    int idx = 0;
    for (auto &m : masks) {
      check(m.at("name") != J(name), "Duplicate " + name);
      idx = max(idx, m.at("id").get<int>());
    }
    J shape = shapeFor(dir / (k + ".png"), size, brush);
    J component = {{"invert", false}, {"op", "add"}, {"shape", shape}};
    masks.push_back({{"id", idx + 1},
                     {"name", name},
                     {"visible", true},
                     {"on_photo", true},
                     {"invert", false},
                     {"adjust", {{"exposure", 0.}}},
                     {"components", J::array({component})}});
  }
  backup(dest, {{"id", id}, {"path", f}, {"develop", d}});
  check(active() == id && develop() == d, "Edits changed");
  c("set_develop",
    {{"id", id}, {"settings", {{"masks", masks}}}, {"label", "ONNX masks"}});
  J after = develop(), got = after.at("masks");
  after["masks"] = old;
  check(after == d && got.size() == masks.size() &&
            equal(old.begin(), old.end(), got.begin()),
        "Verify existing state");
  for (size_t i = old.size(); i < masks.size(); i++) {
    auto &actual = got.at(i);
    auto &shape = actual.at("components").at(0).at("shape");
    auto &want = masks[i]["components"][0]["shape"];
    check(actual.at("name") == masks[i]["name"] &&
              actual.at("adjust").at("exposure") == 0 &&
              (brush ? shape.at("strokes").size() == want.at("strokes").size()
                     : shape == want),
          "Mask readback mismatch");
    cout << actual["name"].get<string>() << " " << actual["id"] << " "
         << shape["kind"].get<string>() << " "
         << (brush ? J(shape["strokes"].size()) : shape["seg"]["side"]) << endl;
  }
}
void importPC(fs::path f, fs::path dir, J size, Args keys, int rev) {
  string token;
  if (getenv("PC_TOKEN"))
    token = getenv("PC_TOKEN");
  else {
    check(getenv("XDG_RUNTIME_DIR"), "Need PC_TOKEN");
    token = string(getenv("XDG_RUNTIME_DIR")) + "/photo-masks-pc/token";
  }
  Bridge c({"photocraft-cli", "mcp", "--bridge",
            getenv("PC_PORT") ? getenv("PC_PORT") : "17984",
            "--control-token-file", token},
           false);
  auto session = [&]() { return c("session_list").at("session"); };
  auto active = [&]() {
    auto doc = c("doc_inspect");
    check(doc.at("path") == J(f) && doc.at("revision") == rev,
          "Target changed");
    return doc;
  };
  for (auto key : keys) {
    auto s = session(), doc = active();
    string name = "ONNX " + key;
    check(doc.at("hasSelection") == false && !doc.value("quickMask", false),
          "Existing selection or quick mask");
    for (auto &l : doc.at("layers"))
      check(l.at("name") != J(name), "Duplicate layer");
    auto path = fs::canonical(dir / (key + "-alpha.png"));
    for (auto &item : s.at("documents"))
      check(item.at("path") != J(path), "Mask already open");
    Mat rgba = cv::imread(path, cv::IMREAD_UNCHANGED), alpha;
    check(rgba.type() == CV_8UC4 && dimensions(rgba) == size &&
              size == J::array({doc.at("width"), doc.at("height")}),
          "Expected full canvas RGBA");
    cv::extractChannel(rgba, alpha, 3);
    nonconstant(alpha);
    auto b = cv::boundingRect(alpha);
    c("doc_open", {{"path", path}});
    auto after = session();
    J idx = after.at("active");
    auto unchanged = [&](J state) {
      for (auto &item : state.at("documents"))
        if (item.at("index") == idx && item.at("path") == J(path) &&
            item.at("dirty") == false && item.at("revision") == 1)
          return true;
      return false;
    };
    check(unchanged(after) &&
              after.at("documents").size() == s.at("documents").size() + 1,
          "Unexpected mask document");
    c("doc_select", {{"index", s.at("active")}});
    check(active() == doc && unchanged(session()), "Document changed");
    c("command_run",
      {{"id", "select.loadSelection"},
       {"params", {{"channel", "transparency"}, {"document", idx}}}});
    rev++;
    auto sel = active();
    check(sel.at("hasSelection") == true &&
              sel.at("selectionBounds") ==
                  J::array({b.x, b.y, b.width, b.height}),
          "Selection differs from alpha");
    auto result =
        c("command_run", {{"id", "layer.newAdjustmentLayer.exposure"},
                          {"params", {{"name", name}, {"exposure", 0}}}});
    rev++;
    auto target = active();
    bool found = false;
    for (auto &l : target.at("layers"))
      if (l.at("id") == result.at("layer") && l.at("hasMask") == true &&
          l.at("kind") == "Adjustment")
        found = true;
    check(found, "Layer mask not verified");
    if (unchanged(session()))
      c("doc_close", {{"index", idx}});
    cout << J{{"path", f},
              {"revision", rev},
              {"layer", result.at("layer")},
              {"bounds", sel.at("selectionBounds")}}
         << endl;
  }
}
void editor(string cmd, Args a, string addr, bool brush) {
  bool lc = cmd == "import-lc";
  fs::path f = fs::canonical(a[0]), dir = a[lc ? 1 : 2];
  J r = loadJson(dir / "masks.json");
  check(fs::canonical(r.at("source").get<string>()) == f &&
            (!r.contains("sha256") || r.at("sha256") == J(sha(f))),
        "Source mismatch");
  Args keys;
  for (size_t i = 3; i < a.size(); i++) {
    string k = a[i];
    auto cov = r.at("coverage").at(k);
    check(validKey(k) && cov.is_number() && cov > 0 && cov < 1,
          "Invalid mask " + k);
    if (find(keys.begin(), keys.end(), k) == keys.end())
      keys.push_back(k);
  }
  if (lc)
    importLC(f, dir, r.at("size"), keys, addr, brush, a[2]);
  else
    importPC(f, dir, r.at("size"), keys, integer(a[1]));
}
