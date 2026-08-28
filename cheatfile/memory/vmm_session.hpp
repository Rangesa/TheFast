#pragma once

#include "memory_types.hpp"

#include "../../util/vmmdll/vmmdll.h"

#include <string>
#include <utility>
#include <vector>

namespace memory
{
    struct VmmSessionConfig
    {
        // Keep acquisition arguments explicit and owned by the session.  The
        // caller may replace them for an offline MemProcFS configuration.
        std::vector<std::string> arguments;
    };

    [[nodiscard]] VmmSessionConfig defaultVmmSessionConfig();

    [[nodiscard]] DWORD toVmmdllFlags(const ReadPolicy& policy) noexcept;

    class VmmSession
    {
    public:
        VmmSession() = default;
        ~VmmSession();

        VmmSession(const VmmSession&) = delete;
        VmmSession& operator=(const VmmSession&) = delete;

        VmmSession(VmmSession&& other) noexcept;
        VmmSession& operator=(VmmSession&& other) noexcept;

        [[nodiscard]] ReadStatus open(const VmmSessionConfig& config);
        void close() noexcept;

        [[nodiscard]] bool isOpen() const noexcept { return handle_ != nullptr; }
        [[nodiscard]] VMM_HANDLE nativeHandle() const noexcept { return handle_; }

    private:
        VMM_HANDLE handle_{};
    };

    class ScatterSession
    {
    public:
        ScatterSession() = default;
        ~ScatterSession();

        ScatterSession(const ScatterSession&) = delete;
        ScatterSession& operator=(const ScatterSession&) = delete;

        ScatterSession(ScatterSession&& other) noexcept;
        ScatterSession& operator=(ScatterSession&& other) noexcept;

        [[nodiscard]] ReadStatus open(VMM_HANDLE vmm, std::uint32_t pid, DWORD flags);
        void close() noexcept;

        [[nodiscard]] bool isOpen() const noexcept { return handle_ != nullptr; }
        [[nodiscard]] VMMDLL_SCATTER_HANDLE nativeHandle() const noexcept { return handle_; }

    private:
        VMMDLL_SCATTER_HANDLE handle_{};
    };
}
