#pragma once
#include "imgrestore/config.hpp"
#include "imgrestore/types.hpp"
#include <cmath>
#include <stdexcept>

namespace imgrestore {
inline void validate_image(const FloatImage& image) {
    if (image.width < 1 || image.height < 1 || (image.channels != 1 && image.channels != 3) ||
        image.pixels.size() != static_cast<size_t>(image.width) * image.height * image.channels)
        throw std::invalid_argument("imagen float inválida");
}
inline void validate_run(const RunConfig& config) {
    if (!std::isfinite(config.lambda) || config.lambda < 0 ||
        !std::isfinite(config.epsilon) || config.epsilon <= 0 ||
        config.max_iterations < 0 || config.neighborhood != 4 ||
        config.threads < 0 || (config.backend == ExecutionBackend::OpenMP && config.threads == 0) ||
        config.cuda_block_x <= 0 || config.cuda_block_y <= 0)
        throw std::invalid_argument("parámetros numéricos inválidos");
}
// Única definición del stencil para todos los backends CPU. CUDA replica literalmente
// esta ecuación y se compara con CPU en las pruebas de plataforma.
inline float updated(const FloatImage& original, const std::vector<float>& current,
                     int x, int y, int c, float lambda) {
    const int width = original.width, height = original.height, channels = original.channels;
    const size_t pos = (static_cast<size_t>(y) * width + x) * channels + c;
    float sum = 0.0f;
    int neighbors = 0;
    if (y > 0) { sum += current[pos - static_cast<size_t>(width) * channels]; ++neighbors; }
    if (y + 1 < height) { sum += current[pos + static_cast<size_t>(width) * channels]; ++neighbors; }
    if (x > 0) { sum += current[pos - channels]; ++neighbors; }
    if (x + 1 < width) { sum += current[pos + channels]; ++neighbors; }
    return (original.pixels[pos] + lambda * sum) / (1.0f + lambda * neighbors);
}
struct IterationInfo { int count = 0; bool converged = false; };
IterationInfo jacobi_cpu(const FloatImage& original, std::vector<float>& current,
                         std::vector<float>& next, const RunConfig& config);
IterationInfo gauss_seidel_cpu(const FloatImage& original, std::vector<float>& current, const RunConfig& config);
IterationInfo red_black_cpu(const FloatImage& original, std::vector<float>& current, const RunConfig& config);
IterationInfo jacobi_openmp(const FloatImage& original, std::vector<float>& current,
                            std::vector<float>& next, const RunConfig& config);
IterationInfo red_black_openmp(const FloatImage& original, std::vector<float>& current, const RunConfig& config);
}
