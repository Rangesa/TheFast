#include "input_cli.hpp"
#include "input_tests.hpp"
#include "../memory/replay_diagnostic.hpp"
#include "../memory/memory_tests.hpp"
#include "../memory/memory_cli.hpp"

#include <iostream>

int main(int argc, char** argv)
{
    const memory::MemoryCliOptions memoryOptions =
        memory::parseMemoryCommandLine(argc, argv);
    if (memoryOptions.command == memory::MemoryCommand::Replay)
        return memory::runReplayDiagnostic(memoryOptions);
    if (memoryOptions.command == memory::MemoryCommand::MemoryTests)
        return memory::runMemoryUnitTests();
    if (memoryOptions.command == memory::MemoryCommand::AllTests)
    {
        const int inputResult = input::runInputUnitTests();
        const int memoryResult = memory::runMemoryUnitTests();
        const int replayResult = memory::runProductionReplayIntegrationTests();
        return (inputResult == 0 && memoryResult == 0 && replayResult == 0) ? 0 : 1;
    }
    if (memoryOptions.command == memory::MemoryCommand::Invalid)
    {
        std::cerr << "Memory command-line error: " << memoryOptions.error << '\n';
        memory::printMemoryHelp();
        return 2;
    }
    if (memoryOptions.command == memory::MemoryCommand::Help)
    {
        input::printInputHelp();
        memory::printMemoryHelp();
        return 0;
    }
    input::InputCliOptions options = input::parseInputCommandLine(argc, argv);
    if (options.mode == input::InputRunMode::UnitTests)
    {
        const int inputResult = input::runInputUnitTests();
        const int memoryResult = memory::runMemoryUnitTests();
        const int replayResult = memory::runProductionReplayIntegrationTests();
        return (inputResult == 0 && memoryResult == 0 && replayResult == 0) ? 0 : 1;
    }
    if (options.mode == input::InputRunMode::Application)
        options.mode = input::InputRunMode::Diagnostic;
    if (options.mode == input::InputRunMode::Help)
    {
        input::printInputHelp();
        return 0;
    }
    if (options.mode == input::InputRunMode::Invalid)
    {
        input::printInputHelp();
        return 2;
    }
    return input::runInputDiagnostic(options);
}
