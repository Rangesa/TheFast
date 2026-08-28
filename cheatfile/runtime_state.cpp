#include "runtime_state.hpp"

#include <Windows.h>

namespace runtime_state
{
    ScreenMetrics queryScreenMetrics() noexcept
    {
        const int width = GetSystemMetrics(SM_CXSCREEN);
        const int height = GetSystemMetrics(SM_CYSCREEN);
        ScreenMetrics result{};
        result.width = static_cast<double>(width);
        result.height = static_cast<double>(height);
        result.centerX = width / 2;
        result.centerY = height / 2;
        result.valid = width > 0 && height > 0;
        return result;
    }

    RuntimeState::RuntimeState()
        : screen_(queryScreenMetrics())
    {
    }
}
