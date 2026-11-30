#pragma once
#include "imgrestore/config.hpp"
#include "imgrestore/types.hpp"
#include <opencv2/core.hpp>

namespace imgrestore {
struct ImageJob {
    fs::path input, output;
};
struct ImagePlan {
    bool directory_input = false;
    std::vector<ImageJob> jobs;
};
ImagePlan plan_images(const CliOptions& opts);
cv::Mat load_image(const fs::path& path);
FloatImage to_float(const cv::Mat& image);
cv::Mat to_8bit(const FloatImage& image);
void save_image(const fs::path& path, const cv::Mat& image, bool overwrite);
}
