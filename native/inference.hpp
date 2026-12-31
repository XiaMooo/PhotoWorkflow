#pragma once
#include "common.hpp"
#include <onnxruntime/onnxruntime_cxx_api.h>
#include <opencv2/dnn.hpp>
#include <opencv2/geometry/2d.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <set>
using cv::Mat;
using cv::Point2d;
using cv::Size;
using F = vector<float>;
struct Tensor {
  vector<int64_t> dims;
  F data;
};
fs::path root =
    getenv("C1_MODELS") ? fs::path(getenv("C1_MODELS")) : homeDir / "AIModels";
J report;
struct Weight {
  J row;
  fs::path path;
  bool checked = false;
  string error;

  // One invocation handles one request. Hash only requested files, once.
  const string &inspect() {
    if (checked)
      return error;
    checked = true;
    try {
      if (!fs::exists(path))
        error = "Missing model: " + path.string();
      else if (!fs::is_regular_file(path))
        error = "Expected model file: " + path.string();
      else if (sha(path) != row.at("sha256").get<string>())
        error = "Model checksum mismatch: " + path.string();
    } catch (const exception &e) {
      error = "Unable to verify " + path.string() + ": " + e.what();
    }
    return error;
  }
};

map<string, Weight> weights;
void loadManifest() {
  const auto rows = loadJson(homeDir / "manifest.json");
  check(rows.is_array() && !rows.empty(), "Invalid model manifest");
  for (const auto &row : rows) {
    fs::path path = row.at("path").get<string>();
    check(
        weights
            .emplace(path.stem().string(), Weight{row, root / path, false, {}})
            .second,
        "Duplicate model: " + path.string());
  }
}
const string modelHelp =
    "Weights are optional and not bundled. Set C1_MODELS to an authorized "
    "model directory matching PhotoMasks/manifest.json (Capture One "
    "16.7.3.3328 reference). Run photomasks verify to list supported features.";
fs::path weight(const string &key) {
  auto &w = weights.at(key);
  const auto &error = w.inspect();
  if (!error.empty())
    throw runtime_error(error + "\n" + modelHelp);
  report["models"][key] = w.row;
  return w.path;
}
const map<string, Args> dependencies = {
    {"mask:people", {"skinMasking"}},
    {"mask:subject", {"subjectMasking"}},
    {"face", {"faceDetection", "faceMesh"}},
    {"face:parse", {"faceDetection", "faceMesh", "faceParsingFP16"}},
    {"point", {"eSamEncoderPreUInt8", "eSamDecoder"}},
    {"rank", {"similarity"}},
    {"calibrate", {"MatchLookExp", "autoRotation"}}};
