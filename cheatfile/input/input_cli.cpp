#include "input_cli.hpp"

#include "backends.hpp"

#include <charconv>
#include <iostream>
#include <string_view>

namespace input {

namespace {

[[nodiscard]] bool parseBackend(std::string_view value, InputBackendKind& result)
{
    if (value == "none") result = InputBackendKind::None;
    else if (value == "mock") result = InputBackendKind::Mock;
    else if (value == "makcu") result = InputBackendKind::Makcu;
    else if (value == "kmbox") result = InputBackendKind::Kmbox;
    else return false;
    return true;
}

[[nodiscard]] bool parseUnsigned(std::string_view value, std::uint32_t& result)
{
    if (value.empty())
        return false;
    std::uint32_t parsed = 0;
    const auto conversion = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (conversion.ec != std::errc{} || conversion.ptr != value.data() + value.size())
        return false;
    result = parsed;
    return true;
}

[[nodiscard]] bool parseMilliseconds(std::string_view value, std::chrono::milliseconds& result)
{
    std::uint32_t parsed = 0;
    if (!parseUnsigned(value, parsed))
        return false;
    result = std::chrono::milliseconds(parsed);
    return true;
}

[[nodiscard]] bool takeValue(int& index, int argc, char** argv, std::string_view option,
    std::string_view& value, std::string& error)
{
    if (index + 1 >= argc || argv[index + 1] == nullptr)
    {
        error = std::string(option) + " requires a value";
        return false;
    }
    value = argv[++index];
    return true;
}

void printStatus(const char* label, const InputBackendStatus& status, bool pass)
{
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << label
              << " state=" << toString(status.state);
    if (!status.detail.empty())
        std::cout << " detail=" << status.detail;
    if (!status.identity.empty())
        std::cout << " identity=" << status.identity;
    std::cout << '\n';
}

} // namespace

InputCliOptions parseInputCommandLine(int argc, char** argv)
{
    InputCliOptions options{};
    int index = 1;
    if (argc > 1 && argv[1] != nullptr)
    {
        const std::string_view command = argv[1];
        if (command == "input-test")
        {
            options.mode = InputRunMode::Diagnostic;
            index = 2;
        }
        else if (command == "input-tests")
        {
            options.mode = InputRunMode::UnitTests;
            index = 2;
        }
        else if (command == "replay" || command == "memory-tests" ||
            command == "runtime-tests" || command == "all-tests")
        {
            // Memory command parsing is owned by the application/test entry
            // point.  Keep input parsing composable when both command
            // families share argv.
            options.mode = InputRunMode::UnitTests;
            index = 2;
        }
        else if (command == "--help" || command == "-h")
        {
            options.mode = InputRunMode::Help;
            return options;
        }
    }

    for (; index < argc; ++index)
    {
        if (argv[index] == nullptr)
            continue;
        const std::string_view argument = argv[index];
        if (argument == "--input-backend")
        {
            std::string_view value;
            if (!takeValue(index, argc, argv, argument, value, options.error) ||
                !parseBackend(value, options.config.backend))
            {
                if (options.error.empty())
                    options.error = "invalid --input-backend value: " + std::string(value);
                options.mode = InputRunMode::Invalid;
                return options;
            }
        }
        else if (argument == "--serial-port")
        {
            std::string_view value;
            if (!takeValue(index, argc, argv, argument, value, options.error))
            {
                options.mode = InputRunMode::Invalid;
                return options;
            }
            options.config.serial.port = std::string(value);
        }
        else if (argument == "--serial-baud")
        {
            std::string_view value;
            if (!takeValue(index, argc, argv, argument, value, options.error) ||
                !parseUnsigned(value, options.config.serial.baudRate))
            {
                if (options.error.empty())
                    options.error = "invalid --serial-baud value";
                options.mode = InputRunMode::Invalid;
                return options;
            }
        }
        else if (argument == "--serial-timeout-ms")
        {
            std::string_view value;
            std::chrono::milliseconds timeout{};
            if (!takeValue(index, argc, argv, argument, value, options.error) ||
                !parseMilliseconds(value, timeout))
            {
                if (options.error.empty())
                    options.error = "invalid --serial-timeout-ms value";
                options.mode = InputRunMode::Invalid;
                return options;
            }
            options.config.serial.readTimeout = timeout;
            options.config.serial.writeTimeout = timeout;
        }
        else if (argument == "--no-identity")
        {
            options.config.queryIdentity = false;
        }
        else if (argument == "--suppress-echo")
        {
            options.config.suppressEcho = true;
        }
        else if (argument == "--no-reconnect")
        {
            options.config.autoReconnect = false;
        }
        else if (argument == "--memory-backend" ||
            argument == "--snapshot-file" || argument == "--process-name" ||
            argument == "--memory-vmm-arg")
        {
            // The memory parser validates and consumes its own options.  The
            // input parser only skips their values so application argv can be
            // processed by both independent parsers.
            if (index + 1 < argc && argv[index + 1] != nullptr)
                ++index;
        }
        else if (argument == "--help" || argument == "-h")
        {
            options.mode = InputRunMode::Help;
            return options;
        }
        else
        {
            options.error = "unknown option: " + std::string(argument);
            options.mode = InputRunMode::Invalid;
            return options;
        }
    }
    return options;
}

void printInputHelp()
{
    std::cout
        << "Usage:\n"
        << "  tmz.exe [--input-backend none|mock|makcu|kmbox]\n"
        << "          [--serial-port COMx] [--serial-baud N]\n"
        << "          [--serial-timeout-ms N] [--no-identity]\n"
        << "          [--suppress-echo] [--no-reconnect]\n"
        << "  tmz.exe input-test --input-backend makcu --serial-port COM3\n"
        << "  tmz.exe input-tests\n"
        << "  tmz.exe runtime-tests\n"
        << "  tmz.exe all-tests\n";
}

int runInputDiagnostic(const InputCliOptions& options)
{
    std::cout << "Input diagnostic mode: DMA/memory subsystem is not initialized.\n";
    auto backend = makeInputBackend(options.config);
    if (!backend)
    {
        std::cout << "[FAIL] backend creation\n";
        return 2;
    }

    const bool initialized = backend->initialize();
    printStatus("backend init", backend->status(), initialized);
    if (!initialized)
    {
        if (options.config.backend == InputBackendKind::Makcu ||
            options.config.backend == InputBackendKind::Kmbox)
        {
            std::cout << "HARDWARE_UNTESTED: serial device was not ready.\n";
        }
        backend->shutdown();
        return 2;
    }

    if (const auto* makcu = dynamic_cast<const MakcuBackend*>(backend.get()))
    {
        if (options.config.queryIdentity)
        {
            printStatus("MAKCU identity/version", backend->status(), !makcu->identity().empty());
        }
        else
        {
            std::cout << "[UNRESOLVED] MAKCU identity/version query was disabled by configuration.\n";
        }
    }

    const InputCapabilities capabilities = backend->capabilities();
    if (capabilities.relativeMove)
    {
        // Zero movement exercises the verified command path without requesting
        // a visible displacement from a real device.
        const bool sent = backend->moveRelative(0, 0);
        printStatus("basic transport test", backend->status(), sent);
    }
    else
    {
        std::cout << "[PASS] basic transport test not applicable for no-op backend\n";
    }

    std::cout << "[UNRESOLVED] physical unplug/replug is not simulated by this live diagnostic.\n";
    backend->shutdown();
    printStatus("shutdown", backend->status(),
        backend->status().state == InputBackendState::Disconnected);
    return 0;
}

} // namespace input
