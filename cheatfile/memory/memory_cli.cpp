#include "memory_cli.hpp"

#include <iostream>

namespace memory
{
    namespace
    {
        bool takeValue(int& index, int argc, char** argv,
            std::string_view option, std::string_view& value, std::string& error)
        {
            if (index + 1 >= argc || argv[index + 1] == nullptr)
            {
                error = std::string(option) + " requires a value";
                return false;
            }
            value = argv[++index];
            return true;
        }

        bool parseBackend(std::string_view value, MemoryBackendType& backend)
        {
            if (value == "vmm") backend = MemoryBackendType::Vmm;
            else if (value == "snapshot") backend = MemoryBackendType::Snapshot;
            else if (value == "mock") backend = MemoryBackendType::Mock;
            else return false;
            return true;
        }

        bool skipInputOption(int& index, int argc, char** argv,
            std::string_view argument)
        {
            if (argument == "--input-backend" || argument == "--serial-port" ||
                argument == "--serial-baud" || argument == "--serial-timeout-ms")
            {
                if (index + 1 < argc && argv[index + 1] != nullptr)
                    ++index;
            }
            return argument == "--input-backend" || argument == "--serial-port" ||
                argument == "--serial-baud" || argument == "--serial-timeout-ms" ||
                argument == "--no-identity" || argument == "--suppress-echo" ||
                argument == "--no-reconnect";
        }
    }

    MemoryCliOptions parseMemoryCommandLine(int argc, char** argv)
    {
        MemoryCliOptions options{};
        int index = 1;
        if (argc > 1 && argv[1] != nullptr)
        {
            const std::string_view command = argv[1];
            if (command == "replay")
            {
                options.command = MemoryCommand::Replay;
                index = 2;
            }
            else if (command == "memory-tests")
            {
                options.command = MemoryCommand::MemoryTests;
                index = 2;
            }
            else if (command == "runtime-tests")
            {
                options.command = MemoryCommand::RuntimeTests;
                index = 2;
            }
            else if (command == "all-tests")
            {
                options.command = MemoryCommand::AllTests;
                index = 2;
            }
            else if (command == "--help" || command == "-h")
            {
                options.command = MemoryCommand::Help;
                return options;
            }
        }

        for (; index < argc; ++index)
        {
            if (argv[index] == nullptr)
                continue;
            const std::string_view argument = argv[index];
            if (argument == "--memory-backend")
            {
                std::string_view value;
                if (!takeValue(index, argc, argv, argument, value, options.error) ||
                    !parseBackend(value, options.config.backend))
                {
                    options.error = "invalid --memory-backend value";
                    options.command = MemoryCommand::Invalid;
                    return options;
                }
            }
            else if (argument == "--snapshot-file")
            {
                std::string_view value;
                if (!takeValue(index, argc, argv, argument, value, options.error))
                {
                    options.command = MemoryCommand::Invalid;
                    return options;
                }
                options.config.snapshot.file = std::string(value);
            }
            else if (argument == "--process-name")
            {
                std::string_view value;
                if (!takeValue(index, argc, argv, argument, value, options.error))
                {
                    options.command = MemoryCommand::Invalid;
                    return options;
                }
                options.config.vmm.processName = std::string(value);
            }
            else if (argument == "--memory-vmm-arg")
            {
                std::string_view value;
                if (!takeValue(index, argc, argv, argument, value, options.error))
                {
                    options.command = MemoryCommand::Invalid;
                    return options;
                }
                options.config.vmm.sessionArguments.emplace_back(value);
            }
            else if (skipInputOption(index, argc, argv, argument))
            {
                continue;
            }
            else if (argument == "input-test" || argument == "input-tests" ||
                argument == "--help" || argument == "-h")
            {
                continue;
            }
            // Input parsing owns input-specific validation.  Memory parsing
            // deliberately ignores those tokens so both parsers can coexist.
        }
        return options;
    }

    void printMemoryHelp()
    {
        std::cout
            << "Memory options:\n"
            << "  --memory-backend vmm|snapshot|mock\n"
            << "  --snapshot-file <path>\n"
            << "  --process-name <name>\n"
            << "  --memory-vmm-arg <argument>\n"
            << "  tmz.exe memory-tests\n"
            << "  tmz.exe runtime-tests\n"
            << "  tmz.exe all-tests\n"
            << "  tmz.exe replay --memory-backend snapshot --snapshot-file <path>\n";
    }
}
