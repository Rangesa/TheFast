#include "transport.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <sstream>
#include <utility>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace input {

namespace {

[[nodiscard]] std::string makeError(const char* operation, unsigned long code)
{
    std::ostringstream stream;
    stream << operation << " failed with Win32 error " << code;
    return stream.str();
}

#ifdef _WIN32
[[nodiscard]] DWORD timeoutToDword(std::chrono::milliseconds timeout) noexcept
{
    const auto count = timeout.count() < 0 ? 0LL : timeout.count();
    return static_cast<DWORD>((std::min)(
        count, static_cast<long long>((std::numeric_limits<DWORD>::max)())));
}

[[nodiscard]] bool configureCommTimeouts(
    HANDLE handle,
    std::chrono::milliseconds readTimeout,
    std::chrono::milliseconds writeTimeout) noexcept
{
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 0;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.ReadTotalTimeoutConstant = timeoutToDword(readTimeout);
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = timeoutToDword(writeTimeout);
    return SetCommTimeouts(handle, &timeouts) == TRUE;
}
#endif

} // namespace

SerialTransport::~SerialTransport()
{
    close();
}

void SerialTransport::setErrorLocked(std::string message)
{
    lastError_ = std::move(message);
}

void SerialTransport::markDisconnectedLocked(std::string message)
{
    setErrorLocked(std::move(message));
    closeLocked();
}

void SerialTransport::closeLocked() noexcept
{
#ifdef _WIN32
    if (handle_ != nullptr && handle_ != reinterpret_cast<void*>(static_cast<std::intptr_t>(-1)))
    {
        const HANDLE handle = static_cast<HANDLE>(handle_);
        (void)CancelIoEx(handle, nullptr);
        (void)CloseHandle(handle);
    }
#endif
    handle_ = nullptr;
    connected_ = false;
}

bool SerialTransport::open(const SerialConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex_);
    closeLocked();

    if (config.port.empty())
    {
        setErrorLocked("serial port is not configured");
        return false;
    }
    if (config.baudRate == 0)
    {
        setErrorLocked("serial baud rate must be non-zero");
        return false;
    }

#ifdef _WIN32
    std::string path = config.port;
    if (path.rfind("\\\\.\\", 0) != 0)
        path = "\\\\.\\" + path;
    const std::wstring widePath(path.begin(), path.end());

    const HANDLE handle = CreateFileW(
        widePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        setErrorLocked(makeError("CreateFileW", GetLastError()));
        return false;
    }
    handle_ = handle;
    config_ = config;

    DCB state{};
    state.DCBlength = sizeof(state);
    if (GetCommState(handle, &state) == FALSE)
    {
        setErrorLocked(makeError("GetCommState", GetLastError()));
        closeLocked();
        return false;
    }
    state.BaudRate = config.baudRate;
    state.ByteSize = 8;
    state.Parity = NOPARITY;
    state.StopBits = ONESTOPBIT;
    state.fBinary = TRUE;
    state.fParity = FALSE;
    state.fOutxCtsFlow = FALSE;
    state.fOutxDsrFlow = FALSE;
    state.fDtrControl = DTR_CONTROL_DISABLE;
    state.fDsrSensitivity = FALSE;
    state.fTXContinueOnXoff = TRUE;
    state.fOutX = FALSE;
    state.fInX = FALSE;
    state.fRtsControl = RTS_CONTROL_DISABLE;
    if (SetCommState(handle, &state) == FALSE)
    {
        setErrorLocked(makeError("SetCommState", GetLastError()));
        closeLocked();
        return false;
    }

    if (!configureCommTimeouts(handle, config.readTimeout, config.writeTimeout))
    {
        setErrorLocked(makeError("SetCommTimeouts", GetLastError()));
        closeLocked();
        return false;
    }

    if (EscapeCommFunction(handle, CLRDTR) == FALSE ||
        EscapeCommFunction(handle, CLRRTS) == FALSE ||
        SetupComm(handle, 64 * 1024, 64 * 1024) == FALSE ||
        PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR) == FALSE)
    {
        setErrorLocked(makeError("serial setup", GetLastError()));
        closeLocked();
        return false;
    }

    connected_ = true;
    lastError_.clear();
    return true;
