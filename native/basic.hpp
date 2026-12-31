#pragma once
#include "inference.hpp"
bool validKey(string s) {
  return !s.empty() && !isdigit((unsigned char)s[0]) &&
         all_of(s.begin(), s.end(),
                [](unsigned char c) { return isalnum(c) || c == '_'; });
}
void pack(fs::path d, Args folders, J info) {
  vector<fs::path> files;
  for (fs::path dir : folders) {
    auto path = dir / "report.json";
    if (!fs::exists(path))
      path = dir / "masks.json";
    auto r = loadJson(path);
    if (!r.contains("source") && r.value("parent", "") == "../report.json")
      r["source"] = loadJson(dir.parent_path() / "report.json").at("source");
    check(!r.contains("error") && !r["coverage"].empty() &&
              r["size"] == info["size"] &&
              fs::canonical(r.at("source").get<string>()) ==
                  info["source"].get<string>() &&
              r.value("sha256", info["sha256"]) == info["sha256"],
          "Invalid report " + path.string());
    for (auto &[k, v] : r["coverage"].items()) {
      check(validKey(k) && !info["coverage"].contains(k),
            "Duplicate or invalid " + k);
      auto g = dir / (k + ".png"), a = dir / (k + "-alpha.png");
      Mat m = cv::imread(g, cv::IMREAD_UNCHANGED),
          al = cv::imread(a, cv::IMREAD_UNCHANGED), channel;
      check(m.type() == CV_8U && al.type() == CV_8UC4 &&
                dimensions(m) == info["size"] && m.size() == al.size(),
            k);
      cv::extractChannel(al, channel, 3);
      double lo, hi;
      cv::minMaxLoc(m, &lo, &hi);
      check(lo < hi && !cv::countNonZero(m != channel), "Invalid mask " + k);
      info["coverage"][k] = cv::mean(m)[0] / 255;
      info["reports"][k] = fs::canonical(path);
      files.insert(files.end(), {g, a});
    }
  }
  fresh(d);
  for (auto f : files)
    fs::copy_file(f, d / f.filename());
  saveJson(d / "masks.json", info);
  cout << info["coverage"] << endl;
}
int basic(Mat im, fs::path d, J info, Args parts, Size sz, double feather,
          string backend) {
  check(feather >= 0 && feather <= 64 &&
            (backend == "ort" || backend == "opencv"),
        "Invalid backend or feather");
  check(sz.width > 0 && sz.height > 0 &&
            abs(double(sz.width) * im.rows / sz.height - im.cols) <= 2,
        "Aspect mismatch");
  info["size"] = {sz.width, sz.height};
  info["feather"] = feather;
  info["backend"] = backend;
  map<string, vector<int>> classes = {
      {"face", {3}}, {"skin", {2, 3}}, {"body", {2}},
      {"hair", {1}}, {"clothes", {4}}, {"person", {1, 2, 3, 4, 5}}};
  auto infer = [&](int n) {
    bool sub = n == 320;
    string k = sub ? "subjectMasking" : "skinMasking";
    auto t = input(resample(im, {n, n}), sub);
    F v;
    if (backend == "ort")
      v = move(Model(k)(move(t))[0].data);
    else {
      auto net = cv::dnn::readNetFromONNX(weight(k).string());
      net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
      vector<int> dims(t.dims.begin(), t.dims.end());
      net.setInput(Mat(4, dims.data(), CV_32F, t.data.data()));
      auto y = net.forward(sub ? "2073" : "Identity");
      check(y.isContinuous() && y.type() == CV_32F, "DNN output");
      v.assign(y.ptr<float>(), y.ptr<float>() + y.total());
    }
    check(v.size() == size_t(n * n * (sub ? 1 : 6)) &&
              all_of(v.begin(), v.end(), [](float f) { return isfinite(f); }),
          k);
    return v;
  };
  Args ready;
  map<string, string> failed;
  for (const auto &k : parts) {
    bool people = classes.contains(k);
    check(people || k == "subject" || k == "background", "Unknown part " + k);
    auto reason = unavailable(people ? "mask:people" : "mask:subject");
    if (reason.empty())
      ready.push_back(k);
    else
      failed[k] = reason;
  }
  if (!failed.empty()) {
    for (auto &[part, reason] : failed)
      cerr << "mask " << part << ": " << reason << endl;
    cerr << modelHelp << endl;
    if (ready.empty())
      return 1;
    info["unavailable"] = failed;
  }
  fresh(d);
  F skin, subject;
  for (auto k : ready) {
    if (info["coverage"].contains(k))
      continue;
    bool sub = !classes.contains(k);
    int n = sub ? 320 : 512;
    if (sub && subject.empty())
      subject = infer(n);
    if (!sub && skin.empty()) {
      skin = infer(n);
      for (size_t i = 0; i < skin.size(); i += 6) {
        auto p = skin.data() + i;
        float high = *max_element(p, p + 6), sum = 0;
        for (int j = 0; j < 6; j++)
          sum += p[j] = exp(p[j] - high);
        for (int j = 0; j < 6; j++)
          p[j] /= sum;
      }
    }
    Mat m(n, n, CV_8U);
    for (int i = 0; i < n * n; i++) {
      float a = 0;
      if (sub)
        a = k == "subject" ? subject[i] : 1 - subject[i];
      else {
        for (int c : classes.at(k))
          a += skin[i * 6 + c];
        a = (a - .12f) / .73f;
      }
      m.data[i] = cv::saturate_cast<uchar>(a * 255);
    }
    if (feather > 0)
      cv::GaussianBlur(m, m, {}, feather, feather, cv::BORDER_REPLICATE);
    double cov = round(cv::mean(m)[0] / 255 * 1e4) / 1e4;
    m = resample(m, sz, Filter::Linear);
    emitMask(info, d, k, m, false);
    info["coverage"][k] = cov;
  }
  saveJson(d / "masks.json", info);
  cout << info << endl;
  return failed.empty() ? 0 : 2;
}
