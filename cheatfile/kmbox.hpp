#pragma once

#include <Windows.h>

#include <cstdio>
#include <cstring>

// Small, encoding-clean serial wrapper for the existing kmbox call sites.
// The SDK/layout migration never writes to the target game process; this
// wrapper only preserves the project's pre-existing external serial interface.
class _com
{
public:
    _com() = default;
    _com(const _com&) = delete;
    _com& operator=(const _com&) = delete;

    ~_com()
    {
        close();
    }

    bool open(int port, int baudRate = 115200)
    {
        close();
        if (port < 1 || port > 1024)
            return false;

        char name[32]{};
        sprintf_s(name, "\\\\.\\COM%d", port);
        handle_ = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            return false;

        DCB state{};
        state.DCBlength = sizeof(state);
        if (!GetCommState(handle_, &state))
        {
            close();
            return false;
        }
        state.BaudRate = static_cast<DWORD>(baudRate);
        state.ByteSize = 8;
        state.Parity = NOPARITY;
        state.StopBits = ONESTOPBIT;
        if (!SetCommState(handle_, &state))
        {
            close();
            return false;
        }

        COMMTIMEOUTS timeouts{};
        timeouts.ReadIntervalTimeout = MAXDWORD;
        timeouts.ReadTotalTimeoutConstant = 20;
        timeouts.WriteTotalTimeoutConstant = 2000;
        if (!SetCommTimeouts(handle_, &timeouts))
        {
            close();
            return false;
        }
        PurgeComm(handle_, PURGE_TXABORT | PURGE_RXABORT | PURGE_TXCLEAR | PURGE_RXCLEAR);
        return true;
    }

    bool write(const char* data)
    {
        if (!is_open() || data == nullptr)
            return false;
        const DWORD size = static_cast<DWORD>(std::strlen(data));
        DWORD written = 0;
        return WriteFile(handle_, data, size, &written, nullptr) && written == size;
    }

    bool read(char* buffer, DWORD capacity)
    {
        if (!is_open() || buffer == nullptr || capacity == 0)
            return false;
        DWORD readCount = 0;
        return ReadFile(handle_, buffer, capacity - 1, &readCount, nullptr);
    }

    void close()
    {
        if (is_open())
        {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

    [[nodiscard]] bool is_open() const noexcept
    {
        return handle_ != INVALID_HANDLE_VALUE;
    }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};
