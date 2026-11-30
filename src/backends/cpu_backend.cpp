#include "imgrestore/backend.hpp"
#include "imgrestore/cli.hpp"

namespace imgrestore {
RunResult run_algorithm(const FloatImage& input, const RunConfig& config) {
    validate_image(input);
    validate_backend(config);
    validate_run(config);
    if (config.backend == ExecutionBackend::CUDA) return run_cuda(input, config);
    RunResult result{input};
    std::vector<float> next;
    if (config.algorithm == Algorithm::Jacobi) next.resize(input.pixels.size());
    IterationInfo info;
    if (config.algorithm == Algorithm::Jacobi)
        info = config.backend == ExecutionBackend::CPU ?
            jacobi_cpu(input, result.image.pixels, next, config) :
            jacobi_openmp(input, result.image.pixels, next, config);
    else if (config.algorithm == Algorithm::GaussSeidel)
        info = gauss_seidel_cpu(input, result.image.pixels, config);
    else
        info = config.backend == ExecutionBackend::CPU ?
            red_black_cpu(input, result.image.pixels, config) :
            red_black_openmp(input, result.image.pixels, config);
    result.iterations_executed = info.count;
    result.converged = info.converged;
    return result;
}
}
