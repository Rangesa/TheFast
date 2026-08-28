#pragma once

#include "input_types.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace input {

enum class TransportIOStatus
{
    Ok,
    Timeout,
    Disconnected,
    Partial,
    Error,
};

struct TransportResult
{
    TransportIOStatus status{TransportIOStatus::Error};
    std::size_t bytes{};
    std::string detail;

    [[nodiscard]] bool succeeded() const noexcept
    {
        return status == TransportIOStatus::Ok;
    }
};

class ITransport
{
public:
    virtual ~ITransport() = default;

    virtual bool open(const SerialConfig& config) = 0;
    virtual void close() noexcept = 0;
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    virtual TransportResult read(
        void* buffer,
        std::size_t capacity,
        std::chrono::milliseconds timeout) = 0;
    virtual TransportResult write(
        const void* buffer,
        std::size_t size,
        std::chrono::milliseconds timeout) = 0;
    virtual TransportResult flush(std::chrono::milliseconds timeout) = 0;

    [[nodiscard]] virtual std::string lastError() const = 0;
};

class SerialTransport final : public ITransport
{
public:
    SerialTransport() = default;
    ~SerialTransport() override;

    SerialTransport(const SerialTransport&) = delete;
    SerialTransport& operator=(const SerialTransport&) = delete;

    bool open(const SerialConfig& config) override;
    void close() noexcept override;
    [[nodiscard]] bool isOpen() const noexcept override;
    TransportResult read(void* buffer, std::size_t capacity,
        std::chrono::milliseconds timeout) override;
    TransportResult write(const void* buffer, std::size_t size,
        std::chrono::milliseconds timeout) override;
    TransportResult flush(std::chrono::milliseconds timeout) override;
    [[nodiscard]] std::string lastError() const override;

private:
    void closeLocked() noexcept;
    void setErrorLocked(std::string message);
    void markDisconnectedLocked(std::string message);

    mutable std::mutex mutex_;
    void* handle_{};
    bool connected_{};
    SerialConfig config_{};
    std::string lastError_;
};

// Deterministic transport used by unit tests and by no-hardware diagnostics.
class MockTransport final : public ITransport
{
public:
    explicit MockTransport(bool allowOpen = true) : allowOpen_(allowOpen) {}

    bool open(const SerialConfig& config) override;
    void close() noexcept override;
    [[nodiscard]] bool isOpen() const noexcept override;
    TransportResult read(void* buffer, std::size_t capacity,
        std::chrono::milliseconds timeout) override;
    TransportResult write(const void* buffer, std::size_t size,
        std::chrono::milliseconds timeout) override;
    TransportResult flush(std::chrono::milliseconds timeout) override;
    [[nodiscard]] std::string lastError() const override;

    void setAllowOpen(bool value);
    void disconnect() noexcept;
    void enqueueResponse(std::string response);
    void setPartialWrite(std::size_t bytes);
    void failNextWrite(std::string message);
    void setFlushFailure(bool value);

    [[nodiscard]] std::vector<std::string> writes() const;
    [[nodiscard]] SerialConfig lastOpenConfig() const;

private:
    mutable std::mutex mutex_;
    bool allowOpen_{};
    bool open_{};
    bool flushFailure_{};
    std::size_t partialWriteBytes_{static_cast<std::size_t>(-1)};
    std::string failNextWriteMessage_;
    std::string lastError_;
    SerialConfig lastOpenConfig_{};
    std::deque<std::string> responses_;
    std::vector<std::string> writes_;
};

} // namespace input
