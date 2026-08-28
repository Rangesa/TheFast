#pragma once

#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace memory
{
    enum class ReadError
    {
        None,
        NotInitialized,
        InvalidPid,
        InvalidAddress,
        InvalidBuffer,
        InvalidSize,
        Overflow,
        AllocationFailure,
        ApiFailure,
        PartialRead,
        ZeroByteRead,
        Unmapped,
        SnapshotFormat,
        Unsupported,
        Unavailable,
    };

    [[nodiscard]] inline const char* toString(ReadError error) noexcept
    {
        switch (error)
        {
        case ReadError::None: return "None";
        case ReadError::NotInitialized: return "NotInitialized";
        case ReadError::InvalidPid: return "InvalidPid";
        case ReadError::InvalidAddress: return "InvalidAddress";
        case ReadError::InvalidBuffer: return "InvalidBuffer";
        case ReadError::InvalidSize: return "InvalidSize";
        case ReadError::Overflow: return "Overflow";
        case ReadError::AllocationFailure: return "AllocationFailure";
        case ReadError::ApiFailure: return "ApiFailure";
        case ReadError::PartialRead: return "PartialRead";
        case ReadError::ZeroByteRead: return "ZeroByteRead";
        case ReadError::Unmapped: return "Unmapped";
        case ReadError::SnapshotFormat: return "SnapshotFormat";
        case ReadError::Unsupported: return "Unsupported";
        case ReadError::Unavailable: return "Unavailable";
        }
        return "Unknown";
    }

    enum class ReadCachePolicy
    {
        Default,
        NoDataCache,
        CacheOnly,
    };

    struct ReadPolicy
    {
        // Default means "use the reader's configured policy".  VMM startup
        // configures NoDataCache for correctness, while a caller may request
        // Default or CacheOnly explicitly at the call site.
        ReadCachePolicy cache{ReadCachePolicy::Default};
        bool noPaging{false};
        bool noPagingIo{false};

        static ReadPolicy correctness()
        {
            return {ReadCachePolicy::NoDataCache, false, false};
        }
    };

    struct ReadStatus
    {
        ReadError error{ReadError::None};
        std::size_t bytesRead{};
        std::string detail;

        [[nodiscard]] bool ok() const noexcept
        {
            return error == ReadError::None;
        }

        [[nodiscard]] bool partial() const noexcept
        {
            return error == ReadError::PartialRead;
        }

        static ReadStatus success(std::size_t bytes)
        {
            return {ReadError::None, bytes, {}};
        }

        static ReadStatus failure(ReadError value, std::size_t bytes, std::string message)
        {
            return {value, bytes, std::move(message)};
        }
    };

    template <typename T>
    struct ReadResult
    {
        T value{};
        ReadError error{ReadError::None};
        std::size_t bytesRead{};
        std::string detail;

        [[nodiscard]] bool ok() const noexcept
        {
            return error == ReadError::None;
        }

        [[nodiscard]] explicit operator bool() const noexcept
        {
            return ok();
        }
    };

    struct ProcessTarget
    {
        std::string processName;
        std::uint32_t pid{};

        [[nodiscard]] bool resolved() const noexcept
        {
            return pid != 0;
        }
    };

    enum class MemoryReaderState
    {
        Disconnected,
        Connecting,
        Ready,
        Error,
    };

    [[nodiscard]] inline const char* toString(MemoryReaderState state) noexcept
    {
        switch (state)
        {
        case MemoryReaderState::Disconnected: return "Disconnected";
        case MemoryReaderState::Connecting: return "Connecting";
        case MemoryReaderState::Ready: return "Ready";
        case MemoryReaderState::Error: return "Error";
        }
        return "Unknown";
    }

    struct MemoryReaderStatus
    {
        MemoryReaderState state{MemoryReaderState::Disconnected};
        std::string backend;
        ProcessTarget target;
        std::string detail;
    };

    struct MemoryCapabilities
    {
        bool live{};
        bool scatter{};
        bool moduleMetadata{};
        bool deterministic{};
        bool keyboardState{};
    };

    // This is an optional reader capability.  It is deliberately defined in
    // the generic memory layer so workers do not depend on VmmMemoryReader.
    using KeyboardState = std::array<std::uint8_t, 256 * 2 / 8>;

    struct ReadMetrics
    {
        std::uint64_t calls{};
        std::uint64_t bytesRequested{};
        std::uint64_t bytesRead{};
        std::uint64_t failures{};
        std::uint64_t partialReads{};
        std::uint64_t invalidAddressRejects{};
        std::uint64_t scatterBatches{};
        std::uint64_t scatterFailures{};
    };

    class ReadMetricsCounter
    {
    public:
        void record(std::size_t requested, const ReadStatus& status) noexcept
        {
            calls_.fetch_add(1, std::memory_order_relaxed);
            bytesRequested_.fetch_add(static_cast<std::uint64_t>(requested), std::memory_order_relaxed);
            bytesRead_.fetch_add(static_cast<std::uint64_t>(status.bytesRead), std::memory_order_relaxed);
            if (!status.ok())
                failures_.fetch_add(1, std::memory_order_relaxed);
            if (status.partial())
                partialReads_.fetch_add(1, std::memory_order_relaxed);
            if (status.error == ReadError::InvalidAddress)
                invalidAddressRejects_.fetch_add(1, std::memory_order_relaxed);
        }

        void recordScatter(bool success) noexcept
        {
            scatterBatches_.fetch_add(1, std::memory_order_relaxed);
            if (!success)
                scatterFailures_.fetch_add(1, std::memory_order_relaxed);
        }

        [[nodiscard]] ReadMetrics snapshot() const noexcept
        {
            return {
                calls_.load(std::memory_order_relaxed),
                bytesRequested_.load(std::memory_order_relaxed),
                bytesRead_.load(std::memory_order_relaxed),
                failures_.load(std::memory_order_relaxed),
                partialReads_.load(std::memory_order_relaxed),
                invalidAddressRejects_.load(std::memory_order_relaxed),
                scatterBatches_.load(std::memory_order_relaxed),
                scatterFailures_.load(std::memory_order_relaxed),
            };
        }

    private:
        std::atomic<std::uint64_t> calls_{};
        std::atomic<std::uint64_t> bytesRequested_{};
        std::atomic<std::uint64_t> bytesRead_{};
        std::atomic<std::uint64_t> failures_{};
        std::atomic<std::uint64_t> partialReads_{};
        std::atomic<std::uint64_t> invalidAddressRejects_{};
        std::atomic<std::uint64_t> scatterBatches_{};
        std::atomic<std::uint64_t> scatterFailures_{};
    };

    // This is a sanity gate only.  It rejects obvious non-canonical/low
    // values and overflow; it does not prove that the target mapping exists.
    [[nodiscard]] inline bool isReadableCandidateAddress(
        std::uint64_t address,
        std::size_t size = 1) noexcept
    {
        constexpr std::uint64_t kMinimum = 0x10000ULL;
        constexpr std::uint64_t kMaximum = 0x0000FFFFFFFFFFFFULL;
        if (address < kMinimum || address > kMaximum || size == 0)
            return false;
        if (size - 1 > (std::numeric_limits<std::uint64_t>::max)() - address)
            return false;
        return address + static_cast<std::uint64_t>(size - 1) <= kMaximum;
    }

    [[nodiscard]] inline bool tryAddAddress(
        std::uint64_t base,
        std::uint64_t offset,
        std::uint64_t& result,
        std::size_t size = 1) noexcept
    {
        constexpr std::uint64_t kMaximum = 0x0000FFFFFFFFFFFFULL;
        if (base > kMaximum || offset > kMaximum - base)
            return false;
        result = base + offset;
        return isReadableCandidateAddress(result, size);
    }
}
