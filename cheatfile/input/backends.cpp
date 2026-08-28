#include "backends.hpp"

#include "kmbox_protocol.hpp"
#include "makcu_protocol.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <utility>

namespace input {

namespace {

[[nodiscard]] InputCapabilities serialMoveCapabilities()
{
    InputCapabilities capabilities{};
    capabilities.relativeMove = true;
    return capabilities;
}

void setDisconnected(InputBackendStatus& status, const char* detail)
{
    status.state = InputBackendState::Disconnected;
    status.detail = detail;
    status.transportConnected = false;
}

} // namespace

bool NullInputBackend::initialize()
{
    std::lock_guard<std::mutex> lock(mutex_);
    status_.state = InputBackendState::Ready;
    status_.backend = "none";
    status_.detail = "no-op backend; no input is transmitted";
    status_.identity.clear();
    status_.transportConnected = false;
    return true;
}

void NullInputBackend::shutdown()
{
    std::lock_guard<std::mutex> lock(mutex_);
    setDisconnected(status_, "shutdown");
}

bool NullInputBackend::isConnected() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return status_.state == InputBackendState::Ready;
}

bool NullInputBackend::moveRelative(std::int32_t dx, std::int32_t dy)
{
    (void)dx;
    (void)dy;
    return true;
}

InputCapabilities NullInputBackend::capabilities() const
{
    return {};
}

InputBackendStatus NullInputBackend::status() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

void NullInputBackend::service()
{
}

MockInputBackend::MockInputBackend(InputCapabilities capabilities)
    : capabilities_(capabilities)
{
    status_.backend = "mock";
}

InputCapabilities MockInputBackend::defaultCapabilities()
{
    InputCapabilities capabilities{};
    capabilities.relativeMove = true;
    return capabilities;
}

bool MockInputBackend::initialize()
{
    std::lock_guard<std::mutex> lock(mutex_);
    status_.state = InputBackendState::Ready;
    status_.backend = "mock";
    status_.detail = "in-memory backend";
    status_.identity = "mock";
    status_.transportConnected = true;
    return true;
}

void MockInputBackend::shutdown()
{
    std::lock_guard<std::mutex> lock(mutex_);
    setDisconnected(status_, "shutdown");
}

bool MockInputBackend::isConnected() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return status_.state == InputBackendState::Ready;
}

bool MockInputBackend::moveRelative(std::int32_t dx, std::int32_t dy)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state != InputBackendState::Ready)
        return false;
    if (!capabilities_.relativeMove)
        return false;
    if (moveFailure_)
    {
        status_.state = InputBackendState::Error;
        status_.detail = "mock movement failure";
        return false;
    }
    moves_.push_back(clampMove({dx, dy}, capabilities_));
    return true;
}

InputCapabilities MockInputBackend::capabilities() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return capabilities_;
}

InputBackendStatus MockInputBackend::status() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

void MockInputBackend::service()
{
}

void MockInputBackend::disconnect()
{
    std::lock_guard<std::mutex> lock(mutex_);
    setDisconnected(status_, "mock disconnect");
}

void MockInputBackend::setMoveFailure(bool value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    moveFailure_ = value;
}

void MockInputBackend::clearMoves()
{
    std::lock_guard<std::mutex> lock(mutex_);
    moves_.clear();
}

std::vector<RelativeMove> MockInputBackend::moves() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return moves_;
}

TransportInputBackend::TransportInputBackend(
    std::string backendName,
    InputCapabilities capabilities,
    InputBackendConfig config,
    std::unique_ptr<ITransport> transport)
    : transport_(std::move(transport)),
      config_(std::move(config)),
      capabilities_(capabilities)
{
    status_.backend = std::move(backendName);
    nextReconnectAttempt_ = std::chrono::steady_clock::now();
}

bool TransportInputBackend::initialize()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state == InputBackendState::Ready)
        return true;
    return connectLocked();
}

