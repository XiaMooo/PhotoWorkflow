#include <cstdio>
#include <cstring>
#include <memory>
#include <opencv2/dnn.hpp>
#include <stdexcept>
struct Model {
  cv::dnn::Net net;
};
thread_local std::string error;
extern "C" const char *pm_error() { return error.c_str(); }
extern "C" Model *pm_open(const char *path) try {
  cv::setNumThreads(4);
  auto m = std::make_unique<Model>();
  m->net = cv::dnn::readNetFromONNX(path);
  m->net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);

  return m.release();
} catch (const std::exception &e) {
  error = e.what();
  return nullptr;
}
extern "C" void pm_close(Model *m) { delete m; }
extern "C" int pm_run(Model *m, int n, const int *shape, float *input,
                      const char *output, float *data, size_t count) try {
  m->net.setInput(cv::Mat(n, shape, CV_32F, input));
  auto y = m->net.forward(output);
  if (!y.isContinuous() || y.type() != CV_32F || y.total() != count)
    throw std::runtime_error("DNN tensor mismatch");
  std::memcpy(data, y.data, count * sizeof(float));
  return 0;
} catch (const std::exception &e) {
  error = e.what();
  return -1;
}
