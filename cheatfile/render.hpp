#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <imgui.h>
#include <WinUser.h>

#include "runtime_state.hpp"

inline void DrawRect(int x, int y, int w, int h, ImColor color, int thickness)
{
    ImGui::GetBackgroundDrawList()->AddRect(
        ImVec2(static_cast<float>(x), static_cast<float>(y)),
        ImVec2(static_cast<float>(x + w), static_cast<float>(y + h)),
        color, 0.0f, 0, static_cast<float>(thickness));
}

inline void DrawPlayerBox(int headCenterX, int headCenterY, int boxWidth, int boxHeight,
    ImColor color, int thickness)
{
    const int x = headCenterX - boxWidth / 2;
    const int y = headCenterY;
    DrawRect(x, y, boxWidth, boxHeight, color, thickness);
}

inline void ShowFPS()
{
    const int fps = static_cast<int>(ImGui::GetIO().Framerate);
    const std::string text = "FPS: " + std::to_string(fps);
    ImGui::GetBackgroundDrawList()->AddText(ImVec2(10.0f, 10.0f),
        ImColor(255, 0, 255, 255), text.c_str());
}

class HealthBar
{
private:
    using TimePoint = std::chrono::steady_clock::time_point;

    static ImColor Mix(ImColor first, ImColor second, float t)
    {
        t = (std::clamp)(t, 0.0f, 1.0f);
        ImVec4 value{};
        value.x = t * first.Value.x + (1.0f - t) * second.Value.x;
        value.y = t * first.Value.y + (1.0f - t) * second.Value.y;
        value.z = t * first.Value.z + (1.0f - t) * second.Value.z;
        value.w = first.Value.w;
        return ImColor(value);
    }

    float latestBackupHealth{};
    bool showingBackupHealth{};
    TimePoint backupHealthTimePoint{};

public:
    void DrawHealthBar_Horizontal(float maxHealth, float currentHealth, ImVec2 pos, ImVec2 size)
    {
        if (!std::isfinite(maxHealth) || !std::isfinite(currentHealth) || maxHealth <= 0.0f)
            return;

        const float proportion = (std::clamp)(currentHealth / maxHealth, 0.0f, 1.0f);
        const float width = size.x * proportion;
        const ImColor background(90, 90, 90, 220);
        const ImColor frame(45, 45, 45, 220);
        const ImColor first(96, 246, 113, 220);
        const ImColor second(247, 214, 103, 220);
        const ImColor third(255, 95, 95, 220);
        ImColor color = proportion > 0.5f
            ? Mix(first, second, std::pow(proportion, 2.5f) * 3.0f - 1.0f)
            : Mix(second, third, std::pow(proportion, 2.5f) * 4.0f);

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), background, 5.0f);
        drawList->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + size.y), color, 5.0f);
        drawList->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), frame, 5.0f, 0, 1.0f);
    }

    void DrawHealthBar_Vertical(float maxHealth, float currentHealth, ImVec2 pos, ImVec2 size)
    {
        if (!std::isfinite(maxHealth) || !std::isfinite(currentHealth) || maxHealth <= 0.0f)
            return;

        const float proportion = (std::clamp)(currentHealth / maxHealth, 0.0f, 1.0f);
        const float height = size.y * proportion;
        const ImColor background(90, 90, 90, 220);
        const ImColor frame(45, 45, 45, 220);
        const ImColor first(96, 246, 113, 220);
        const ImColor second(247, 214, 103, 220);
        const ImColor third(255, 95, 95, 220);
        ImColor color = proportion > 0.5f
            ? Mix(first, second, std::pow(proportion, 2.5f) * 3.0f - 1.0f)
            : Mix(second, third, std::pow(proportion, 2.5f) * 4.0f);

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), background, 5.0f);
        drawList->AddRectFilled(ImVec2(pos.x, pos.y + size.y - height),
            ImVec2(pos.x + size.x, pos.y + size.y), color, 5.0f);
        drawList->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), frame, 5.0f, 0, 1.0f);
    }
};

struct RenderTransientState
{
    std::map<DWORD, HealthBar> healthBars;
    float rainbow{};
};

