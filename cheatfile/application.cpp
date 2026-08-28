#include "application.hpp"

#include "cheat.hpp"
#include "input/input_tests.hpp"
#include "memory/memory_cli.hpp"
#include "memory/memory_diagnostics.hpp"
#include "memory/memory_tests.hpp"
#include "memory/replay_diagnostic.hpp"
#include "runtime_context.hpp"
#include "runtime_state.hpp"
#include "runtime_tests.hpp"
#include "validator.hpp"
#include "worker_group.hpp"

#include "../ModuleManager.hpp"
#include "../menu/Console.hpp"
#include "../menu/Fonts.hpp"
#include "../menu/Menu.hpp"
#include "../menu/imgui_notify.h"
#include "../util/Obf.hpp"

#include "imgui-SFML.h"
#include "imgui.h"

#include <SFML/Graphics.hpp>
#include <SFML/Window/Event.hpp>

#include <Windows.h>

#include <algorithm>
#include <exception>
#include <iostream>
#include <utility>

namespace
{
    void keyCheck()
    {
        if (GetAsyncKeyState(VK_INSERT) & 1)
            Menu::isGUIVisible = !Menu::isGUIVisible;

        for (Module* mod : ModuleManager::i().modules)
        {
            if (GetAsyncKeyState(mod->getKey()) & 1)
            {
                mod->toggle();
                ImGuiToast toast(ImGuiToastType_Info, 400);
                toast.set_title((obf("Toggled ") + mod->getName()).c_str());
                ImGui::InsertNotification(toast);
            }
        }
    }

}

ApplicationConfig parseApplicationConfig(int argc, char** argv)
{
    ApplicationConfig config;
    const memory::MemoryCliOptions memoryOptions =
        memory::parseMemoryCommandLine(argc, argv);
    const input::InputCliOptions inputOptions =
        input::parseInputCommandLine(argc, argv);

    config.memory = memoryOptions.config;
    config.input = inputOptions.config;

    if (memoryOptions.command == memory::MemoryCommand::Invalid)
    {
        config.command = ApplicationCommand::Invalid;
        config.error = memoryOptions.error;
        return config;
    }
    if (inputOptions.mode == input::InputRunMode::Invalid)
    {
        config.command = ApplicationCommand::Invalid;
        config.error = inputOptions.error;
        return config;
    }
    if (memoryOptions.command == memory::MemoryCommand::Help ||
        inputOptions.mode == input::InputRunMode::Help)
    {
        config.command = ApplicationCommand::Help;
        return config;
    }

    switch (memoryOptions.command)
    {
    case memory::MemoryCommand::Replay:
        config.command = ApplicationCommand::Replay;
        return config;
    case memory::MemoryCommand::MemoryTests:
        config.command = ApplicationCommand::MemoryTests;
        return config;
    case memory::MemoryCommand::RuntimeTests:
        config.command = ApplicationCommand::RuntimeTests;
        return config;
    case memory::MemoryCommand::AllTests:
        config.command = ApplicationCommand::AllTests;
        return config;
    case memory::MemoryCommand::Application:
        break;
    case memory::MemoryCommand::Help:
    case memory::MemoryCommand::Invalid:
        break;
    }

    switch (inputOptions.mode)
    {
    case input::InputRunMode::UnitTests:
        config.command = ApplicationCommand::InputTests;
        break;
    case input::InputRunMode::Diagnostic:
        config.command = ApplicationCommand::InputDiagnostic;
        break;
    case input::InputRunMode::Application:
        config.command = ApplicationCommand::Run;
        break;
    case input::InputRunMode::Help:
        config.command = ApplicationCommand::Help;
        break;
    case input::InputRunMode::Invalid:
        config.command = ApplicationCommand::Invalid;
        break;
    }
    return config;
}

void printApplicationHelp()
{
    input::printInputHelp();
    memory::printMemoryHelp();
    std::cout
        << "  tmz.exe runtime-tests\n"
        << "  tmz.exe all-tests\n";
}

Application::Application(ApplicationConfig config)
    : config_(std::move(config))
{
}

Application::~Application()
{
    shutdown();
}

int Application::run()
{
    try
    {
        return runCommand();
    }
    catch (const std::exception& exception)
    {
        std::cerr << "[APP][FAIL] unhandled exception: " << exception.what() << '\n';
        shutdown();
        return 1;
    }
    catch (...)
    {
        std::cerr << "[APP][FAIL] unhandled non-standard exception\n";
        shutdown();
        return 1;
    }
}

int Application::runCommand()
{
    switch (config_.command)
    {
    case ApplicationCommand::Help:
        printApplicationHelp();
        return 0;
    case ApplicationCommand::Invalid:
        std::cerr << "[APP][FAIL] command-line error: " << config_.error << '\n';
        printApplicationHelp();
        return 2;
    case ApplicationCommand::InputTests:
        return input::runInputUnitTests();
    case ApplicationCommand::InputDiagnostic:
    {
        input::InputCliOptions options;
        options.mode = input::InputRunMode::Diagnostic;
        options.config = config_.input;
        return input::runInputDiagnostic(options);
    }
    case ApplicationCommand::MemoryTests:
        return memory::runMemoryUnitTests();
    case ApplicationCommand::RuntimeTests:
        return runRuntimeUnitTests();
    case ApplicationCommand::AllTests:
    {
        const int inputResult = input::runInputUnitTests();
        const int memoryResult = memory::runMemoryUnitTests();
        const int runtimeResult = runRuntimeUnitTests();
        const int replayResult = memory::runProductionReplayIntegrationTests();
        return inputResult == 0 && memoryResult == 0 && runtimeResult == 0 &&
            replayResult == 0 ? 0 : 1;
    }
    case ApplicationCommand::Replay:
    {
        memory::MemoryCliOptions options;
        options.command = memory::MemoryCommand::Replay;
        options.config = config_.memory;
        return memory::runReplayDiagnostic(options);
    }
    case ApplicationCommand::Run:
        break;
    }

    if (!initialize())
    {
        shutdown();
        return 1;
    }

    const int result = runMainLoop();
    shutdown();
    return result;
}