#else
    (void)config;
    setErrorLocked("SerialTransport is only available on Windows");
    return false;
#endif
}

void SerialTransport::close() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    closeLocked();
}

bool SerialTransport::isOpen() const noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

TransportResult SerialTransport::read(
    void* buffer,
    std::size_t capacity,
    std::chrono::milliseconds timeout)
{
    if (buffer == nullptr || capacity == 0)
        return {TransportIOStatus::Error, 0, "read buffer is invalid"};

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_ || handle_ == nullptr)
        return {TransportIOStatus::Disconnected, 0, "serial port is not open"};

    const HANDLE handle = static_cast<HANDLE>(handle_);
    const DWORD requested = static_cast<DWORD>((std::min)(
        capacity, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
    if (!configureCommTimeouts(handle, timeout, config_.writeTimeout))
    {
        const std::string message = makeError("SetCommTimeouts", GetLastError());
        setErrorLocked(message);
        return {TransportIOStatus::Error, 0, message};
    }

    DWORD transferred = 0;
    if (ReadFile(handle, buffer, requested, &transferred, nullptr) == FALSE)
    {
        const DWORD error = GetLastError();
        const std::string message = makeError("ReadFile", error);
        if (error == ERROR_DEVICE_NOT_CONNECTED || error == ERROR_INVALID_HANDLE ||
            error == ERROR_OPERATION_ABORTED)
        {
            markDisconnectedLocked(message);
            return {TransportIOStatus::Disconnected, 0, message};
        }
        setErrorLocked(message);
        return {TransportIOStatus::Error, 0, message};
    }

    if (transferred == 0)
        return {TransportIOStatus::Timeout, 0, "serial read timeout"};
    return {TransportIOStatus::Ok, transferred, {}};
#else
    (void)buffer;
    (void)capacity;
    (void)timeout;
    return {TransportIOStatus::Error, 0, "SerialTransport is only available on Windows"};
#endif
}

TransportResult SerialTransport::write(
    const void* buffer,
    std::size_t size,
    std::chrono::milliseconds timeout)
{
    if (buffer == nullptr || size == 0)
        return {TransportIOStatus::Error, 0, "write buffer is invalid"};
    if (size > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()))
        return {TransportIOStatus::Partial, 0, "write size exceeds Win32 DWORD limit"};

#ifdef _WIN32
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_ || handle_ == nullptr)
        return {TransportIOStatus::Disconnected, 0, "serial port is not open"};

    const HANDLE handle = static_cast<HANDLE>(handle_);
    const DWORD requested = static_cast<DWORD>((std::min)(
        size, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
    if (!configureCommTimeouts(handle, config_.readTimeout, timeout))
    {
        const std::string message = makeError("SetCommTimeouts", GetLastError());
        setErrorLocked(message);
        return {TransportIOStatus::Error, 0, message};
    }

    DWORD transferred = 0;
    if (WriteFile(handle, buffer, requested, &transferred, nullptr) == FALSE)
    {
        const DWORD error = GetLastError();
        const std::string message = makeError("WriteFile", error);
        if (error == ERROR_DEVICE_NOT_CONNECTED || error == ERROR_INVALID_HANDLE ||
            error == ERROR_OPERATION_ABORTED)
        {
            markDisconnectedLocked(message);
            return {TransportIOStatus::Disconnected, transferred, message};
        }
        setErrorLocked(message);
        return {TransportIOStatus::Error, transferred, message};
    }

    if (transferred != requested)
    {
        const std::string message = "serial write was partial";
        setErrorLocked(message);
        return {TransportIOStatus::Partial, transferred, message};
    }
    return {TransportIOStatus::Ok, transferred, {}};
#else
    (void)buffer;
    (void)size;
    (void)timeout;
    return {TransportIOStatus::Error, 0, "SerialTransport is only available on Windows"};
#endif
}

TransportResult SerialTransport::flush(std::chrono::milliseconds timeout)
{
#ifdef _WIN32
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_ || handle_ == nullptr)
        return {TransportIOStatus::Disconnected, 0, "serial port is not open"};

    const HANDLE handle = static_cast<HANDLE>(handle_);
    const auto deadline = std::chrono::steady_clock::now() +
        (timeout.count() < 0 ? std::chrono::milliseconds(0) : timeout);
    for (;;)
    {
        COMSTAT state{};
        DWORD errors = 0;
        if (ClearCommError(handle, &errors, &state) == FALSE)
        {
            const std::string message = makeError("ClearCommError", GetLastError());
            markDisconnectedLocked(message);
            return {TransportIOStatus::Disconnected, 0, message};
        }
        if (state.cbOutQue == 0)
            return {TransportIOStatus::Ok, 0, {}};
        if (std::chrono::steady_clock::now() >= deadline)
            return {TransportIOStatus::Timeout, 0, "serial output drain timeout"};
        Sleep(1);
    }
#else
    (void)timeout;
    return {TransportIOStatus::Error, 0, "SerialTransport is only available on Windows"};
#endif
}

