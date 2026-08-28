#pragma once

#include "memory_factory.hpp"

#include <string>
#include <string_view>

namespace memory
{
    enum class MemoryCommand
    {
        Application,
        Replay,
        MemoryTests,
        RuntimeTests,
        AllTests,
        Help,
        Invalid,
    };

    struct MemoryCliOptions
    {
        MemoryCommand command{MemoryCommand::Application};
        MemoryConfig config{};
        std::string error;
    };

    [[nodiscard]] MemoryCliOptions parseMemoryCommandLine(int argc, char** argv);
    void printMemoryHelp();
}
