#include "imgrestore/backend.hpp"
#include <cuda_runtime.h>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace imgrestore {
namespace {
void check(cudaError_t status, const char* operation) {
    if (status != cudaSuccess)
        throw std::runtime_error(std::string("CUDA ") + operation + ": " + cudaGetErrorString(status));
}
template <typename T> struct DeviceBuffer {
    T* ptr = nullptr;
    explicit DeviceBuffer(size_t n) {
        check(cudaMalloc(reinterpret_cast<void**>(&ptr), n * sizeof(T)), "cudaMalloc");
    }
    ~DeviceBuffer() { if (ptr) cudaFree(ptr); }
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
};
__device__ float stencil(const float* original, const float* current, int x, int y,
                         int c, int w, int h, int channels, float lambda) {
    const int pos = (y * w + x) * channels + c;
    float sum = 0.0f;
    int count = 0;
    if (y > 0) { sum += current[pos - w * channels]; ++count; }
    if (y + 1 < h) { sum += current[pos + w * channels]; ++count; }
    if (x > 0) { sum += current[pos - channels]; ++count; }
    if (x + 1 < w) { sum += current[pos + channels]; ++count; }
    return (original[pos] + lambda * sum) / (1.0f + lambda * count);
}
__global__ void jacobi_kernel(const float* original, const float* previous, float* next,
                              int w, int h, int channels, float lambda, int* delta_bits) {
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    for (int c = 0; c < channels; ++c) {
        const int index = (y * w + x) * channels + c;
        const float value = stencil(original, previous, x, y, c, w, h, channels, lambda);
        next[index] = value;
        if (delta_bits) atomicMax(delta_bits, __float_as_int(fabsf(value - previous[index])));
    }
}
__global__ void color_kernel(const float* original, float* current,
                             int w, int h, int channels, float lambda, int color, int* delta_bits) {
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h || (x + y) % 2 != color) return;
    // Vecinos 4-conexos siempre son de color opuesto; no hay escrituras concurrentes
    // a vecinos que se lean dentro de esta fase.
    for (int c = 0; c < channels; ++c) {
        const int index = (y * w + x) * channels + c;
        const float value = stencil(original, current, x, y, c, w, h, channels, lambda);
        if (delta_bits) atomicMax(delta_bits, __float_as_int(fabsf(value - current[index])));
        current[index] = value;
    }
}
void synchronize(const char* phase) {
    check(cudaGetLastError(), phase);
    check(cudaDeviceSynchronize(), phase);
}
}

bool cuda_runtime_available() {
    int count = 0;
    return cudaGetDeviceCount(&count) == cudaSuccess && count > 0;
}

int cuda_max_threads_per_block() {
    if (!cuda_runtime_available()) return 0;
    cudaDeviceProp properties{};
    if (cudaGetDeviceProperties(&properties, 0) != cudaSuccess) return 0;
    return properties.maxThreadsPerBlock;
}

RunResult run_cuda(const FloatImage& input, const RunConfig& config) {
    if (config.algorithm == Algorithm::GaussSeidel)
        throw std::invalid_argument("gauss-seidel no soportado en CUDA");
    if (!cuda_runtime_available())
        throw std::runtime_error("CUDA compilado, pero no hay GPU NVIDIA/driver accesible");
    cudaDeviceProp properties{};
    check(cudaGetDeviceProperties(&properties, 0), "propiedades del dispositivo");
    if (config.cuda_block_x > properties.maxThreadsDim[0] ||
        config.cuda_block_y > properties.maxThreadsDim[1] ||
        static_cast<long long>(config.cuda_block_x) * config.cuda_block_y >
            properties.maxThreadsPerBlock)
        throw std::invalid_argument("dimensiones de bloque CUDA no soportadas por la GPU");
    const size_t count = input.pixels.size(), bytes = count * sizeof(float);
    DeviceBuffer<float> original(count), current(count), next(count);
    DeviceBuffer<int> delta(1);
    check(cudaMemcpy(original.ptr, input.pixels.data(), bytes, cudaMemcpyHostToDevice), "copia original H2D");
    check(cudaMemcpy(current.ptr, input.pixels.data(), bytes, cudaMemcpyHostToDevice), "copia estado H2D");
    RunResult result{input};
    const dim3 block(config.cuda_block_x, config.cuda_block_y);
    const dim3 grid((input.width + config.cuda_block_x - 1) / config.cuda_block_x,
                    (input.height + config.cuda_block_y - 1) / config.cuda_block_y);
    for (int iteration = 0; iteration < config.max_iterations; ++iteration) {
        if (config.stop_when_converged) check(cudaMemset(delta.ptr, 0, sizeof(int)), "delta inicial");
        if (config.algorithm == Algorithm::Jacobi) {
            jacobi_kernel<<<grid, block>>>(original.ptr, current.ptr, next.ptr,
                input.width, input.height, input.channels, config.lambda,
                config.stop_when_converged ? delta.ptr : nullptr);
            synchronize("kernel Jacobi");
            std::swap(current.ptr, next.ptr);
        } else {
            for (int color = 0; color < 2; ++color) {
                color_kernel<<<grid, block>>>(original.ptr, current.ptr, input.width, input.height,
                    input.channels, config.lambda, color, config.stop_when_converged ? delta.ptr : nullptr);
                synchronize(color == 0 ? "fase roja" : "fase negra"); // Barrera entre fases.
            }
        }
        ++result.iterations_executed;
        if (config.stop_when_converged) {
            int bits = 0;
            check(cudaMemcpy(&bits, delta.ptr, sizeof(int), cudaMemcpyDeviceToHost), "lectura delta D2H");
            float max_delta;
            static_assert(sizeof(bits) == sizeof(max_delta), "float CUDA de 32 bits");
            std::memcpy(&max_delta, &bits, sizeof(bits));
            if (max_delta < config.epsilon) {
                result.converged = true;
                break;
            }
        }
    }
    check(cudaMemcpy(result.image.pixels.data(), current.ptr, bytes, cudaMemcpyDeviceToHost), "imagen D2H");
    return result;
}
}