string unavailable(const string &feature) {
  string errors;
  for (const auto &key : dependencies.at(feature)) {
    const auto &error = weights.at(key).inspect();
    if (!error.empty())
      errors += (errors.empty() ? "" : "\n") + error;
  }
  return errors;
}
void requireFeature(const string &feature) {
  auto error = unavailable(feature);
  if (!error.empty())
    throw runtime_error(feature + ": " + error + "\n" + modelHelp);
}
int verifyModels(bool strict) {
  J missing = J::array(), invalid = J::object(), available = J::array();
  size_t verified = 0;
  for (auto &[key, w] : weights) {
    const auto &error = w.inspect();
    auto path = w.row.at("path").get<string>();
    if (error.empty())
      ++verified;
    else if (error.starts_with("Missing model:"))
      missing.push_back(path);
    else
      invalid[path] = error;
  }
  for (const auto &[name, keys] : dependencies)
    if (unavailable(name).empty())
      available.push_back(name);
  cout << J{{"root", root},
            {"verified", verified},
            {"total", weights.size()},
            {"missing", missing},
            {"invalid", invalid},
            {"available", available}}
       << endl;
  if (!invalid.empty() || (strict && !missing.empty())) {
    cerr << "Model verification failed. " << modelHelp << endl;
    return 1;
  }
  return 0;
}
J stats(const Tensor &t) {
  auto [lo, hi] = minmax_element(t.data.begin(), t.data.end());
  check(lo != t.data.end() && all_of(t.data.begin(), t.data.end(),
                                     [](float x) { return isfinite(x); }),
        "Invalid tensor");
  return J::array({t.dims, *lo, *hi});
}
struct Model {
  string key;
  Ort::Session session{nullptr};
  Model(string k) : key(k) {
    static Ort::Env env(ORT_LOGGING_LEVEL_ERROR, "photomasks");
    Ort::SessionOptions opts;
    opts.SetIntraOpNumThreads(4);
    session = Ort::Session(env, weight(k).c_str(), opts);
    report["models"][k]["backend"] = {"CPUExecutionProvider"};
  }
  vector<Tensor> predict(map<string, Tensor *> inputs) {
    Ort::AllocatorWithDefaultOptions alloc;
    auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    vector<Ort::Value> v;
    vector<const char *> names, outputs;
    vector<Ort::AllocatedStringPtr> keep;
    J call;
    for (auto &[k, t] : inputs) {
      names.push_back(k.c_str());
      call["inputs"][k] = stats(*t);
      v.push_back(Ort::Value::CreateTensor<float>(
          mem, t->data.data(), t->data.size(), t->dims.data(), t->dims.size()));
    }
    for (size_t i = 0; i < session.GetOutputCount(); i++) {
      keep.push_back(session.GetOutputNameAllocated(i, alloc));
      outputs.push_back(keep.back().get());
    }
    auto start = chrono::steady_clock::now();
    auto ys = session.Run(Ort::RunOptions{nullptr}, names.data(), v.data(),
                          v.size(), outputs.data(), outputs.size());
    call["ms"] =
        chrono::duration<double, milli>(chrono::steady_clock::now() - start)
            .count();
    vector<Tensor> out;
    for (auto &y : ys) {
      auto info = y.GetTensorTypeAndShapeInfo();
      auto p = y.GetTensorData<float>();
      out.push_back({info.GetShape(), F(p, p + info.GetElementCount())});
      call["outputs"].push_back(stats(out.back()));
    }
    report["models"][key]["calls"].push_back(call);
    return out;
  }
  vector<Tensor> operator()(Tensor x) {
    Ort::AllocatorWithDefaultOptions a;
    return predict({{session.GetInputNameAllocated(0, a).get(), &x}});
  }
};
Mat readRGB(fs::path f) {
  Mat im = cv::imread(f, cv::IMREAD_COLOR);
  check(!im.empty(), f.string());
  cv::cvtColor(im, im, cv::COLOR_BGR2RGB);
  return im;
}
void png(fs::path path, Mat m) {
  if (m.channels() == 3) {
    Mat b;
    cv::cvtColor(m, b, cv::COLOR_RGB2BGR);
    m = b;
  }
  check(cv::imwrite(path, m), path.string());
}
J dimensions(Mat m) { return {m.cols, m.rows}; }
J photo(fs::path f, Mat m) {
  return {{"source", fs::canonical(f)},
          {"size", dimensions(m)},
          {"sha256", sha(f)}};
}
void emitMask(J &r, fs::path d, string k, Mat m, bool strict = true) {
  double cov = cv::mean(m)[0] / 255;
  check(!strict || (cov > 0 && cov < 1), "Empty or full mask " + k);
  r["coverage"][k] = cov;
  png(d / (k + ".png"), m);
  Mat white(m.size(), CV_8U, cv::Scalar(255)), a;
  cv::merge(vector<Mat>{white, white, white, m}, a);
  png(d / (k + "-alpha.png"), a);
}
// Scale the bicubic filter support on reduction. Round each pass to match 8-bit
// previews.
enum class Filter { Linear = 1, Cubic = 2, Lanczos = 3 };
Mat resample(Mat src, Size sz, Filter filter = Filter::Cubic) {
  check(src.depth() == CV_8U && sz.width > 0 && sz.height > 0,
        "Expected 8-bit image");
  int support = static_cast<int>(filter);
  for (int pass = 0; pass < 2; pass++) {
    int n = pass ? sz.height : sz.width, c = src.channels(), w = src.cols;
    Mat dst(src.rows, n, src.type());
    double ratio = double(w) / n, scale = max(1., ratio);
    for (int x = 0; x < n; x++) {
      double center = (x + .5) * ratio;
      int l = max(0, int(center - support * scale + .5)),
          r = min(w, int(center + support * scale + .5));
      vector<double> weights;
      double sum = 0;
      for (int i = l; i < r; i++) {
        double t = abs((i + .5 - center) / scale),
               a = t < 1   ? 1 + t * t * (1.5 * t - 2.5)
                   : t < 2 ? 2 + t * (-4 + t * (2.5 - .5 * t))
                           : 0;
        if (filter == Filter::Linear)
          a = max(0., 1 - t);
        if (filter == Filter::Lanczos) {
          auto sinc = [](double u) { return u == 0 ? 1. : sin(u) / u; };
          a = t < 3 ? sinc(CV_PI * t) * sinc(CV_PI * t / 3) : 0;
        }
        weights.push_back(a);
        sum += a;
      }
      vector<int> q;
      for (double a : weights)
        q.push_back(lround(a / sum * (1 << 22)));
      for (int y = 0; y < src.rows; y++) {
        auto s = src.ptr(y);
        auto p = dst.ptr(y) + x * c;
        for (int j = 0; j < c; j++) {
          int v = 1 << 21;
          for (int i = l; i < r; i++)
            v += s[i * c + j] * q[i - l];
          p[j] = cv::saturate_cast<uchar>(v >> 22);
        }
      }
    }
    src.release();
    cv::transpose(dst, src);
  }
  return src;
}
Tensor input(Mat m, bool chw = false, float div = 255, bool batch = true) {
  Mat x;
  m.convertTo(x, CV_32F);
  int h = x.rows, w = x.cols, c = x.channels();
  Tensor t;
  if (chw) {
    t.dims = {c, h, w};
    vector<Mat> planes;
    cv::split(x, planes);
    for (auto &p : planes)
      t.data.insert(t.data.end(), p.ptr<float>(), p.ptr<float>() + w * h);
  } else {
    t.dims = {h, w, c};
    t.data.assign(x.ptr<float>(), x.ptr<float>() + w * h * c);
  }
  if (batch)
    t.dims.insert(t.dims.begin(), 1);
  if (div != 1)
    for (float &a : t.data)
      a /= div;
  return t;
}
