#pragma once

#include "memory_reader.hpp"

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace memory
{
    enum class MockReadFault
    {
        None,
        ApiFailure,
        ZeroByte,
        PartialRead,
        InvalidAddress,
        ShortBuffer,
    };

    class MockMemoryReader final : public IMemoryReader
    {
    public:
        MockMemoryReader() = default;
        ~MockMemoryReader() override = default;

        [[nodiscard]] ReadStatus initialize();
        void shutdown() noexcept;

        [[nodiscard]] ReadStatus addRegion(
            std::uint64_t address,
            std::vector<std::uint8_t> bytes);
        void clearRegions();
        void setFault(MockReadFault fault, std::size_t partialBytes = 1) noexcept;
        void setScatterPrepareFailure(bool enabled) noexcept;
        void setScatterExecuteFailure(bool enabled) noexcept;
        void setModuleBase(std::string moduleName, std::uint64_t base);

        ReadStatus readBytes(
            std::uint64_t address,
            void* buffer,
            std::size_t size,
            ReadPolicy policy = {}) override;

        [[nodiscard]] std::unique_ptr<IScatterBatch> createScatterBatch(
            ReadPolicy policy = {}) override;

        [[nodiscard]] ReadResult<std::uint64_t> moduleBase(
            std::string_view moduleName) override;

        [[nodiscard]] MemoryCapabilities capabilities() const noexcept override;

        [[nodiscard]] bool isInitialized() const noexcept override;
        [[nodiscard]] MemoryReaderStatus status() const override;
        [[nodiscard]] ReadMetrics metrics() const noexcept override;

    private:
        struct Region
        {
            std::uint64_t address{};
            std::vector<std::uint8_t> bytes;
        };

        [[nodiscard]] ReadStatus readNormal(
            std::uint64_t address,
            void* buffer,
            std::size_t size) const;

        mutable std::mutex mutex_;
        bool initialized_{false};
        std::vector<Region> regions_;
        std::map<std::string, std::uint64_t> moduleBases_;
        MockReadFault fault_{MockReadFault::None};
        std::size_t partialBytes_{1};
        bool scatterPrepareFailure_{false};
        bool scatterExecuteFailure_{false};
        ReadMetricsCounter metrics_;
    };
}
