#pragma once

#include "backends.hpp"

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace input {

class InputManager
{
public:
    InputManager() = default;
    ~InputManager();

    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    bool initialize(const InputBackendConfig& config);
    bool initialize(std::unique_ptr<IInputBackend> backend);
    void shutdown();

    // Enqueues at most one coalesced relative command.  The return value
    // means the command was accepted by the input subsystem, not that the
    // device has already acknowledged it.
    bool moveRelative(std::int32_t dx, std::int32_t dy);

    [[nodiscard]] bool isConnected() const;
    [[nodiscard]] InputCapabilities capabilities() const;
    [[nodiscard]] InputBackendStatus status() const;

    // Used by deterministic unit tests and diagnostics to wait for the
    // single writer to drain the current coalesced command.
    [[nodiscard]] bool waitUntilIdle(std::chrono::milliseconds timeout) const;

private:
    void writerLoop();

    mutable std::mutex mutex_;
    mutable std::condition_variable idleCondition_;
    std::condition_variable workCondition_;
    std::unique_ptr<IInputBackend> backend_;
    CoalescingMoveQueue queue_;
    std::thread writer_;
    bool stopRequested_{true};
    bool inFlight_{};
};

[[nodiscard]] InputManager& globalInput();
bool initializeGlobalInput(const InputBackendConfig& config);
void shutdownGlobalInput();

} // namespace input
