#include "imgrestore/cli.hpp"
#include "imgrestore/backend.hpp"
#include "build_config.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace imgrestore {
namespace {
int integer(const std::string& text, const std::string& option, bool positive) {
    size_t end = 0;
    long long number;
    try {
        number = std::stoll(text, &end);
    } catch (const std::exception&) {
        throw std::invalid_argument(option + ": entero inválido: " + text);
    }
    if (end != text.size() || number > std::numeric_limits<int>::max() ||
        number < (positive ? 1 : 0))
        throw std::invalid_argument(option + ": entero fuera de rango: " + text);
    return static_cast<int>(number);
}
float real(const std::string& text, const std::string& option, bool positive) {
    size_t end = 0;
    float number;
    try {
        number = std::stof(text, &end);
    } catch (const std::exception&) {
        throw std::invalid_argument(option + ": número inválido: " + text);
    }
    if (end != text.size() || !std::isfinite(number) || (positive ? number <= 0 : number < 0))
        throw std::invalid_argument(option + ": número fuera de rango: " + text);
    return number;
}
std::string lower(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}
void usage() {
    std::cout << "imgrestore " << IMGRESTORE_VERSION << "\n"
              << "Uso: imgrestore --input RUTA [opciones]\n"
              << " -i, --input RUTA          imagen o directorio (obligatorio)\n"
              << " -o, --output RUTA         archivo o directorio de salida\n"
              << " -a, --algorithm NOMBRE    jacobi (default), gauss-seidel, red-black\n"
              << " -e, --execution MODO      cpu (default), openmp, cuda\n"
              << " -l, --lambda VALOR        float finito >= 0 (default 1.0)\n"
              << " -n, --iterations N        entero >= 0 (default 40)\n"
              << " --stop-when-converged     detener si delta < epsilon\n"
              << " --epsilon VALOR           float > 0 (default 1e-4)\n"
              << " --threads N               hilos OpenMP (default: disponibles)\n"
              << " --cuda-block-x N          ancho del bloque CUDA (default 16)\n"
              << " --cuda-block-y N          alto del bloque CUDA (default 16)\n"
              << " --neighborhood 4          vecindad 4-conexa (default 4)\n"
              << " --log RUTA                archivo opcional de diagnóstico\n"
              << " --csv RUTA                anexa una fila por imagen con tiempo de cómputo\n"
              << " --overwrite-csv           recrea el CSV en lugar de anexar\n"
              << " --run-id TEXTO            identificador opcional para el CSV\n"
              << " --experiment-id TEXTO     configuración opcional para el CSV\n"
              << " --repeat-index N          repetición opcional para el CSV\n"
              << " --overwrite --recursive --extensions .png,.jpg,...\n"
              << " --dry-run --list-capabilities --help --version\n";
}
void capabilities() {
    std::cout << "CPU: sí\nOpenMP: " << (IMGRESTORE_HAVE_OPENMP ? "sí" : "no")
              << "\nCUDA compilado: " << (IMGRESTORE_HAVE_CUDA ? "sí" : "no")
              << "\nCUDA: " << (cuda_runtime_available() ? "sí" : "no")
              << "\nCUDA max threads/block: " << cuda_max_threads_per_block() << '\n';
}
}

void validate_backend(const RunConfig& run) {
    if (run.algorithm == Algorithm::GaussSeidel && run.backend != ExecutionBackend::CPU)
        throw std::invalid_argument("gauss-seidel solo admite --execution cpu en esta versión");
    if (run.backend == ExecutionBackend::OpenMP && !IMGRESTORE_HAVE_OPENMP)
        throw std::invalid_argument("OpenMP no está compilado; configure con un compilador compatible");
    if (run.backend == ExecutionBackend::CUDA && !IMGRESTORE_HAVE_CUDA)
        throw std::invalid_argument("CUDA no está compilado; no se usará CPU como sustituto");
}

