#include "imgrestore/logger.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

namespace imgrestore {
std::string utc_now() {
    const auto now = std::chrono::system_clock::now();
    const auto epoch = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &epoch);
#else
    gmtime_r(&epoch, &utc);
#endif
    std::ostringstream out;
    out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return out.str();
}
std::string cpu_model() {
#ifdef __APPLE__
    size_t size = 0;
    if (sysctlbyname("machdep.cpu.brand_string", nullptr, &size, nullptr, 0) == 0 && size > 1) {
        std::string result(size, '\0');
        if (sysctlbyname("machdep.cpu.brand_string", result.data(), &size, nullptr, 0) == 0) {
            result.resize(size - 1);
            return result;
        }
    }
    return "Apple Silicon";
#elif defined(__linux__)
    std::ifstream file("/proc/cpuinfo");
    std::string line;
    while (std::getline(file, line))
        if (line.rfind("model name", 0) == 0) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) return line.substr(colon + 2);
        }
    return "";
#else
    return "";
#endif
}
int physical_cores() {
#ifdef __APPLE__
    int result = 0;
    size_t size = sizeof(result);
    if (sysctlbyname("hw.physicalcpu", &result, &size, nullptr, 0) == 0) return result;
#endif
    return 0; // No adivinar núcleos físicos a partir de hilos lógicos.
}
Logger::Logger(const std::filesystem::path& path) {
    if (path.empty()) return;
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    file_.open(path, std::ios::app);
    if (!file_) throw std::runtime_error("no se pudo abrir log: " + path.string());
}
void Logger::emit(const char* level, const std::string& message) {
    const auto line = utc_now() + " [" + level + "] " + message;
    if (std::string(level) == "ERROR") std::cerr << line << '\n';
    else std::cout << line << '\n';
    if (file_) { file_ << line << '\n'; file_.flush(); }
}
void Logger::info(const std::string& text) { emit("INFO", text); }
void Logger::warning(const std::string& text) { emit("WARNING", text); }
void Logger::error(const std::string& text) { emit("ERROR", text); }
}
