#pragma once

#include "input/input_manager.hpp"
#include "mem.hpp"
#include "runtime_state.hpp"
#include "worker_group.hpp"

#include "../AimAssist.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>

inline bool is_key_down(const runtime_state::InputState& state, std::uint8_t vk)
{
    const std::size_t byteIndex = (static_cast<std::size_t>(vk) * 2U) / 8U;
    const std::uint8_t mask = static_cast<std::uint8_t>(1U << ((vk % 4U) * 2U));
    return byteIndex < state.keyStateBitmap.size() &&
        (state.keyStateBitmap[byteIndex] & mask) != 0;
}

inline void keydown_Loop(memory::IMemoryReader& memory,
    runtime_state::RuntimeState& state, WorkerControl& control)
{
    std::array<std::uint8_t, 256 * 2 / 8> previous{};
    while (!control.stopRequested())
    {
        const auto result = memory.readKeyboardState();
        if (!result.ok())
        {
            state.updateInput([](runtime_state::InputState& next) {
                next.leftKey = 0;
                next.rightKey = 0;
            });
            (void)control.waitFor(std::chrono::milliseconds(100));
            continue;
        }

        const auto current = result.value;
        state.updateInput([&previous, &current](runtime_state::InputState& next) {
            for (std::size_t vk = 0; vk < 256; ++vk)
            {
                const std::size_t byteIndex = (vk * 2U) / 8U;
                const std::uint8_t mask = static_cast<std::uint8_t>(1U << ((vk % 4U) * 2U));
                if ((current[byteIndex] & mask) != 0 &&
                    (previous[byteIndex] & mask) == 0)
                {
                    next.keyStateRecentBitmap[vk / 8U] |=
                        static_cast<std::uint8_t>(1U << (vk % 8U));
                }
            }
            next.keyStateBitmap = current;
            next.leftKey = is_key_down(next, 0x1) ? 1 : 0;
            next.rightKey = is_key_down(next, 0x2) ? 1 : 0;
            previous = current;
        });

        if (control.waitFor(std::chrono::milliseconds(10)))
            break;
    }
}

inline void MoveMouseTo(input::InputManager& input,
    const runtime_state::ScreenMetrics& metrics,
    int targetX, int targetY, float speed)
{
    if (!metrics.valid || metrics.width <= 0.0 || metrics.height <= 0.0)
        return;

    const int x1 = targetX - static_cast<int>(metrics.width / 2.0);
    const int y1 = targetY - static_cast<int>(metrics.height / 2.0);
    const float aimSensitive = 1.0f + (speed / 100.0f);
    const int adjustedX = x1 - static_cast<int>(static_cast<float>(x1) / aimSensitive);
    const int adjustedY = y1 - static_cast<int>(static_cast<float>(y1) / aimSensitive);
    (void)input.moveRelative(adjustedX, adjustedY);
}

inline void Aimbot(runtime_state::RuntimeState& state,
    input::InputManager& input, WorkerControl& control)
{
    while (!control.stopRequested())
    {
        if (control.waitFor(std::chrono::milliseconds(10)))
            break;

        const auto game = state.gameSnapshot();
        const auto render = state.renderSnapshot();
        const auto inputState = state.inputState();
        const auto metrics = state.screenMetrics();
        if (!game || !render || !inputState || !metrics || !inputState->rightKey)
            continue;

        int selectedPlayerIndex = -1;
        float distanceToSight = 0.0f;
        float maxAimDistance = 100000.0f;
        const int count = (std::min)(game->playerListCount,
            static_cast<std::int32_t>(runtime_state::kMaxTrackedPlayers));
        for (int listIndex = 0; listIndex < count; ++listIndex)
        {
            const int index = game->playerIndices[static_cast<std::size_t>(listIndex)];
            if (index < 0 || index >= static_cast<int>(runtime_state::kMaxTrackedPlayers))
                continue;

            const auto& player = game->players[static_cast<std::size_t>(index)];
            const auto& renderPlayer = render->players[static_cast<std::size_t>(index)];
            if (static_cast<int>(player.distance) > AimAssist::i().disss->x)
            {
                continue;
            }

            distanceToSight = static_cast<float>(std::sqrt(
                std::pow(renderPlayer.head[1].x - metrics->width / 2.0, 2.0) +
                std::pow(renderPlayer.head[1].y - metrics->height / 2.0, 2.0)));
            if (!renderPlayer.drawn)
                continue;
            if (distanceToSight >= 0.0f && distanceToSight < AimAssist::i().fov->x &&
                distanceToSight < maxAimDistance)
            {
                maxAimDistance = distanceToSight;
                if (renderPlayer.head[1].x + renderPlayer.head[1].y <=
                    metrics->width + metrics->height)
                {
                    selectedPlayerIndex = index;
                }
            }
        }

        if (selectedPlayerIndex != -1)
        {
            MoveMouseTo(input, *metrics,
                static_cast<int>(render->players[static_cast<std::size_t>(selectedPlayerIndex)].head[1].x),
                static_cast<int>(render->players[static_cast<std::size_t>(selectedPlayerIndex)].head[1].y),
                static_cast<float>(AimAssist::i().reactTime->x));
        }
    }
}
