#include "build_config.hpp"
#include "imgrestore/backend.hpp"
#include "imgrestore/cli.hpp"
#include "imgrestore/csv.hpp"
#include "imgrestore/image_io.hpp"
#include "imgrestore/logger.hpp"

#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {
std::string effective_config(const imgrestore::CliOptions &opts) {
  const auto &run = opts.run;
  std::ostringstream out;
  out << "algorithm=" << imgrestore::name(run.algorithm)
      << " backend=" << imgrestore::name(run.backend)
      << " lambda=" << run.lambda << " max_iterations=" << run.max_iterations
      << " epsilon=" << run.epsilon
      << " stop_when_converged=" << run.stop_when_converged
       << " threads=" << run.threads << " neighborhood=" << run.neighborhood
       << " cuda_block=" << run.cuda_block_x << "x" << run.cuda_block_y
      << " recursive=" << opts.recursive << " overwrite=" << opts.overwrite;
  return out.str();
}
} // namespace

int main(int argc, char *argv[]) {
  try {
    const auto parsed =
        imgrestore::parse_cli(argc, const_cast<const char *const *>(argv));
    if (parsed.informational)
      return 0;
    const auto &opts = parsed.options;
    const auto plan = imgrestore::plan_images(opts);
    if (opts.dry_run) {
      for (const auto &job : plan.jobs)
        std::cout << job.input << " -> " << job.output << '\n';
      return 0;
    }

    imgrestore::Logger logger(opts.log);
    imgrestore::CsvWriter csv(opts.csv, opts.overwrite_csv);
    if (!opts.csv.empty())
      csv.write_header_if_needed();
    logger.info(std::string("Inicio imgrestore ") + IMGRESTORE_VERSION +
                " git_commit=" + IMGRESTORE_GIT_COMMIT);
    std::string args;
    for (const auto &arg : opts.arguments)
      args += " [" + arg + "]";
    logger.info("Argumentos:" + args);
    logger.info("Configuración: " + effective_config(opts));
    logger.info("CPU=" + imgrestore::cpu_model() + " physical_cores=" +
                std::to_string(imgrestore::physical_cores()) +
                " logical_cores=" +
                std::to_string(std::thread::hardware_concurrency()) +
                " OpenMP=" + (IMGRESTORE_HAVE_OPENMP ? "sí" : "no") +
                " CUDA=" + (IMGRESTORE_HAVE_CUDA ? "sí" : "no"));

    int successes = 0;
    int failures = 0;
    for (const auto &job : plan.jobs) {
      logger.info("Inicio archivo: " + job.input.string() + " -> " +
                  job.output.string());
      imgrestore::CsvRow row;
      row.run_id = opts.run_id;
      row.experiment_id = opts.experiment_id;
      row.repeat_index = opts.repeat_index;
      row.timestamp_utc = imgrestore::utc_now();
      row.input_path = job.input.string();
      row.output_path = job.output.string();
      row.config = opts.run;
      try {
        const auto image = imgrestore::load_image(job.input);
        logger.info("Imagen: " + std::to_string(image.cols) + "x" +
                    std::to_string(image.rows) + " canales=" +
                    std::to_string(image.channels()) + " tipo=8U");
        row.width = image.cols;
        row.height = image.rows;
        row.channels = image.channels();
        const auto input = imgrestore::to_float(image);
        const auto start = std::chrono::steady_clock::now();
        const auto result = imgrestore::run_algorithm(input, opts.run);
        row.compute_ms = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - start)
                             .count();
        row.iterations_executed = result.iterations_executed;
        row.converged = result.converged;
        imgrestore::save_image(job.output, imgrestore::to_8bit(result.image),
                               opts.overwrite);
        ++successes;
        logger.info("Fin archivo: " + job.output.string() + " iteraciones=" +
                    std::to_string(result.iterations_executed) +
                    " convergió=" + (result.converged ? "sí" : "no"));
        if (!opts.csv.empty())
          csv.append(row);
      } catch (const std::exception &e) {
        ++failures;
        logger.error(job.input.string() + ": " + e.what());
        row.status = "error";
        row.error_message = e.what();
        if (!opts.csv.empty())
          csv.append(row);
      }
    }
    logger.info("Fin: encontrados=" + std::to_string(plan.jobs.size()) +
                " procesados=" + std::to_string(successes) +
                " fallidos=" + std::to_string(failures));
    return failures ? 1 : 0;
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << '\n';
    return 2;
  }
}
