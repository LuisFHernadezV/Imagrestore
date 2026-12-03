#pragma once
#include "imgrestore/algorithms.hpp"

namespace imgrestore {
RunResult run_algorithm(const FloatImage& input, const RunConfig& config);
RunResult run_cuda(const FloatImage& input, const RunConfig& config);
bool cuda_runtime_available();
int cuda_max_threads_per_block();
}