ParsedCli parse_cli(int argc, const char* const argv[]) {
    ParsedCli result;
    auto& opts = result.options;
    for (int i = 1; i < argc; ++i) opts.arguments.emplace_back(argv[i]);
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help") {
            usage();
            result.informational = true;
            return result;
        }
        if (arg == "--version") {
            std::cout << "imgrestore " << IMGRESTORE_VERSION
                      << " (OpenMP=" << IMGRESTORE_HAVE_OPENMP
                      << ", CUDA=" << IMGRESTORE_HAVE_CUDA << ")\n";
            result.informational = true;
            return result;
        }
        if (arg == "--list-capabilities") {
            capabilities();
            result.informational = true;
            return result;
        }
        auto value = [&]() -> std::string {
            if (++i >= argc) throw std::invalid_argument(arg + ": falta un valor");
            std::string parsed = argv[i];
            if (parsed.empty()) throw std::invalid_argument(arg + ": valor vacío");
            return parsed;
        };
        if (arg == "-i" || arg == "--input") opts.input = value();
        else if (arg == "-o" || arg == "--output") { opts.output = value(); opts.output_specified = true; }
        else if (arg == "-a" || arg == "--algorithm") {
            const auto v = value();
            if (v == "jacobi") opts.run.algorithm = Algorithm::Jacobi;
            else if (v == "gauss-seidel") opts.run.algorithm = Algorithm::GaussSeidel;
            else if (v == "red-black") opts.run.algorithm = Algorithm::RedBlack;
            else throw std::invalid_argument("algoritmo desconocido: " + v);
        } else if (arg == "-e" || arg == "--execution") {
            const auto v = value();
            if (v == "cpu") opts.run.backend = ExecutionBackend::CPU;
            else if (v == "openmp") opts.run.backend = ExecutionBackend::OpenMP;
            else if (v == "cuda") opts.run.backend = ExecutionBackend::CUDA;
            else throw std::invalid_argument("backend desconocido: " + v);
        } else if (arg == "-l" || arg == "--lambda") opts.run.lambda = real(value(), arg, false);
        else if (arg == "-n" || arg == "--iterations") opts.run.max_iterations = integer(value(), arg, false);
        else if (arg == "--epsilon") opts.run.epsilon = real(value(), arg, true);
        else if (arg == "--threads") opts.run.threads = integer(value(), arg, true);
        else if (arg == "--cuda-block-x") opts.run.cuda_block_x = integer(value(), arg, true);
        else if (arg == "--cuda-block-y") opts.run.cuda_block_y = integer(value(), arg, true);
        else if (arg == "--neighborhood") opts.run.neighborhood = integer(value(), arg, true);
        else if (arg == "--log") opts.log = value();
        else if (arg == "--csv") opts.csv = value();
        else if (arg == "--overwrite-csv") opts.overwrite_csv = true;
        else if (arg == "--run-id") opts.run_id = value();
        else if (arg == "--experiment-id") opts.experiment_id = value();
        else if (arg == "--repeat-index") opts.repeat_index = integer(value(), arg, false);
        else if (arg == "--stop-when-converged") opts.run.stop_when_converged = true;
        else if (arg == "--overwrite") opts.overwrite = true;
        else if (arg == "--recursive") opts.recursive = true;
        else if (arg == "--dry-run") opts.dry_run = true;
        else if (arg == "--extensions") {
            opts.extensions.clear();
            const auto list = lower(value());
            size_t start = 0;
            const std::set<std::string> supported = {".png", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff"};
            do {
                const auto end = list.find(',', start);
                const auto ext = list.substr(start, end == std::string::npos ? end : end - start);
                if (!supported.count(ext)) throw std::invalid_argument("extensión no admitida: " + ext);
                opts.extensions.insert(ext);
                if (end == std::string::npos) break;
                start = end + 1;
            } while (true);
        } else throw std::invalid_argument("opción desconocida: " + arg);
    }
    if (opts.input.empty()) throw std::invalid_argument("falta --input (consulte --help)");
    if (opts.run.neighborhood != 4) throw std::invalid_argument("solo se admite --neighborhood 4");
    if (opts.run.threads == 0)
        opts.run.threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    validate_backend(opts.run);
    return result;
}
}
