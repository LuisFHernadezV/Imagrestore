#include "imgrestore/algorithms.hpp"
#include <algorithm>

namespace imgrestore {
IterationInfo gauss_seidel_cpu(const FloatImage& original, std::vector<float>& current,
                               const RunConfig& config) {
    IterationInfo result;
    for (int iteration = 0; iteration < config.max_iterations; ++iteration) {
        float delta = 0;
        // Orden fijo: filas arriba-abajo; columnas izquierda-derecha; canales B,G,R.
        for (int y = 0; y < original.height; ++y)
            for (int x = 0; x < original.width; ++x)
                for (int c = 0; c < original.channels; ++c) {
                    const auto index = (static_cast<size_t>(y) * original.width + x) * original.channels + c;
                    const auto value = updated(original, current, x, y, c, config.lambda);
                    if (config.stop_when_converged)
                        delta = std::max(delta, std::abs(value - current[index]));
                    current[index] = value;
                }
        ++result.count;
        if (config.stop_when_converged && delta < config.epsilon) {
            result.converged = true;
            break;
        }
    }
    return result;
}
}
