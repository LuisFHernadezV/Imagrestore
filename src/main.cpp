#include "build_config.hpp"
#include "imgrestore/backend.hpp"
#include "imgrestore/cli.hpp"
#include "imgrestore/image_io.hpp"
#include "imgrestore/logger.hpp"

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
      try {
        const auto image = imgrestore::load_image(job.input);
        logger.info("Imagen: " + std::to_string(image.cols) + "x" +
                    std::to_string(image.rows) + " canales=" +
                    std::to_string(image.channels()) + " tipo=8U");
        const auto result =
            imgrestore::run_algorithm(imgrestore::to_float(image), opts.run);
        imgrestore::save_image(job.output, imgrestore::to_8bit(result.image),
                               opts.overwrite);
        ++successes;
        logger.info("Fin archivo: " + job.output.string() + " iteraciones=" +
                    std::to_string(result.iterations_executed) +
                    " convergió=" + (result.converged ? "sí" : "no"));
      } catch (const std::exception &e) {
        ++failures;
        logger.error(job.input.string() + ": " + e.what());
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