bool TransportInputBackend::connectLocked()
{
    status_.state = InputBackendState::Connecting;
    status_.transportConnected = false;
    status_.detail = "opening serial transport";
    status_.identity.clear();
    if (!transport_)
    {
        setFailureLocked(InputBackendState::Error, "transport is not configured");
        return false;
    }
    if (config_.serial.port.empty())
    {
        setFailureLocked(InputBackendState::Error, "serial port is not configured");
        nextReconnectAttempt_ = std::chrono::steady_clock::now() + config_.reconnectInterval;
        return false;
    }

    transport_->close();
    if (!transport_->open(config_.serial))
    {
        setFailureLocked(InputBackendState::Error,
            transport_->lastError().empty() ? "serial open failed" : transport_->lastError());
        nextReconnectAttempt_ = std::chrono::steady_clock::now() + config_.reconnectInterval;
        return false;
    }
    status_.transportConnected = true;

    if (!handshakeLocked())
    {
        if (status_.state == InputBackendState::Connecting ||
            status_.state == InputBackendState::Ready)
        {
            setFailureLocked(InputBackendState::Error,
                status_.detail.empty() ? "backend handshake failed" : status_.detail);
        }
        transport_->close();
        status_.transportConnected = false;
        nextReconnectAttempt_ = std::chrono::steady_clock::now() + config_.reconnectInterval;
        return false;
    }

    status_.state = InputBackendState::Ready;
    status_.transportConnected = true;
    status_.detail = "backend ready";
    nextReconnectAttempt_ = std::chrono::steady_clock::now() + config_.reconnectInterval;
    return true;
}

void TransportInputBackend::shutdown()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (transport_ && transport_->isOpen())
        shutdownDeviceLocked();
    if (transport_)
        transport_->close();
    setDisconnected(status_, "shutdown");
}

bool TransportInputBackend::isConnected() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return status_.state == InputBackendState::Ready &&
        status_.transportConnected && transport_ && transport_->isOpen();
}

bool TransportInputBackend::moveRelative(std::int32_t dx, std::int32_t dy)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    if (status_.state != InputBackendState::Ready || !transport_ || !transport_->isOpen())
    {
        if (!config_.autoReconnect || now < nextReconnectAttempt_ || !connectLocked())
            return false;
    }

    const RelativeMove move = clampMove({dx, dy}, capabilities_);
    const std::string command = serializeMove(move);
    if (command.empty())
    {
        setFailureLocked(InputBackendState::Error, "movement command serialization failed");
        return false;
    }
    return writeCommandLocked(command);
}

InputCapabilities TransportInputBackend::capabilities() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return capabilities_;
}

InputBackendStatus TransportInputBackend::status() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    InputBackendStatus result = status_;
    if (transport_ && !transport_->isOpen() && result.state == InputBackendState::Ready)
    {
        result.state = InputBackendState::Disconnected;
        result.transportConnected = false;
    }
    return result;
}

void TransportInputBackend::service()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state == InputBackendState::Ready)
    {
        if (transport_ && transport_->isOpen())
            return;
        setFailureLocked(InputBackendState::Disconnected, "serial transport disconnected");
    }
    if (!config_.autoReconnect || std::chrono::steady_clock::now() < nextReconnectAttempt_)
        return;
    (void)connectLocked();
}

void TransportInputBackend::shutdownDeviceLocked()
{
}

bool TransportInputBackend::writeCommandLocked(const std::string& command)
{
    const TransportResult result = transport_->write(
        command.data(), command.size(), config_.serial.writeTimeout);
    if (result.succeeded())
        return true;

    const std::string detail = result.detail.empty()
        ? (transport_->lastError().empty() ? "serial write failed" : transport_->lastError())
        : result.detail;
    const InputBackendState state = result.status == TransportIOStatus::Disconnected
        ? InputBackendState::Disconnected
        : InputBackendState::Error;
    setFailureLocked(state, detail);
    if (state == InputBackendState::Disconnected)
        transport_->close();
    nextReconnectAttempt_ = std::chrono::steady_clock::now() + config_.reconnectInterval;
    return false;
}

