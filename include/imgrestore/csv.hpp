#pragma once

#include "imgrestore/config.hpp"
#include <filesystem>
#include <optional>
#include <string>

namespace imgrestore {
struct CsvRow {
    std::string run_id;
    std::string experiment_id;
    int repeat_index = 0;
    std::string timestamp_utc;
    std::string input_path;
    std::string output_path;
    int width = 0, height = 0, channels = 0;
    RunConfig config;
    int iterations_executed = 0;
    bool converged = false;
    double compute_ms = 0.0; // Tiempo de run_algorithm (excluye I/O de archivos).
    std::string status = "ok";
    std::string error_message;
};

class CsvWriter {
public:
    CsvWriter(const std::filesystem::path& path, bool overwrite_csv);
    void write_header_if_needed();
    void append(const CsvRow& row);
    static const std::string& header();
private:
    std::filesystem::path path_;
    bool overwrite_ = false;
    bool header_checked_ = false;
};
}
