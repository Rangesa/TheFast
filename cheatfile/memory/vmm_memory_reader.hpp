#pragma once

#include "memory_reader.hpp"
#include "vmm_session.hpp"

#include <memory>
#include <mutex>
#include <string_view>

namespace memory
{
    struct VmmReaderState
    {
        VmmSession session;
        ProcessTarget target;
        ReadPolicy defaultPolicy{};
        MemoryReaderState state{MemoryReaderState::Connecting};
        std::string detail;
        bool keyboardSourceResolved{false};
        std::uint64_t keyboardSourceAddress{};
        mutable std::mutex apiMutex;
        ReadMetricsCounter metrics;
    };

    class VmmProcessResolver
    {
    public:
        // Process selection is deliberately separate from VmmMemoryReader
        // attachment.  The resolved PID is passed to the reader afterwards.
        static ReadResult<ProcessTarget> resolve(
            const VmmSession& session,
            std::string_view processName);
    };

    class VmmMemoryReader final : public IMemoryReader
    {
    public:
        VmmMemoryReader() = default;
        ~VmmMemoryReader() override = default;

        VmmMemoryReader(const VmmMemoryReader&) = delete;
        VmmMemoryReader& operator=(const VmmMemoryReader&) = delete;

        [[nodiscard]] ReadStatus initialize(
            VmmSession&& session,
            ProcessTarget target,
            ReadPolicy defaultPolicy = ReadPolicy::correctness());
        void shutdown() noexcept;

        ReadStatus readBytes(
            std::uint64_t address,
            void* buffer,
            std::size_t size,
            ReadPolicy policy = {}) override;

        [[nodiscard]] std::unique_ptr<IScatterBatch> createScatterBatch(
            ReadPolicy policy = {}) override;

        [[nodiscard]] ReadResult<std::uint64_t> moduleBase(
            std::string_view moduleName) override;

        [[nodiscard]] bool isInitialized() const noexcept override;
        [[nodiscard]] MemoryReaderStatus status() const override;
        [[nodiscard]] ReadMetrics metrics() const noexcept override;

        // The legacy keyboard bitmap source is kept behind the VMM backend so
        // game-facing code does not call VMMDLL directly.  This is unrelated
        // to the game's SDK/native layout and is not used by parsers.
        [[nodiscard]] MemoryCapabilities capabilities() const noexcept override;
        [[nodiscard]] ReadResult<KeyboardState> readKeyboardState() override;

        // Internal backend hook for a VMM-specific helper.  It exposes only
        // shared lifetime state, not a raw handle to application code.
        [[nodiscard]] std::shared_ptr<VmmReaderState> sharedState() const noexcept;

    private:
        std::shared_ptr<VmmReaderState> state_;
        mutable std::mutex stateMutex_;
    };
}