bool TransportInputBackend::readResponseLocked(
    std::string& response,
    std::chrono::milliseconds timeout)
{
    response.clear();
    const auto boundedTimeout = (std::max)(timeout, std::chrono::milliseconds(1));
    const auto deadline = std::chrono::steady_clock::now() + boundedTimeout;
    auto quietDeadline = deadline;
    bool received = false;
    std::array<char, 256> buffer{};

    while (std::chrono::steady_clock::now() < deadline)
    {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        const auto readTimeout = (std::min)(remaining, std::chrono::milliseconds(50));
        const TransportResult result = transport_->read(buffer.data(), buffer.size(), readTimeout);
        if (result.status == TransportIOStatus::Ok && result.bytes > 0)
        {
            response.append(buffer.data(), result.bytes);
            received = true;
            quietDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
            continue;
        }
        if (result.status == TransportIOStatus::Disconnected ||
            result.status == TransportIOStatus::Error ||
            result.status == TransportIOStatus::Partial)
        {
            setFailureLocked(
                result.status == TransportIOStatus::Disconnected
                    ? InputBackendState::Disconnected
                    : InputBackendState::Error,
                result.detail.empty() ? "serial read failed" : result.detail);
            return false;
        }
        if (received && std::chrono::steady_clock::now() >= quietDeadline)
            break;
    }

    if (!received)
    {
        setFailureLocked(InputBackendState::Error, "serial response timeout");
        return false;
    }
    return true;
}

void TransportInputBackend::setFailureLocked(InputBackendState state, std::string detail)
{
    status_.state = state;
    status_.detail = std::move(detail);
    status_.transportConnected = transport_ && transport_->isOpen();
}

MakcuBackend::MakcuBackend(InputBackendConfig config, std::unique_ptr<ITransport> transport)
    : TransportInputBackend("makcu", serialMoveCapabilities(), std::move(config),
        transport ? std::move(transport) : std::make_unique<SerialTransport>())
{
}

std::string MakcuBackend::identity() const
{
    return status().identity;
}

bool MakcuBackend::handshakeLocked()
{
    if (config_.queryIdentity)
    {
        if (!writeCommandLocked(makcu_protocol::versionQuery()))
            return false;

        std::string response;
        if (!readResponseLocked(response, std::chrono::milliseconds(1500)))
            return false;

        std::string identity;
        if (!makcu_protocol::parseVersionResponse(response, identity))
        {
            setFailureLocked(InputBackendState::Error,
                "MAKCU version response did not contain verified km.MAKCU identity");
            return false;
        }
        status_.identity = std::move(identity);
    }

    if (config_.suppressEcho)
    {
        if (!writeCommandLocked(makcu_protocol::setEcho(false)))
            return false;
    }
    return true;
}

std::string MakcuBackend::serializeMove(RelativeMove move) const
{
    return makcu_protocol::moveRelative(move.dx, move.dy);
}

void MakcuBackend::shutdownDeviceLocked()
{
    if (config_.suppressEcho && transport_ && transport_->isOpen())
        (void)writeCommandLocked(makcu_protocol::setEcho(true));
}

KmboxBackend::KmboxBackend(InputBackendConfig config, std::unique_ptr<ITransport> transport)
    : TransportInputBackend("kmbox", serialMoveCapabilities(), std::move(config),
        transport ? std::move(transport) : std::make_unique<SerialTransport>())
{
}

bool KmboxBackend::handshakeLocked()
{
    // The old active code has no verified KMBox identity/version command.
    return true;
}

std::string KmboxBackend::serializeMove(RelativeMove move) const
{
    return kmbox_protocol::moveRelative(move.dx, move.dy);
}

std::unique_ptr<IInputBackend> makeInputBackend(
    const InputBackendConfig& config,
    std::unique_ptr<ITransport> transport)
{
    switch (config.backend)
    {
    case InputBackendKind::None:
        return std::make_unique<NullInputBackend>();
    case InputBackendKind::Mock:
        return std::make_unique<MockInputBackend>();
    case InputBackendKind::Makcu:
        return std::make_unique<MakcuBackend>(config, std::move(transport));
    case InputBackendKind::Kmbox:
        return std::make_unique<KmboxBackend>(config, std::move(transport));
    }
    return std::make_unique<NullInputBackend>();
}

} // namespace input
