#pragma once

#include "input_types.hpp"
#include "transport.hpp"

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace input {

class IInputBackend
{
public:
    virtual ~IInputBackend() = default;

    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
    [[nodiscard]] virtual bool isConnected() const = 0;
    virtual bool moveRelative(std::int32_t dx, std::int32_t dy) = 0;
    [[nodiscard]] virtual InputCapabilities capabilities() const = 0;
    [[nodiscard]] virtual InputBackendStatus status() const = 0;

    // Called by InputManager on its service thread.  It is intentionally
    // separate from movement so reconnect attempts do not require a producer
    // to keep sending stale commands.
    virtual void service() = 0;
};

class NullInputBackend final : public IInputBackend
{
public:
    bool initialize() override;
    void shutdown() override;
    [[nodiscard]] bool isConnected() const override;
    bool moveRelative(std::int32_t dx, std::int32_t dy) override;
    [[nodiscard]] InputCapabilities capabilities() const override;
    [[nodiscard]] InputBackendStatus status() const override;
    void service() override;

private:
    mutable std::mutex mutex_;
    InputBackendStatus status_{};
};

class MockInputBackend final : public IInputBackend
{
public:
    [[nodiscard]] static InputCapabilities defaultCapabilities();
    explicit MockInputBackend(InputCapabilities capabilities = defaultCapabilities());

    bool initialize() override;
    void shutdown() override;
    [[nodiscard]] bool isConnected() const override;
    bool moveRelative(std::int32_t dx, std::int32_t dy) override;
    [[nodiscard]] InputCapabilities capabilities() const override;
    [[nodiscard]] InputBackendStatus status() const override;
    void service() override;

    void disconnect();
    void setMoveFailure(bool value);
    void clearMoves();
    [[nodiscard]] std::vector<RelativeMove> moves() const;

private:
    mutable std::mutex mutex_;
    InputCapabilities capabilities_{};
    InputBackendStatus status_{};
    bool moveFailure_{};
    std::vector<RelativeMove> moves_;
};

// Shared lifecycle and transport policy.  Device-specific command syntax and
// handshake logic remain in MakcuBackend/KmboxBackend below.
class TransportInputBackend : public IInputBackend
{
public:
    bool initialize() override;
    void shutdown() override;
    [[nodiscard]] bool isConnected() const override;
    bool moveRelative(std::int32_t dx, std::int32_t dy) override;
    [[nodiscard]] InputCapabilities capabilities() const override;
    [[nodiscard]] InputBackendStatus status() const override;
    void service() override;

protected:
    TransportInputBackend(
        std::string backendName,
        InputCapabilities capabilities,
        InputBackendConfig config,
        std::unique_ptr<ITransport> transport);
    ~TransportInputBackend() override = default;

    [[nodiscard]] virtual bool handshakeLocked() = 0;
    [[nodiscard]] virtual std::string serializeMove(RelativeMove move) const = 0;
    virtual void shutdownDeviceLocked();

    [[nodiscard]] bool connectLocked();

    [[nodiscard]] bool writeCommandLocked(const std::string& command);
    [[nodiscard]] bool readResponseLocked(std::string& response,
        std::chrono::milliseconds timeout);
    void setFailureLocked(InputBackendState state, std::string detail);

    mutable std::mutex mutex_;
    std::unique_ptr<ITransport> transport_;
    InputBackendConfig config_{};
    InputCapabilities capabilities_{};
    InputBackendStatus status_{};
    std::chrono::steady_clock::time_point nextReconnectAttempt_{};
};

class MakcuBackend final : public TransportInputBackend
{
public:
    explicit MakcuBackend(InputBackendConfig config = {},
        std::unique_ptr<ITransport> transport = nullptr);

    [[nodiscard]] std::string identity() const;

protected:
    [[nodiscard]] bool handshakeLocked() override;
    [[nodiscard]] std::string serializeMove(RelativeMove move) const override;
    void shutdownDeviceLocked() override;
};

class KmboxBackend final : public TransportInputBackend
{
public:
    explicit KmboxBackend(InputBackendConfig config = {},
        std::unique_ptr<ITransport> transport = nullptr);

protected:
    [[nodiscard]] bool handshakeLocked() override;
    [[nodiscard]] std::string serializeMove(RelativeMove move) const override;
};

[[nodiscard]] std::unique_ptr<IInputBackend> makeInputBackend(
    const InputBackendConfig& config,
    std::unique_ptr<ITransport> transport = nullptr);

} // namespace input
