#include "imgrestore/algorithms.hpp"
#include "build_config.hpp"
#include <algorithm>
#include <stdexcept>

namespace imgrestore {
IterationInfo jacobi_openmp(const FloatImage& original, std::vector<float>& current,
                            std::vector<float>& next, const RunConfig& config) {
#if IMGRESTORE_HAVE_OPENMP
    IterationInfo result;
    for (int iteration = 0; iteration < config.max_iterations; ++iteration) {
        float delta = 0;
#pragma omp parallel for num_threads(config.threads) reduction(max:delta) schedule(static)
        for (int y = 0; y < original.height; ++y)
            for (int x = 0; x < original.width; ++x)
                for (int c = 0; c < original.channels; ++c) {
                    const auto index = (static_cast<size_t>(y) * original.width + x) * original.channels + c;
                    next[index] = updated(original, current, x, y, c, config.lambda);
                    if (config.stop_when_converged)
                        delta = std::max(delta, std::abs(next[index] - current[index]));
                }
        current.swap(next); // La región paralela terminó; ningún hilo lee el buffer anterior.
        ++result.count;
        if (config.stop_when_converged && delta < config.epsilon) {
            result.converged = true;
            break;
        }
    }
    return result;
#else
    (void)original; (void)current; (void)next; (void)config;
    throw std::runtime_error("OpenMP no está compilado");
#endif
}

IterationInfo red_black_openmp(const FloatImage& original, std::vector<float>& current, const RunConfig& config) {
#if IMGRESTORE_HAVE_OPENMP
    IterationInfo result;
    for (int iteration = 0; iteration < config.max_iterations; ++iteration) {
        float delta = 0;
        for (int color = 0; color < 2; ++color) {
            // El final de cada parallel for tiene una barrera implícita: rojos antes de negros.
#pragma omp parallel for num_threads(config.threads) reduction(max:delta) schedule(static)
            for (int y = 0; y < original.height; ++y)
                for (int x = 0; x < original.width; ++x) {
                    if ((x + y) % 2 != color) continue;
                    for (int c = 0; c < original.channels; ++c) {
                        const auto index = (static_cast<size_t>(y) * original.width + x) * original.channels + c;
                        const auto value = updated(original, current, x, y, c, config.lambda);
                        if (config.stop_when_converged)
                            delta = std::max(delta, std::abs(value - current[index]));
                        current[index] = value;
                    }
                }
        }
        ++result.count;
        if (config.stop_when_converged && delta < config.epsilon) {
            result.converged = true;
            break;
        }
    }
    return result;
#else
    (void)original; (void)current; (void)config;
    throw std::runtime_error("OpenMP no está compilado");
#endif
}
}
