#pragma once

#include "memory_reader.hpp"

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace memory
{
    struct SnapshotRegion
    {
        std::uint64_t address{};
        std::vector<std::uint8_t> bytes;
    };

    struct SnapshotModuleMetadata
    {
        std::string name;
        std::uint64_t base{};
        std::uint64_t size{};
    };

    struct SnapshotMetadata
    {
        std::string processName;
        std::vector<SnapshotModuleMetadata> modules;
        std::uint64_t captureTimestamp{};
        std::uint8_t pointerWidth{};
    };

    class SnapshotMemoryReader final : public IMemoryReader
    {
    public:
        SnapshotMemoryReader() = default;
        ~SnapshotMemoryReader() override = default;

        SnapshotMemoryReader(const SnapshotMemoryReader&) = delete;
        SnapshotMemoryReader& operator=(const SnapshotMemoryReader&) = delete;

        // v1 remains the original header/region stream.  v2 adds a bounded
        // metadata block before the same sorted region stream.
        [[nodiscard]] ReadStatus load(const std::string& path);
        [[nodiscard]] ReadStatus loadRegions(std::vector<SnapshotRegion> regions);
        [[nodiscard]] ReadStatus loadRegionsWithMetadata(
            std::vector<SnapshotRegion> regions,
            SnapshotMetadata metadata);

        [[nodiscard]] static ReadStatus write(
            const std::string& path,
            const std::vector<SnapshotRegion>& regions);

        [[nodiscard]] static ReadStatus writeWithMetadata(
            const std::string& path,
            const std::vector<SnapshotRegion>& regions,
            const SnapshotMetadata& metadata);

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

        [[nodiscard]] SnapshotMetadata metadata() const;
        [[nodiscard]] std::size_t regionCount() const noexcept;
        [[nodiscard]] std::uint32_t formatVersion() const noexcept;

        [[nodiscard]] bool isInitialized() const noexcept override;
        [[nodiscard]] MemoryReaderStatus status() const override;
        [[nodiscard]] ReadMetrics metrics() const noexcept override;

    private:
        mutable std::mutex mutex_;
        std::vector<SnapshotRegion> regions_;
        SnapshotMetadata metadata_;
        bool hasMetadata_{false};
        std::uint32_t formatVersion_{0};
        MemoryReaderState state_{MemoryReaderState::Disconnected};
        std::string detail_{"snapshot is not loaded"};
        ReadMetricsCounter metrics_;
    };
}
