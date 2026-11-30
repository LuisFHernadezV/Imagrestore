#pragma once
#include <vector>

namespace imgrestore {
struct FloatImage {
    int width = 0, height = 0, channels = 0;
    std::vector<float> pixels; // Intercalados: (y * width + x) * channels + c.
};
struct RunResult {
    FloatImage image;
    int iterations_executed = 0;
    bool converged = false;
};
}