bool Application::initialize()
{
    shutdownComplete_ = false;
    sdk_validation::RuntimeValidator::printStaticLayoutValidation();

    memory::MemoryReaderFactoryResult memoryResult =
        memory::createMemoryReader(config_.memory);
    if (!memoryResult.ok())
    {
        std::cerr << "[APP][FAIL] memory backend "
                  << memory::toString(config_.memory.backend)
                  << " error=" << memory::toString(memoryResult.status.error)
                  << " bytes=" << memoryResult.status.bytesRead;
        if (!memoryResult.status.detail.empty())
            std::cerr << " (" << memoryResult.status.detail << ")";
        std::cerr << '\n';
        return false;
    }
    memory_ = std::move(memoryResult.reader);

    input_ = std::make_unique<input::InputManager>();
    if (!input_->initialize(config_.input))
    {
        const input::InputBackendStatus status = input_->status();
        std::cerr << "[APP][FAIL] input backend " << status.backend
                  << " state=" << input::toString(status.state)
                  << " detail=" << status.detail << '\n';
        return false;
    }

    context_ = std::make_unique<RuntimeContext>(*memory_,
        config_.memory.vmm.processName);
    state_ = std::make_unique<runtime_state::RuntimeState>();
    workers_ = std::make_unique<WorkerGroup>();
    const bool workersStarted = workers_->start({
        [this](WorkerControl& control) {
            getAllDataloop(*context_, *state_, control);
        },
        [this](WorkerControl& control) {
            getMatrix(*context_, *state_, control);
        },
        [this](WorkerControl& control) {
            keydown_Loop(context_->memory, *state_, control);
        },
        [this](WorkerControl& control) {
            Aimbot(*state_, *input_, control);
        },
    });
    if (!workersStarted)
    {
        std::cerr << "[APP][FAIL] worker group startup\n";
        return false;
    }

    std::cout << "[APP][PASS] initialized memory="
              << memory::toString(config_.memory.backend)
              << " input=" << input::toString(config_.input.backend)
              << " workers=" << workers_->status().workerCount << '\n';
    return true;
}

int Application::runMainLoop()
{
    runGraphicsInterface();
    return 0;
}

void Application::runGraphicsInterface()
{
    const runtime_state::ScreenMetrics screen = runtime_state::queryScreenMetrics();
    const unsigned int screenWidth = static_cast<unsigned int>(
        (std::max)(1.0, screen.width));
    const unsigned int screenHeight = static_cast<unsigned int>(
        (std::max)(1.0, screen.height));
    sf::RenderWindow window(sf::VideoMode(screenWidth, screenHeight),
        "TheFinals", sf::Style::None);
    window.setFramerateLimit(144);
    ImGui::SFML::Init(window);
    Menu::loadTheme();

    sf::Clock deltaClock;
    while (window.isOpen())
    {
        sf::Event event;
        while (window.pollEvent(event))
        {
            ImGui::SFML::ProcessEvent(window, event);
            if (event.type == sf::Event::Closed)
                window.close();
        }

        ImGui::SFML::Update(window, deltaClock.restart());
        keyCheck();
        state_->refreshScreenMetrics();
        window.clear(sf::Color::Black);
        cheat(*context_, *state_);
        Menu::render();
        if (Menu::isGUIVisible)
            Console::i().render();

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 5.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,
            ImVec4(43.f / 255.f, 43.f / 255.f, 43.f / 255.f, 100.f / 255.f));
        ImGui::RenderNotifications();
        ImGui::PopStyleVar(1);
        ImGui::PopStyleColor(1);
        ImGui::SFML::Render(window);
        window.display();
    }

    ImGui::SFML::Shutdown();
}

void Application::printDiagnostics() const
{
    std::cout << "[APP] final diagnostics\n";
    if (memory_ && context_)
        memory::printMemoryDiagnostics(*memory_, std::cout, context_->moduleName);
    if (input_)
    {
        const input::InputBackendStatus status = input_->status();
        std::cout << "[INPUT] backend=" << status.backend
                  << " state=" << input::toString(status.state)
                  << " connected=" << (input_->isConnected() ? "yes" : "no") << '\n';
    }
    if (workers_)
    {
        const WorkerGroupStatus status = workers_->status();
        std::cout << "[WORKER] count=" << status.workerCount
                  << " started=" << (status.started ? "yes" : "no")
                  << " stop_requested=" << (status.stopRequested ? "yes" : "no")
                  << " exceptions=" << status.taskExceptions << '\n';
    }
}

void Application::shutdown() noexcept
{
    if (shutdownComplete_)
        return;
    if (!workers_ && !context_ && !state_ && !input_ && !memory_)
    {
        shutdownComplete_ = true;
        return;
    }

    if (workers_)
    {
        workers_->requestStop();
        workers_->join();
    }

    printDiagnostics();
    context_.reset();
    state_.reset();

    if (input_)
        input_->shutdown();
    input_.reset();
    memory_.reset();
    workers_.reset();
    shutdownComplete_ = true;
}