inline void DrawHealthBar(RenderTransientState& state, DWORD sign,
    float maxHealth, float currentHealth,
    ImVec2 pos, ImVec2 size, bool horizontal)
{
    if (!std::isfinite(maxHealth) || !std::isfinite(currentHealth) || maxHealth <= 0.0f)
        return;

    HealthBar& bar = state.healthBars[sign];
    if (horizontal)
        bar.DrawHealthBar_Horizontal(maxHealth, currentHealth, pos, size);
    else
        bar.DrawHealthBar_Vertical(maxHealth, currentHealth, pos, size);
}

inline void drawFov(float radius, const runtime_state::ScreenMetrics& screen)
{
    if (!screen.valid || !std::isfinite(radius) || radius <= 0.0f)
        return;
    const float width = static_cast<float>(screen.width);
    const float height = static_cast<float>(screen.height);
    ImGui::GetBackgroundDrawList()->AddCircle(ImVec2(width / 2.0f, height / 2.0f), radius,
        IM_COL32(255, 0, 0, 255));
}

inline void DrawFilledRect2(int x, int y, int w, int h, ImColor color)
{
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(static_cast<float>(x), static_cast<float>(y)),
        ImVec2(static_cast<float>(x + w), static_cast<float>(y + h)), color, 0.0f, 0);
}

inline void DrawNormalBox(int x, int y, int w, int h, int borderPx, ImColor color)
{
    DrawFilledRect2(x, y, w, borderPx, color);
    DrawFilledRect2(x, y + h - borderPx, w, borderPx, color);
    DrawFilledRect2(x, y, borderPx, h, color);
    DrawFilledRect2(x + w - borderPx, y, borderPx, h, color);
}

inline void Drawplayerinfo(int x, int y, int w, int h, ImColor color, int thickness,
    int i, float health, float maxHealth, int teamId, ImDrawList* drawList,
    RenderTransientState& state)
{
    if (drawList == nullptr)
        return;
    drawList->AddRect(ImVec2(static_cast<float>(x), static_cast<float>(y)),
        ImVec2(static_cast<float>(w), static_cast<float>(h)), color, 0.0f, 0,
        static_cast<float>(thickness));
    DrawHealthBar(state, static_cast<DWORD>(i), maxHealth, health,
        ImVec2(static_cast<float>(x - 6), static_cast<float>(y)),
        ImVec2(4.0f, static_cast<float>(h)), false);

    char teamText[32]{};
    sprintf_s(teamText, "Team %d", teamId);
    drawList->AddText(ImVec2(static_cast<float>(x - 20), static_cast<float>(y - 20)),
        IM_COL32(255, 0, 255, 255), teamText);
}

inline ImColor GetRainbowColor(float speed, float& rainbow, float alpha = 255.0f)
{
    rainbow += speed;
    if (rainbow > 1.0f)
        rainbow -= 1.0f;
    ImVec4 color = ImColor::HSV(rainbow, 0.6f, 0.6f);
    color.w = alpha / 255.0f;
    return ImColor(color);
}

inline void RenderRainbowBox(RenderTransientState& state, ImDrawList* drawList,
    const ImVec2& boxPos, const ImVec2& boxSize, float thickness, float speed)
{
    if (drawList == nullptr)
        return;
    const ImColor color = GetRainbowColor(speed, state.rainbow);
    drawList->AddRect(boxPos, ImVec2(boxPos.x + boxSize.x, boxPos.y + boxSize.y),
        color, 0.0f, 0, thickness);
}

inline void AddColoredRect(ImDrawList* drawList, const ImVec2& boxPos,
    const ImVec2& boxSize, const ImVec4* color, float thickness)
{
    if (drawList == nullptr || color == nullptr)
        return;
    drawList->AddRect(boxPos, ImVec2(boxPos.x + boxSize.x, boxPos.y + boxSize.y),
        ImGui::ColorConvertFloat4ToU32(*color), 0.0f, 0, thickness);
}

inline void AddColoredLine(ImDrawList* drawList, const ImVec2& from,
    const ImVec2& to, const ImVec4* color, float thickness)
{
    if (drawList == nullptr || color == nullptr)
        return;
    drawList->AddLine(from, to, ImGui::ColorConvertFloat4ToU32(*color), thickness);
}

inline void AddColoredText(ImDrawList* drawList, const ImVec2& textPos,
    const ImVec4* color, const char* text)
{
    if (drawList == nullptr || color == nullptr || text == nullptr)
        return;
    drawList->AddText(textPos, ImGui::ColorConvertFloat4ToU32(*color), text);
}
