#pragma once
#include "inference.hpp"
void point(Mat im, fs::path d, J pts, int candidate, bool interactive) {
  check(interactive ? (pts.empty() && candidate == -1) : !pts.empty(),
        "Use --interactive or --point X Y LABEL");
  auto emb = Model("eSamEncoderPreUInt8")(
      input(resample(im, {1024, 1024}), false, 1, false));
  Model dec("eSamDecoder");
  auto select = [&](fs::path dir, J &info, J points, int choice) {
    check(points.is_array() && !points.empty() && points.size() <= 6,
          "Expected 1-6 points");
    Tensor xy{{1, 1, 80, 2}, F(160, -1)}, labels{{1, 1, 80}, F(80, -1)},
        size{{2}, {float(im.rows), float(im.cols)}};
    int n = 0;
    bool positive = false;
    for (auto p : points) {
      check(p.is_array() && p.size() == 3 &&
                all_of(p.begin(), p.end(),
                       [](auto a) { return a.is_number_integer(); }),
            "Expected [[x,y,label],...]");
      check(p[0] >= 0 && p[0] < im.cols && p[1] >= 0 && p[1] < im.rows &&
                (p[2] == 0 || p[2] == 1),
            "Invalid point");
      xy.data[2 * n] = p[0];
      xy.data[2 * n + 1] = p[1];
      labels.data[n++] = p[2];
      positive |= p[2] == 1;
    }
    check(positive, "Need positive point");
    auto result = dec.predict({{"point_coords", &xy},
                               {"point_labels", &labels},
                               {"image_embeddings", &emb[0]},
                               {"orig_im_size", &size}});
    auto &logits = result.at(0).data;
    auto &scores = result.at(1).data;
    check(logits.size() == 3 * 65536 && scores.size() == 3, "eSAM shape");
    int best = -1;
    Mat selection;
    for (int i = 0; i < 3; i++) {
      Mat m(256, 256, CV_32F, logits.data() + i * 65536), full;
      png(dir / ("candidate-" + to_string(i) + ".png"), m > 0);
      cv::resize(m, full, im.size());
      bool valid = true;
      for (auto p : points)
        valid &= (full.at<float>(p[1].get<int>(), p[0].get<int>()) > 0) ==
                 (p[2] == 1);
      info["valid"].push_back(valid);
      if (valid && (choice == -1 || choice == i) &&
          (best < 0 || scores[i] > scores[best])) {
        best = i;
        selection = full > 0;
      }
    }
    info["points"] = points;
    info["scores"] = scores;
    info["selected"] = best < 0 ? J(nullptr) : J(best);
    saveJson(dir / "report.json", info);
    check(best >= 0, "Prompt mismatch, refine points");
    emitMask(info, dir, "selection", selection);
    saveJson(dir / "report.json", info);
  };
  if (!interactive)
    return select(d, report, pts, candidate);
  cout << "ready" << endl;
  int i = 0;
  string line;
  while (getline(cin, line)) {
    ostringstream name;
    name << "round-" << setw(3) << setfill('0') << ++i;
    auto sub = d / name.str();
    fresh(sub);
    J info = {{"source", report.at("source")},
              {"size", dimensions(im)},
              {"sha256", report.at("sha256")},
              {"parent", "../report.json"}};
    try {
      select(sub, info, J::parse(line), -1);
      cout << (sub / "selection.png").string() << endl;
    } catch (exception &e) {
      info["error"] = e.what();
      saveJson(sub / "report.json", info);
      cout << "round " << i << ": " << e.what() << endl;
    }
    report["rounds"] = i;
    saveJson(d / "report.json", report);
  }
}
using P = Point2d;
J xy(P p) { return {p.x, p.y}; }
J detect(Mat im) {
  double scale = 640. / max(im.cols, im.rows);
  int w = max(1, cvRound(im.cols * scale)),
      h = max(1, cvRound(im.rows * scale));
  Mat canvas = Mat::zeros(640, 640, CV_8UC3);
  resample(im, {w, h}).copyTo(canvas(cv::Rect(0, 0, w, h)));
  auto y = Model("faceDetection")(input(canvas, true));
  auto &box = y.at(0).data, &conf = y.at(1).data, &pts = y.at(2).data;
  vector<array<int, 3>> anchors;
  vector<int> ids;
  for (int s : {8, 16, 32})
    for (int j = 0; j < 640; j += s)
      for (int i = 0; i < 640; i += s)
        for (int a : {2, 4})
          anchors.push_back({i + s / 2, j + s / 2, a * s * s / 8});
  check(box.size() == anchors.size() * 4 && conf.size() == anchors.size() * 2 &&
            pts.size() == anchors.size() * 10,
        "Detector shape");
  for (int i = 0; i < int(anchors.size()); i++)
    if (conf[2 * i + 1] >= .8)
      ids.push_back(i);
  sort(ids.begin(), ids.end(),
       [&](int a, int b) { return conf[2 * a + 1] > conf[2 * b + 1]; });
  J faces = J::array();
  vector<cv::Rect2d> boxes;
  for (int i : ids) {
    auto [x, y, s] = anchors[i];
    auto b = box.data() + 4 * i;
    P c(x + b[0] * .1 * s, y + b[1] * .1 * s);
    if (c.x <= 0 || c.y <= 0 || c.x >= w || c.y >= h)
      continue;
    P half(s * exp(.2 * b[2]) / 2, s * exp(.2 * b[3]) / 2);
    auto orig = [&](P p) { return P(p.x * im.cols / w, p.y * im.rows / h); };
    cv::Rect2d r(orig(c - half), orig(c + half));
    if (any_of(boxes.begin(), boxes.end(), [&](auto &a) {
          double z = (r & a).area();
          return z > .4 * (r.area() + a.area() - z);
        }))
      continue;
    boxes.push_back(r);
    J points;
    for (int j = 10 * i; j < 10 * i + 10; j += 2)
      points.push_back(
          xy(orig(P(x + pts[j] * .1 * s, y + pts[j + 1] * .1 * s))));
    faces.push_back({{"box", {xy(r.tl()), xy(r.br())}},
                     {"score", conf[i * 2 + 1]},
                     {"points", points}});
  }
  return faces;
}
struct Frame {
  cv::Matx23d m;
  Frame(P c, double side, P axis, int n) {
    check(cv::norm(axis) >= 1, "Degenerate eye axis");
    P v = axis * (side / cv::norm(axis) / n);
    m = {v.x, -v.y, c.x - (v.x - v.y) * n / 2,
         v.y, v.x,  c.y - (v.x + v.y) * n / 2};
  }
  P apply(P p) {
    auto q = m * cv::Vec3d(p.x, p.y, 1);
    return {q[0], q[1]};
  }
  J matrix() {
    return {{m(0, 0), m(0, 1), m(0, 2)}, {m(1, 0), m(1, 1), m(1, 2)}};
  }
  Mat warp(Mat im, Size size, bool back = false) {
    Mat out;
    auto t = m;
    auto p = apply({.5, .5});
    t(0, 2) = p.x - .5;
    t(1, 2) = p.y - .5;
    cv::warpAffine(im, out, t, size,
                   back ? int(cv::INTER_NEAREST)
                        : int(cv::INTER_CUBIC) | int(cv::WARP_INVERSE_MAP));
    return out;
  }
};
void parseFace(Mat im, fs::path d, vector<P> &p, double gap) {
  P center = (p[468] + p[473]) * .325 + (p[61] + p[291]) * .175,
    axis = p[473] - p[468];
  int n = 513;
  Frame frame(center, 2.75 * gap, axis, n);
  Mat a = resample(Frame(center, 2.75 * gap, axis, 2048).warp(im, {2048, 2048}),
                   {n, n});
  cv::GaussianBlur(a, a, {}, .8);
  png(d / "aligned.png", a);
  cv::cvtColor(a, a, cv::COLOR_RGB2BGR);
  a.convertTo(a, CV_32F);
  a -= cv::Scalar(104, 117, 123);
  Model model("faceParsingFP16");
  auto orig = model(input(a, true, 58));
  cv::flip(a, a, 1);
  auto flip = model(input(a, true, 58));
  int order[] = {0, 1, 3, 2, 5, 4, 6, 7, 8, 9, 10, 11, 12, 13};
  Mat labels(n, n, CV_8U), full;
  vector<int> counts(14);
  for (int i = 0; i < n * n; i++) {
    float best = -INFINITY;
    int idx = 0;
    for (int k = 0; k < 14; k++) {
      float v = orig[0].data.at(k * n * n + i) +
                flip[0].data.at(order[k] * n * n + i + n - 1 - 2 * (i % n));
      if (v > best) {
        best = v;
        idx = k;
      }
    }
    labels.data[i] = idx;
    counts[idx]++;
  }
  png(d / "aligned-classes.png", labels * 18);
  full = frame.warp(labels, im.size(), true);
  png(d / "classes.png", full);
  for (string k : {"eyes", "lips"}) {
    Mat ref = cv::imread(d / (k + ".png"), cv::IMREAD_GRAYSCALE),
        pred =
            (full == (k == "eyes" ? 4 : 7)) | (full == (k == "eyes" ? 5 : 9));
    report["parser_mesh_iou"][k] =
        double(cv::countNonZero(pred & ref)) / cv::countNonZero(pred | ref);
  }
  report["parser_counts"] = counts;
  report["parser_to_image"] = frame.matrix();
}
void face(Mat im, fs::path d, int idx, bool parse) {
  auto faces = detect(im);
  report["faces"] = faces;
  report["index"] = idx;
  saveJson(d / "report.json", report);
  check(idx >= 0 && idx < int(faces.size()), "No such face, see report");
  auto f = faces[idx];
  auto pt = [](J j) { return P(j[0], j[1]); };
  P lo = pt(f["box"][0]), hi = pt(f["box"][1]), l = pt(f["points"][0]),
    r = pt(f["points"][1]);
  Frame frame((lo + hi) * .5, max(hi.x - lo.x, hi.y - lo.y) * 1.45, r - l, 256);
  auto ys = Model("faceMesh")(input(frame.warp(im, {256, 256}), true));
  vector<P> p;
  auto &v = ys.at(0).data;
  check(v.size() == 478 * 3, "Mesh shape");
  for (int i = 0; i < 478; i++) {
    p.push_back(frame.apply({v[3 * i], v[3 * i + 1]}));
    report["mesh_xy"].push_back(xy(p.back()));
  }
  double gap = cv::norm(p[468] - p[473]),
         err = max(cv::norm(p[468] - l), cv::norm(p[473] - r)) / max(1., gap);
  report["mesh_to_image"] = frame.matrix();
  report["presence_logit"] = ys.at(1).data.at(0);
  report["aux"] = ys.at(2).data.at(0);
  report["eye_error_fraction"] = err;
  check(report["presence_logit"] >= 0 && gap >= 16 && err <= .2,
        "unreliable mesh");
  map<string, vector<vector<int>>> polys = {
      {"eyes",
       {{33, 7, 163, 144, 145, 153, 154, 155, 133, 173, 157, 158, 159, 160, 161,
         246},
        {362, 382, 381, 380, 374, 373, 390, 249, 263, 466, 388, 387, 386, 385,
         384, 398}}},
      {"lips",
       {{61,  185, 40,  39,  37,  0,  267, 269, 270, 409,
         291, 375, 321, 405, 314, 17, 84,  181, 91,  146},
        {78,  191, 80,  81,  82,  13, 312, 311, 310, 415,
         308, 324, 318, 402, 317, 14, 87,  178, 88,  95}}},
  };
  Mat overlay = im.clone();
  for (auto &[k, contours] : polys) {
    Mat m = Mat::zeros(im.size(), CV_8U);
    int j = 0;
    for (auto &ids : contours) {
      vector<cv::Point> poly;
      for (int i : ids)
        poly.emplace_back(int(p[i].x), int(p[i].y));
      cv::fillPoly(m, vector<vector<cv::Point>>{poly},
                   cv::Scalar(k == "lips" && j ? 0 : 255));
      cv::polylines(overlay, poly, true, cv::Scalar(0, 255, 0),
                    max(1, cvRound(gap / 250)));
      j++;
    }
    emitMask(report, d, k, m);
  }
  png(d / "outline.png", overlay);
  if (parse)
    parseFace(im, d, p, gap);
}
