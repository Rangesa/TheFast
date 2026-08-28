#pragma once

#include "input/input_cli.hpp"
#include "input/input_manager.hpp"
#include "memory/memory_factory.hpp"

#include <memory>
#include <string>

struct RuntimeContext;
class WorkerGroup;
namespace runtime_state
{
    class RuntimeState;
}

enum class ApplicationCommand
{
    Run,
    Help,
    InputTests,
    InputDiagnostic,
    MemoryTests,
    RuntimeTests,
    AllTests,
    Replay,
    Invalid,
};

struct ApplicationConfig
{
    ApplicationCommand command{ApplicationCommand::Run};
    memory::MemoryConfig memory{};
    input::InputBackendConfig input{};
    std::string error;
};

[[nodiscard]] ApplicationConfig parseApplicationConfig(int argc, char** argv);
void printApplicationHelp();

class Application
{
public:
    explicit Application(ApplicationConfig config);
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    [[nodiscard]] int run();

private:
    [[nodiscard]] int runCommand();
    [[nodiscard]] bool initialize();
    [[nodiscard]] int runMainLoop();
    void runGraphicsInterface();
    void printDiagnostics() const;
    void shutdown() noexcept;

    ApplicationConfig config_;
    std::unique_ptr<memory::IMemoryReader> memory_;
    std::unique_ptr<input::InputManager> input_;
    std::unique_ptr<RuntimeContext> context_;
    std::unique_ptr<runtime_state::RuntimeState> state_;
    std::unique_ptr<WorkerGroup> workers_;
    bool shutdownComplete_{};
};
