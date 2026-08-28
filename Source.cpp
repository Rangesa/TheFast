#include "imgui.h"
#include "imgui-SFML.h"
#include "util/Obf.hpp"

#include <SFML/Graphics.hpp>
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/Event.hpp>

#include "menu/Fonts.hpp"
#include "menu/Menu.hpp"
#include "menu/Console.hpp"
#include "ModuleManager.hpp"

#include <Windows.h>
#include "menu/imgui_notify.h"
#include "cheatfile/cheat.hpp"
#include "cheatfile/input/input_cli.hpp"
#include "cheatfile/input/input_manager.hpp"
#include "cheatfile/input/input_tests.hpp"

bool show_demo_window = true;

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

void runGraphicsInterface()
{
    const auto desktopMode = sf::VideoMode::getDesktopMode();
    (void)desktopMode;
    const unsigned int screenWidth3 = static_cast<unsigned int>(GetSystemMetrics(SM_CXSCREEN));
    const unsigned int screenHeight3 = static_cast<unsigned int>(GetSystemMetrics(SM_CYSCREEN));
    sf::RenderWindow window(sf::VideoMode(screenWidth3, screenHeight3), "TheFinals", sf::Style::None);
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
        window.clear(sf::Color::Black);
        cheat();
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

int main(int argc, char** argv)
{
    const input::InputCliOptions inputOptions = input::parseInputCommandLine(argc, argv);
    if (inputOptions.mode == input::InputRunMode::Help)
    {
        input::printInputHelp();
        return 0;
    }
    if (inputOptions.mode == input::InputRunMode::Invalid)
    {
        std::cerr << "Input command-line error: " << inputOptions.error << "\n";
        input::printInputHelp();
        return 2;
    }
    if (inputOptions.mode == input::InputRunMode::UnitTests)
        return input::runInputUnitTests();
    if (inputOptions.mode == input::InputRunMode::Diagnostic)
        return input::runInputDiagnostic(inputOptions);

    sdk_validation::RuntimeValidator::printStaticLayoutValidation();

    if (!input::initializeGlobalInput(inputOptions.config))
    {
        const input::InputBackendStatus status = input::globalInput().status();
        std::cout << "[FAIL] input backend " << status.backend
                  << " state=" << input::toString(status.state)
                  << " detail=" << status.detail << "\n";
    }
    else
    {
        const input::InputBackendStatus status = input::globalInput().status();
        std::cout << "[PASS] input backend " << status.backend
                  << " state=" << input::toString(status.state) << "\n";
    }

    std::thread aimThread(Aimbot);
    aimThread.detach();

    std::thread guiThread(runGraphicsInterface);
    guiThread.join();
    return 0;
}
