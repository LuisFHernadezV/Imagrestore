#include "imgrestore/backend.hpp"
#include <stdexcept>

namespace imgrestore {
RunResult run_cuda(const FloatImage&, const RunConfig&) {
    throw std::runtime_error("CUDA no está compilado");
}
}
