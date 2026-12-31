// Fixed faceMesh input from the local Python reference run.
#include <fstream>
#include <iostream>
#include <opencv2/core/ocl.hpp>
#include <opencv2/dnn.hpp>
int main(int argc, char **argv) try {
  if (argc != 3)
    return 2;
  std::cout << CV_VERSION << " OpenCL " << cv::ocl::useOpenCL() << " "
            << cv::ocl::Device::getDefault().name() << std::endl;
  int shape[] = {1, 3, 256, 256};
  cv::Mat input(4, shape, CV_32F);
  if (!std::ifstream(argv[2], std::ios::binary)
           .read((char *)input.data, input.total() * 4))
    return 3;
  cv::setNumThreads(4);
  for (auto t : {cv::dnn::DNN_TARGET_CPU, cv::dnn::DNN_TARGET_OPENCL})
    try {
      auto net = cv::dnn::readNetFromONNX(argv[1]);
      net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
      net.setPreferableTarget(t);
      for (int i = 0; i < 5; i++) {
        cv::TickMeter timer;
        timer.start();
        net.setInput(input);
        cv::Mat out = net.forward();
        cv::ocl::finish();
        timer.stop();
        std::cout << "requested_target=" << t << " ms=" << timer.getTimeMilli()
                  << " " << out.reshape(1, 1).colRange(0, 3) << std::endl;
      }
    } catch (const cv::Exception &e) {
      std::cerr << e.what();
      return 1;
    }
} catch (const cv::Exception &e) {
  std::cerr << e.what();
  return 1;
}
