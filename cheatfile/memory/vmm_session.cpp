#include "vmm_session.hpp"

#include <exception>
#include <limits>

namespace memory
{
    VmmSessionConfig defaultVmmSessionConfig()
    {
        VmmSessionConfig config;
        config.arguments = {"-norefresh", "-device", "FPGA"};
        return config;
    }

    DWORD toVmmdllFlags(const ReadPolicy& policy) noexcept
    {
        DWORD flags = 0;
        switch (policy.cache)
        {
        case ReadCachePolicy::Default:
            break;
        case ReadCachePolicy::NoDataCache:
            flags |= VMMDLL_FLAG_NOCACHE;
            break;
        case ReadCachePolicy::CacheOnly:
            flags |= VMMDLL_FLAG_FORCECACHE_READ;
            break;
        }

        if (policy.noPaging)
            flags |= VMMDLL_FLAG_NOPAGING;
        if (policy.noPagingIo)
            flags |= VMMDLL_FLAG_NOPAGING_IO;
        return flags;
    }

    VmmSession::~VmmSession()
    {
        close();
    }

    VmmSession::VmmSession(VmmSession&& other) noexcept
        : handle_(other.handle_)
    {
        other.handle_ = nullptr;
    }

    VmmSession& VmmSession::operator=(VmmSession&& other) noexcept
    {
        if (this == &other)
            return *this;
        close();
        handle_ = other.handle_;
        other.handle_ = nullptr;
        return *this;
    }

    ReadStatus VmmSession::open(const VmmSessionConfig& config)
    {
        if (isOpen())
            return ReadStatus::failure(ReadError::ApiFailure, 0,
                "VMM session is already open");

        try
        {
            const VmmSessionConfig selected = config.arguments.empty()
                ? defaultVmmSessionConfig()
                : config;

            if (selected.arguments.size() > static_cast<std::size_t>((std::numeric_limits<DWORD>::max)()))
            {
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "VMM argument count exceeds DWORD");
            }

            std::vector<std::vector<char>> storage;
            storage.reserve(selected.arguments.size());
            std::vector<LPSTR> argv;
            argv.reserve(selected.arguments.size());
            for (const std::string& argument : selected.arguments)
            {
                storage.emplace_back(argument.begin(), argument.end());
                storage.back().push_back('\0');
                argv.push_back(storage.back().data());
            }

            handle_ = VMMDLL_Initialize(
                static_cast<DWORD>(argv.size()),
                argv.empty() ? nullptr : argv.data());
        }
        catch (const std::exception& exception)
        {
            handle_ = nullptr;
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }

        if (handle_ == nullptr)
        {
            return ReadStatus::failure(ReadError::ApiFailure, 0,
                "VMMDLL_Initialize returned NULL");
        }
        return ReadStatus::success(0);
    }

    void VmmSession::close() noexcept
    {
        if (handle_ != nullptr)
        {
            VMMDLL_Close(handle_);
            handle_ = nullptr;
        }
    }

    ScatterSession::~ScatterSession()
    {
        close();
    }

    ScatterSession::ScatterSession(ScatterSession&& other) noexcept
        : handle_(other.handle_)
    {
        other.handle_ = nullptr;
    }

    ScatterSession& ScatterSession::operator=(ScatterSession&& other) noexcept
    {
        if (this == &other)
            return *this;
        close();
        handle_ = other.handle_;
        other.handle_ = nullptr;
        return *this;
    }

    ReadStatus ScatterSession::open(VMM_HANDLE vmm, std::uint32_t pid, DWORD flags)
    {
        if (isOpen())
            return ReadStatus::failure(ReadError::ApiFailure, 0,
                "scatter session is already open");
        if (vmm == nullptr)
            return ReadStatus::failure(ReadError::NotInitialized, 0,
                "VMM session is not initialized");
        if (pid == 0)
            return ReadStatus::failure(ReadError::InvalidPid, 0,
                "scatter PID is zero");

        handle_ = VMMDLL_Scatter_Initialize(vmm, pid, flags);
        if (handle_ == nullptr)
        {
            return ReadStatus::failure(ReadError::ApiFailure, 0,
                "VMMDLL_Scatter_Initialize returned NULL");
        }
        return ReadStatus::success(0);
    }

    void ScatterSession::close() noexcept
    {
        if (handle_ != nullptr)
        {
            VMMDLL_Scatter_CloseHandle(handle_);
            handle_ = nullptr;
        }
    }
}
