#pragma once
#include "imgrestore/config.hpp"

namespace imgrestore {
struct ParsedCli {
    CliOptions options;
    bool informational = false;
};
ParsedCli parse_cli(int argc, const char* const argv[]);
void validate_backend(const RunConfig& config);
}
