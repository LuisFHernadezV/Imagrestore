#pragma once
#include <filesystem>
#include <fstream>
#include <string>

namespace imgrestore {
std::string utc_now();
std::string cpu_model();
int physical_cores();
class Logger {
public:
    explicit Logger(const std::filesystem::path& path);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);
private:
    void emit(const char* level, const std::string& message);
    std::ofstream file_;
};
}
