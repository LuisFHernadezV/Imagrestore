#include "imgrestore/image_io.hpp"
#include "imgrestore/algorithms.hpp"
#include <opencv2/imgcodecs.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace imgrestore {
namespace {
std::string lower(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return text;
}
bool within(const fs::path& path, const fs::path& root) {
    const auto p = fs::absolute(path).lexically_normal();
    const auto r = fs::absolute(root).lexically_normal();
    auto it = std::mismatch(r.begin(), r.end(), p.begin(), p.end());
    return it.first == r.end();
}
bool generated(const fs::path& path) {
    const auto stem = lower(path.stem().string());
    return stem.find("_restored_") != std::string::npos;
}
fs::path suffixed(const fs::path& path, unsigned counter) {
    if (counter == 0) return path;
    std::string suffix = std::to_string(counter);
    suffix.insert(0, std::max(0, 3 - static_cast<int>(suffix.size())), '0');
    return path.parent_path() / (path.stem().string() + "_" + suffix + path.extension().string());
}
bool supported(const fs::path& path, const CliOptions& opts) {
    return opts.extensions.count(lower(path.extension().string())) > 0;
}
void replace_file(const fs::path& source, const fs::path& destination, bool overwrite) {
#ifdef _WIN32
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0);
    if (!MoveFileExW(source.c_str(), destination.c_str(), flags))
        throw fs::filesystem_error("no se pudo mover la salida al destino",
                                   source, destination,
                                   std::error_code(static_cast<int>(GetLastError()),
                                                   std::system_category()));
#else
    (void)overwrite;
    fs::rename(source, destination);
#endif
}
}

ImagePlan plan_images(const CliOptions& opts) {
    ImagePlan plan;
    std::error_code ec;
    if (!fs::exists(opts.input) || fs::is_symlink(opts.input))
        throw std::runtime_error("entrada inexistente o enlace simbólico: " + opts.input.string());
    plan.directory_input = fs::is_directory(opts.input);
    if (!plan.directory_input && (!fs::is_regular_file(opts.input) || !supported(opts.input, opts)))
        throw std::runtime_error("archivo de entrada no admitido: " + opts.input.string());
    const std::string suffix = "_restored_" + name(opts.run.algorithm) + "_" + name(opts.run.backend);
    fs::path output_root;
    bool explicit_file = false;
    if (plan.directory_input) {
        output_root = opts.output_specified ? opts.output :
                      opts.input.parent_path() / (opts.input.filename().string() + suffix);
        if (fs::exists(output_root) && !fs::is_directory(output_root))
            throw std::runtime_error("salida debe ser un directorio: " + output_root.string());
        if (within(output_root, opts.input) && fs::absolute(output_root).lexically_normal() ==
                                                   fs::absolute(opts.input).lexically_normal())
            throw std::runtime_error("salida no puede ser el directorio de entrada");
    } else if (opts.output_specified) {
        explicit_file = supported(opts.output, opts) && !fs::is_directory(opts.output);
        if (!explicit_file && opts.output.has_extension() && !fs::is_directory(opts.output))
            throw std::runtime_error("extensión de salida no admitida: " + opts.output.string());
        if (!explicit_file && fs::exists(opts.output) && !fs::is_directory(opts.output))
            throw std::runtime_error("la salida sin extensión es un archivo, no un directorio: " +
                                     opts.output.string());
        output_root = explicit_file ? opts.output.parent_path() : opts.output;
    } else output_root = opts.input.parent_path();

    std::vector<fs::path> inputs;
    if (!plan.directory_input) inputs.push_back(opts.input);
    else {
        auto collect = [&](const fs::directory_entry& entry) {
            if (entry.is_symlink() || !entry.is_regular_file() ||
                !supported(entry.path(), opts) || generated(entry.path())) return;
            if (within(entry.path(), output_root)) return;
            inputs.push_back(entry.path());
        };
        if (opts.recursive) {
            for (fs::recursive_directory_iterator it(opts.input, fs::directory_options::skip_permission_denied), end;
                 it != end; ++it) {
                if (it->is_directory() && within(it->path(), output_root)) {
                    it.disable_recursion_pending();
                    continue;
                }
                collect(*it);
            }
        } else {
            for (const auto& entry : fs::directory_iterator(opts.input)) collect(entry);
        }
    }
    std::sort(inputs.begin(), inputs.end());
    std::set<fs::path> planned;
    for (const auto& input : inputs) {
        auto target = explicit_file ? opts.output :
                      output_root / (input.stem().string() + suffix + input.extension().string());
        const bool automatic = !opts.output_specified;
        if (automatic) {
            unsigned counter = 0;
            const auto base = target;
            while (fs::exists(target, ec) || planned.count(target))
                target = suffixed(base, ++counter);
        } else if ((fs::exists(target, ec) || planned.count(target)) && !opts.overwrite)
            throw std::runtime_error("la salida ya existe (use --overwrite): " + target.string());
        if (fs::absolute(input).lexically_normal() == fs::absolute(target).lexically_normal())
            throw std::runtime_error("entrada y salida idénticas: " + input.string());
        planned.insert(target);
        plan.jobs.push_back({input, target});
    }
    if (plan.jobs.empty()) throw std::runtime_error("no se encontraron imágenes admitidas en " + opts.input.string());
    return plan;
}

cv::Mat load_image(const fs::path& path) {
    const cv::Mat image = cv::imread(path.string(), cv::IMREAD_UNCHANGED);
    if (image.empty()) throw std::runtime_error("OpenCV no pudo leer la imagen: " + path.string());
    if (image.depth() != CV_8U || (image.channels() != 1 && image.channels() != 3))
        throw std::runtime_error("se requieren imágenes 8-bit gris o BGR: " + path.string());
    return image;
}

FloatImage to_float(const cv::Mat& image) {
    if (image.empty() || image.depth() != CV_8U || (image.channels() != 1 && image.channels() != 3))
        throw std::invalid_argument("se requieren imágenes 8-bit gris o BGR");
    cv::Mat converted;
    image.convertTo(converted, CV_MAKETYPE(CV_32F, image.channels()));
    FloatImage result{image.cols, image.rows, image.channels(), {}};
    result.pixels.reserve(static_cast<size_t>(image.total()) * image.channels());
    for (int y = 0; y < image.rows; ++y) {
        const auto* row = converted.ptr<float>(y); // Respeta step incluso en ROI no contiguas.
        result.pixels.insert(result.pixels.end(), row, row + image.cols * image.channels());
    }
    return result;
}

cv::Mat to_8bit(const FloatImage& image) {
    validate_image(image);
    const cv::Mat floats(image.height, image.width, CV_MAKETYPE(CV_32F, image.channels),
                         const_cast<float*>(image.pixels.data()));
    cv::Mat result;
    floats.convertTo(result, CV_MAKETYPE(CV_8U, image.channels)); // Saturación y redondeo OpenCV.
    return result;
}

void save_image(const fs::path& path, const cv::Mat& image, bool overwrite) {
    if (fs::exists(path) && !overwrite)
        throw std::runtime_error("la salida ya existe (use --overwrite): " + path.string());
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    auto temp = path.parent_path() / (".imgrestore-" + std::to_string(nonce) + path.extension().string());
    try {
        if (!cv::imwrite(temp.string(), image))
            throw std::runtime_error("OpenCV no pudo escribir la imagen: " + temp.string());
        if (fs::exists(path) && !overwrite)
            throw std::runtime_error("la salida ya existe (use --overwrite): " + path.string());
        replace_file(temp, path, overwrite);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}
}
