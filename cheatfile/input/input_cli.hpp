#pragma once

#include "input_types.hpp"

#include <string>

namespace input {

enum class InputRunMode
{
    Application,
    Diagnostic,
    UnitTests,
    Help,
    Invalid,
};

struct InputCliOptions
{
    InputRunMode mode{InputRunMode::Application};
    InputBackendConfig config{};
    std::string error;
};

[[nodiscard]] InputCliOptions parseInputCommandLine(int argc, char** argv);
void printInputHelp();
int runInputDiagnostic(const InputCliOptions& options);

} // namespace input
