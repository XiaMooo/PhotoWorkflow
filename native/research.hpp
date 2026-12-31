#pragma once
#include "inference.hpp"
void ranking(Mat im, Args others) {
  Model model("similarity");
  auto features = [&](Mat m) {
    return model(input(resample(m, {224, 224}), false, 1))[0].data;
  };
  auto base = features(im);
  auto cosine = [&](Mat m) {
    auto v = features(m);
    double den = cv::norm(base) * cv::norm(v);
    check(den > 0, "Invalid features");
    return clamp(Mat(base).dot(Mat(v)) / den, -1., 1.);
  };
  set<string> seen;
  vector<pair<string, double>> rows;
  for (auto f : others)
    if (seen.insert(f).second)
      rows.emplace_back(f, cosine(readRGB(f)));
  stable_sort(rows.begin(), rows.end(),
              [](auto &a, auto &b) { return a.second > b.second; });
  report["ranking"] = rows;
  Mat mirror;
  cv::flip(im, mirror, 1);
  report["controls"] = {
      {"same", cosine(im)},
      {"mirror", cosine(mirror)},
      {"half",
       cosine(resample(im, {max(1, im.cols / 2), max(1, im.rows / 2)}))},
      {"blank", cosine(Mat(224, 224, CV_8UC3, cv::Scalar::all(128)))}};
}
J evaluate(vector<Mat> x, double scale) {
  Mat target(5, 1, CV_64F);
  for (int i = 0; i < 5; i++)
    target.at<double>(i) = (i - 2) * scale / 2;
  int count = 0, n = x[0].cols;
  J predictions;
  vector<double> errs;
  for (auto &m : x) {
    Mat baseline = m.row(2).clone();
    for (int j = 0; j < 5; j++)
      m.row(j) -= baseline;
  }
  for (auto &held : x) {
    Mat gram = Mat::zeros(n, n, CV_64F), rhs = Mat::zeros(n, 1, CV_64F),
        weights;
    for (auto &m : x)
      if (&m != &held) {
        gram += m.t() * m;
        rhs += m.t() * target;
      }
    gram += Mat::eye(n, n, CV_64F) * (.01 * cv::trace(gram)[0] / n + 1e-10);
    check(cv::solve(gram, rhs, weights, cv::DECOMP_CHOLESKY),
          "Calibration failed");
    Mat pred = held * weights;
    bool monotone = true;
    vector<double> row;
    for (int i = 0; i < 5; i++) {
      double y = pred.at<double>(i);
      if (i)
        monotone &= y > row.back();
      row.push_back(y);
      if (i != 2)
        errs.push_back(abs(y - target.at<double>(i)));
    }
    count += monotone;
    predictions.push_back(row);
  }
  sort(errs.begin(), errs.end());
  double t = .9 * (errs.size() - 1);
  return {{"predictions", predictions},
          {"monotonic", count},
          {"baseline", scale * .75},
          {"mae", cv::mean(errs)[0]},
          {"p90", lerp(errs[floor(t)], errs[ceil(t)], t - floor(t))}};
}
void calibrate(Args a) {
  Model exposure("MatchLookExp"), rotation("autoRotation");
  vector<Mat> ev, rot;
  for (size_t i = 1; i < a.size(); i++) {
    Mat im = readRGB(a[i]), gray;
    cv::cvtColor(im, gray, cv::COLOR_RGB2GRAY);
    gray = resample(gray, {512, 512});
    auto x = input(resample(im, {384, 384}), true);
    for (float &v : x.data)
      v = v <= .04045f ? v / 12.92f : pow((v + .055f) / 1.055f, 2.4f);
    J sample;
    Mat e(5, 3, CV_64F), r(5, 25, CV_64F);
    for (int j = 0; j < 5; j++) {
      float stop = (j - 2) * .5f;
      auto y = x;
      for (float &v : y.data) {
        v = min(1.f, v * exp2(stop));
        v = v <= .0031308f ? v * 12.92f : 1.055f * pow(v, 1 / 2.4f) - .055f;
      }
      Mat b;
      cv::warpAffine(gray, b,
                     cv::getRotationMatrix2D({255.5, 255.5}, 10 * stop, 1),
                     gray.size(), cv::INTER_CUBIC);
      auto row = [&](string key, Mat &m, F v) {
        check(int(v.size()) == m.cols, key);
        copy(v.begin(), v.end(), m.ptr<double>(j));
        sample[key].push_back(v);
      };
      row("exposure", e, exposure(move(y))[0].data);
      row("rotation", r,
          rotation(input(b(cv::Rect(64, 64, 384, 384))))[0].data);
    }
    ev.push_back(e);
    rot.push_back(r);
    report["samples"].push_back(sample);
  }
  report["exposure"] = evaluate(ev, 1);
  report["rotation"] = evaluate(rot, 10);
  for (auto k : {"exposure", "rotation"}) {
    auto s = report.at(k);
    s.erase("predictions");
    cout << k << " " << s << endl;
  }
}
