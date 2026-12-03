#include "imgrestore/backend.hpp"
#include <stdexcept>

namespace imgrestore {
RunResult run_cuda(const FloatImage&, const RunConfig&) {
    throw std::runtime_error("CUDA no está compilado");
}
bool cuda_runtime_available() { return false; }
int cuda_max_threads_per_block() { return 0; }
}
