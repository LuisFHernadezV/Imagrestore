#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace imgrestore {
namespace fs = std::filesystem;

enum class Algorithm { Jacobi, GaussSeidel, RedBlack };
enum class ExecutionBackend { CPU, OpenMP, CUDA };

inline std::string name(Algorithm a) {
    switch (a) {
        case Algorithm::Jacobi: return "jacobi";
        case Algorithm::GaussSeidel: return "gauss-seidel";
        case Algorithm::RedBlack: return "red-black";
    }
    return "";
}
inline std::string name(ExecutionBackend b) {
    switch (b) {
        case ExecutionBackend::CPU: return "cpu";
        case ExecutionBackend::OpenMP: return "openmp";
        case ExecutionBackend::CUDA: return "cuda";
    }
    return "";
}

struct RunConfig {
    Algorithm algorithm = Algorithm::Jacobi;
    ExecutionBackend backend = ExecutionBackend::CPU;
    float lambda = 1.0f;
    int max_iterations = 40;
    float epsilon = 1e-4f;
    bool stop_when_converged = false;
    int threads = 0; // 0: máximo disponible, resuelto antes del cálculo.
    int neighborhood = 4;
    int cuda_block_x = 16;
    int cuda_block_y = 16;
};

struct CliOptions {
    RunConfig run;
    fs::path input, output, log, csv;
    std::string run_id, experiment_id;
    int repeat_index = 0;
    bool output_specified = false;
    bool overwrite = false;
    bool overwrite_csv = false;
    bool recursive = false;
    bool dry_run = false;
    std::set<std::string> extensions = {".png", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff"};
    std::vector<std::string> arguments;
};
}
