#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace input {

enum class InputBackendKind
{
    None,
    Mock,
    Makcu,
    Kmbox,
};

enum class InputBackendState
{
    Disconnected,
    Connecting,
    Ready,
    Error,
};

[[nodiscard]] inline const char* toString(InputBackendKind kind) noexcept
{
    switch (kind)
    {
    case InputBackendKind::None: return "none";
    case InputBackendKind::Mock: return "mock";
    case InputBackendKind::Makcu: return "makcu";
    case InputBackendKind::Kmbox: return "kmbox";
    }
    return "unknown";
}

[[nodiscard]] inline const char* toString(InputBackendState state) noexcept
{
    switch (state)
    {
    case InputBackendState::Disconnected: return "Disconnected";
    case InputBackendState::Connecting: return "Connecting";
    case InputBackendState::Ready: return "Ready";
    case InputBackendState::Error: return "Error";
    }
    return "Unknown";
}

struct InputCapabilities
{
    bool relativeMove{};
    bool buttons{};
    bool wheel{};

    // The supplied MAKCU/KMBox sources do not establish a device-side
    // movement range.  The serial backends therefore expose the complete
    // int32 range instead of inventing a narrower limit.
    std::int32_t minDx{(std::numeric_limits<std::int32_t>::min)()};
    std::int32_t maxDx{(std::numeric_limits<std::int32_t>::max)()};
    std::int32_t minDy{(std::numeric_limits<std::int32_t>::min)()};
    std::int32_t maxDy{(std::numeric_limits<std::int32_t>::max)()};
};

struct InputBackendStatus
{
    InputBackendState state{InputBackendState::Disconnected};
    std::string backend{"none"};
    std::string detail;
    std::string identity;
    bool transportConnected{};
};

struct SerialConfig
{
    // Empty by default: a COM port must be supplied at runtime for serial
    // backends.  This intentionally avoids a hardcoded device selection.
    std::string port;
    std::uint32_t baudRate{115200};
    std::chrono::milliseconds readTimeout{100};
    std::chrono::milliseconds writeTimeout{1000};
};

struct InputBackendConfig
{
    InputBackendKind backend{InputBackendKind::None};
    SerialConfig serial{};
    bool queryIdentity{true};
    bool suppressEcho{};
    bool autoReconnect{true};
    std::chrono::milliseconds reconnectInterval{1000};
};

struct RelativeMove
{
    std::int32_t dx{};
    std::int32_t dy{};
};

[[nodiscard]] inline std::int32_t clampComponent(
    std::int64_t value,
    std::int32_t minimum,
    std::int32_t maximum) noexcept
{
    if (minimum > maximum)
        return 0;
    if (value < minimum)
        return minimum;
    if (value > maximum)
        return maximum;
    return static_cast<std::int32_t>(value);
}

[[nodiscard]] inline RelativeMove clampMove(
    RelativeMove move,
    const InputCapabilities& capabilities) noexcept
{
    return {
        clampComponent(move.dx, capabilities.minDx, capabilities.maxDx),
        clampComponent(move.dy, capabilities.minDy, capabilities.maxDy),
    };
}

// A one-slot queue is enough for relative motion.  New commands are merged
// into the pending command, so producer speed cannot create unbounded serial
// backlog or stale movement bursts.
class CoalescingMoveQueue
{
public:
    bool push(RelativeMove move, const InputCapabilities& capabilities) noexcept
    {
        if (!capabilities.relativeMove)
            return false;

        move = clampMove(move, capabilities);
        if (!pending_)
        {
            pendingMove_ = move;
            pending_ = true;
            return true;
        }

        pendingMove_.dx = clampComponent(
            static_cast<std::int64_t>(pendingMove_.dx) + move.dx,
            capabilities.minDx,
            capabilities.maxDx);
        pendingMove_.dy = clampComponent(
            static_cast<std::int64_t>(pendingMove_.dy) + move.dy,
            capabilities.minDy,
            capabilities.maxDy);
        return true;
    }

    bool pop(RelativeMove& move) noexcept
    {
        if (!pending_)
            return false;
        move = pendingMove_;
        pendingMove_ = {};
        pending_ = false;
        return true;
    }

    void clear() noexcept
    {
        pendingMove_ = {};
        pending_ = false;
    }

    [[nodiscard]] bool hasPending() const noexcept { return pending_; }

private:
    RelativeMove pendingMove_{};
    bool pending_{};
};

// Converts fractional application movement into integral device commands
// while preserving the fractional residual for the next command.
class RelativeMoveQuantizer
{
public:
    [[nodiscard]] RelativeMove quantize(double dx, double dy) noexcept
    {
        return {quantizeOne(dx, residualX_), quantizeOne(dy, residualY_)};
    }

private:
    static std::int32_t quantizeOne(double value, double& residual) noexcept
    {
        if (!std::isfinite(value))
            return 0;

        const double total = value + residual;
        const double integral = std::trunc(total);
        const double minimum = static_cast<double>((std::numeric_limits<std::int32_t>::min)());
        const double maximum = static_cast<double>((std::numeric_limits<std::int32_t>::max)());
        if (integral <= minimum)
        {
            residual = 0.0;
            return (std::numeric_limits<std::int32_t>::min)();
        }
        if (integral >= maximum)
        {
            residual = 0.0;
            return (std::numeric_limits<std::int32_t>::max)();
        }

        const auto result = static_cast<std::int32_t>(integral);
        residual = total - integral;
        return result;
    }

    double residualX_{};
    double residualY_{};
};

} // namespace input
