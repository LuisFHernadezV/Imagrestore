#include "imgrestore/csv.hpp"
#include "imgrestore/logger.hpp"

#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace imgrestore {
namespace {
std::string number(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(12) << value;
    return out.str();
}
std::string cell(const std::string& value) {
    if (value.find_first_of("\",\r\n") == std::string::npos) return value;
    std::string escaped = "\"";
    for (char c : value) { if (c == '"') escaped += '"'; escaped += c; }
    return escaped + '"';
}
std::string join(const std::initializer_list<std::string>& cells) {
    std::string row;
    bool first = true;
    for (const auto& value : cells) {
        if (!first) row += ',';
        first = false;
        row += cell(value);
    }
    return row + '\n';
}
}

const std::string& CsvWriter::header() {
    static const std::string schema =
        "run_id,experiment_id,repeat_index,timestamp_utc,"
        "input_path,output_path,width,height,channels,"
        "algorithm,backend,lambda,iterations,stop_when_converged,epsilon,threads,"
        "cuda_block_x,cuda_block_y,cuda_threads_per_block,"
        "iterations_executed,converged,compute_ms,status,error_message";
    return schema;
}

CsvWriter::CsvWriter(const std::filesystem::path& path, bool overwrite_csv)
    : path_(path), overwrite_(overwrite_csv) {}

void CsvWriter::write_header_if_needed() {
    if (path_.empty() || header_checked_) return;
    header_checked_ = true;

    if (!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path());

    if (overwrite_) {
        std::ofstream out(path_, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("no se pudo crear CSV: " + path_.string());
        out << header() << '\n';
        out.flush();
        if (!out) throw std::runtime_error("falló escritura del encabezado CSV: " + path_.string());
        return;
    }

    if (!std::filesystem::exists(path_)) {
        std::ofstream out(path_, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("no se pudo crear CSV: " + path_.string());
        out << header() << '\n';
        return;
    }

    std::ifstream in(path_, std::ios::binary);
    std::string first;
    if (!std::getline(in, first)) throw std::runtime_error("CSV vacío o ilegible: " + path_.string());
    if (first != header()) throw std::runtime_error("encabezado CSV incompatible: " + path_.string());
}

void CsvWriter::append(const CsvRow& r) {
    if (path_.empty()) return;
    write_header_if_needed();
    std::ofstream out(path_, std::ios::binary | std::ios::app);
    if (!out) throw std::runtime_error("no se pudo abrir CSV para anexar: " + path_.string());
    out << join({
        r.run_id,
        r.experiment_id,
        std::to_string(r.repeat_index),
        r.timestamp_utc,
        r.input_path,
        r.output_path,
        std::to_string(r.width),
        std::to_string(r.height),
        std::to_string(r.channels),
        name(r.config.algorithm),
        name(r.config.backend),
        number(r.config.lambda),
        std::to_string(r.config.max_iterations),
        r.config.stop_when_converged ? "true" : "false",
        number(r.config.epsilon),
        r.config.backend == ExecutionBackend::CPU ? "1" :
            (r.config.backend == ExecutionBackend::OpenMP ? std::to_string(r.config.threads) : ""),
        r.config.backend == ExecutionBackend::CUDA ? std::to_string(r.config.cuda_block_x) : "",
        r.config.backend == ExecutionBackend::CUDA ? std::to_string(r.config.cuda_block_y) : "",
        r.config.backend == ExecutionBackend::CUDA ?
            std::to_string(static_cast<long long>(r.config.cuda_block_x) *
                           r.config.cuda_block_y) : "",
        std::to_string(r.iterations_executed),
        r.converged ? "true" : "false",
        number(r.compute_ms),
        r.status,
        r.error_message
    });
    out.flush();
}
}