std::string SerialTransport::lastError() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

bool MockTransport::open(const SerialConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex_);
    lastOpenConfig_ = config;
    if (!allowOpen_)
    {
        open_ = false;
        lastError_ = "mock open failure";
        return false;
    }
    open_ = true;
    lastError_.clear();
    return true;
}

void MockTransport::close() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    open_ = false;
}

bool MockTransport::isOpen() const noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    return open_;
}

TransportResult MockTransport::read(
    void* buffer,
    std::size_t capacity,
    std::chrono::milliseconds timeout)
{
    (void)timeout;
    if (buffer == nullptr || capacity == 0)
        return {TransportIOStatus::Error, 0, "mock read buffer is invalid"};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!open_)
        return {TransportIOStatus::Disconnected, 0, "mock transport is disconnected"};
    if (responses_.empty())
        return {TransportIOStatus::Timeout, 0, "mock response timeout"};

    std::string& response = responses_.front();
    const std::size_t count = (std::min)(capacity, response.size());
    std::memcpy(buffer, response.data(), count);
    response.erase(0, count);
    if (response.empty())
        responses_.pop_front();
    return {TransportIOStatus::Ok, count, {}};
}

TransportResult MockTransport::write(
    const void* buffer,
    std::size_t size,
    std::chrono::milliseconds timeout)
{
    (void)timeout;
    if (buffer == nullptr || size == 0)
        return {TransportIOStatus::Error, 0, "mock write buffer is invalid"};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!open_)
        return {TransportIOStatus::Disconnected, 0, "mock transport is disconnected"};
    if (!failNextWriteMessage_.empty())
    {
        const std::string message = std::exchange(failNextWriteMessage_, {});
        lastError_ = message;
        return {TransportIOStatus::Error, 0, message};
    }

    const std::size_t count = (std::min)(size, partialWriteBytes_);
    writes_.emplace_back(static_cast<const char*>(buffer), count);
    if (count != size)
    {
        partialWriteBytes_ = static_cast<std::size_t>(-1);
        lastError_ = "mock partial write";
        return {TransportIOStatus::Partial, count, lastError_};
    }
    return {TransportIOStatus::Ok, count, {}};
}

TransportResult MockTransport::flush(std::chrono::milliseconds timeout)
{
    (void)timeout;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!open_)
        return {TransportIOStatus::Disconnected, 0, "mock transport is disconnected"};
    if (flushFailure_)
    {
        lastError_ = "mock flush failure";
        return {TransportIOStatus::Error, 0, lastError_};
    }
    return {TransportIOStatus::Ok, 0, {}};
}

std::string MockTransport::lastError() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

void MockTransport::setAllowOpen(bool value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    allowOpen_ = value;
}

void MockTransport::disconnect() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    open_ = false;
    lastError_ = "mock transport disconnected";
}

void MockTransport::enqueueResponse(std::string response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    responses_.push_back(std::move(response));
}

void MockTransport::setPartialWrite(std::size_t bytes)
{
    std::lock_guard<std::mutex> lock(mutex_);
    partialWriteBytes_ = bytes;
}

void MockTransport::failNextWrite(std::string message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    failNextWriteMessage_ = std::move(message);
}

void MockTransport::setFlushFailure(bool value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    flushFailure_ = value;
}

std::vector<std::string> MockTransport::writes() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return writes_;
}

SerialConfig MockTransport::lastOpenConfig() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastOpenConfig_;
}

} // namespace input
