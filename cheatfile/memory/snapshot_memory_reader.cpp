#include "snapshot_memory_reader.hpp"

#include "software_scatter_batch.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <exception>
#include <fstream>
#include <limits>
#include <utility>

namespace memory
{
    namespace
    {
        constexpr char kMagic[] = "TMZMEM01";
        constexpr std::uint32_t kVersionV1 = 1;
        constexpr std::uint32_t kVersionV2 = 2;
        constexpr std::uint32_t kMetadataVersion = 1;
        constexpr std::uint64_t kMaximumRegionCount = 1'000'000;
        constexpr std::uint64_t kMaximumMetadataSize = 16ULL * 1024ULL * 1024ULL;
        constexpr std::uint32_t kMaximumStringBytes = 1'000'000;
        constexpr std::uint32_t kMaximumModuleCount = 100'000;

#pragma pack(push, 1)
        struct SnapshotHeaderV1
        {
            char magic[8];
            std::uint32_t version;
            std::uint32_t reserved;
            std::uint64_t regionCount;
        };

        struct SnapshotHeaderV2
        {
            char magic[8];
            std::uint32_t version;
            std::uint32_t flags;
            std::uint64_t metadataSize;
            std::uint64_t regionCount;
        };

        struct SnapshotRecord
        {
            std::uint64_t address;
            std::uint64_t byteCount;
        };
#pragma pack(pop)

        static_assert(sizeof(SnapshotHeaderV1) == 24);
        static_assert(sizeof(SnapshotHeaderV2) == 32);
        static_assert(sizeof(SnapshotRecord) == 16);

        bool validRegion(const SnapshotRegion& region)
        {
            return !region.bytes.empty() &&
                isReadableCandidateAddress(region.address, region.bytes.size());
        }

        ReadStatus validateRegionSequence(
            const std::vector<SnapshotRegion>& regions,
            bool requireOrdered)
        {
            std::uint64_t previousEnd = 0;
            std::uint64_t previousAddress = 0;
            bool havePrevious = false;
            for (const SnapshotRegion& region : regions)
            {
                if (!validRegion(region))
                {
                    return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                        "snapshot region failed address/size validation");
                }
                if (region.bytes.size() > static_cast<std::size_t>(
                    (std::numeric_limits<std::streamsize>::max)()))
                {
                    return ReadStatus::failure(ReadError::Overflow, 0,
                        "snapshot region exceeds stream size limit");
                }

                const std::uint64_t size = static_cast<std::uint64_t>(region.bytes.size());
                if (region.address > (std::numeric_limits<std::uint64_t>::max)() - size)
                {
                    return ReadStatus::failure(ReadError::Overflow, 0,
                        "snapshot region end overflows address space");
                }
                const std::uint64_t end = region.address + size;
                if (havePrevious)
                {
                    if (requireOrdered && region.address < previousAddress)
                    {
                        return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                            "snapshot regions are not ordered by address");
                    }
                    if (region.address < previousEnd)
                    {
                        return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                            "snapshot regions overlap");
                    }
                }
                previousAddress = region.address;
                previousEnd = end;
                havePrevious = true;
            }
            return ReadStatus::success(0);
        }

        ReadStatus validateMetadata(const SnapshotMetadata& metadata)
        {
            if (metadata.processName.size() > kMaximumStringBytes)
            {
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "snapshot process name is too large");
            }
            if (metadata.modules.size() > kMaximumModuleCount)
            {
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "snapshot module count is too large");
            }
            if (metadata.pointerWidth != 0 && metadata.pointerWidth != 4 &&
                metadata.pointerWidth != 8)
            {
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot pointer width is invalid");
            }
            for (const SnapshotModuleMetadata& module : metadata.modules)
            {
                if (module.name.empty() || module.name.size() > kMaximumStringBytes)
                {
                    return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                        "snapshot module name is invalid");
                }
                if (module.base == 0 || !isReadableCandidateAddress(module.base))
                {
                    return ReadStatus::failure(ReadError::InvalidAddress, 0,
                        "snapshot module base failed address sanity check");
                }
                if (module.size != 0 && module.size <=
                    static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()) &&
                    !isReadableCandidateAddress(module.base,
                        static_cast<std::size_t>(module.size)))
                {
                    return ReadStatus::failure(ReadError::InvalidAddress, 0,
                        "snapshot module range failed address sanity check");
                }
                if (module.size > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::uint64_t>::max)()) - module.base)
                {
                    return ReadStatus::failure(ReadError::Overflow, 0,
                        "snapshot module range overflows address space");
                }
            }
            return ReadStatus::success(0);
        }

        template <typename T>
        void appendScalar(std::vector<std::uint8_t>& bytes, T value)
        {
            const std::size_t oldSize = bytes.size();
            bytes.resize(oldSize + sizeof(T));
            std::memcpy(bytes.data() + oldSize, &value, sizeof(T));
        }

        template <typename T>
        bool takeScalar(const std::vector<std::uint8_t>& bytes,
            std::size_t& cursor, T& value)
        {
            if (cursor > bytes.size() || sizeof(T) > bytes.size() - cursor)
                return false;
            std::memcpy(&value, bytes.data() + cursor, sizeof(T));
            cursor += sizeof(T);
            return true;
        }

        bool appendString(std::vector<std::uint8_t>& bytes, const std::string& value)
        {
            if (value.size() > (std::numeric_limits<std::uint32_t>::max)())
                return false;
            appendScalar(bytes, static_cast<std::uint32_t>(value.size()));
            bytes.insert(bytes.end(), value.begin(), value.end());
            return true;
        }

        bool takeRawString(const std::vector<std::uint8_t>& bytes,
            std::size_t& cursor, std::uint32_t length, std::string& value)
        {
            if (length > kMaximumStringBytes || cursor > bytes.size() ||
                static_cast<std::size_t>(length) > bytes.size() - cursor)
            {
                return false;
            }
            value.assign(reinterpret_cast<const char*>(bytes.data() + cursor), length);
            cursor += length;
            return true;
        }

        ReadResult<std::vector<std::uint8_t>> serializeMetadata(
            const SnapshotMetadata& metadata)
        {
            ReadResult<std::vector<std::uint8_t>> result;
            const ReadStatus valid = validateMetadata(metadata);
            if (!valid.ok())
            {
                result.error = valid.error;
                result.bytesRead = valid.bytesRead;
                result.detail = valid.detail;
                return result;
            }

            try
            {
                std::vector<std::uint8_t>& bytes = result.value;
                bytes.reserve(32 + metadata.processName.size());
                appendScalar(bytes, kMetadataVersion);
                appendScalar(bytes, static_cast<std::uint32_t>(metadata.processName.size()));
                appendScalar(bytes, static_cast<std::uint32_t>(metadata.modules.size()));
                appendScalar(bytes, static_cast<std::uint32_t>(metadata.pointerWidth));
                appendScalar(bytes, metadata.captureTimestamp);
                appendScalar(bytes, std::uint32_t{0});
                appendScalar(bytes, std::uint32_t{0});
                bytes.insert(bytes.end(), metadata.processName.begin(), metadata.processName.end());
                for (const SnapshotModuleMetadata& module : metadata.modules)
                {
                    appendScalar(bytes, static_cast<std::uint32_t>(module.name.size()));
                    appendScalar(bytes, std::uint32_t{0});
                    appendScalar(bytes, module.base);
                    appendScalar(bytes, module.size);
                    bytes.insert(bytes.end(), module.name.begin(), module.name.end());
                }
                if (bytes.size() > kMaximumMetadataSize)
                {
                    result.value.clear();
                    result.error = ReadError::Overflow;
                    result.detail = "serialized snapshot metadata is too large";
                }
                return result;
            }
            catch (const std::exception& exception)
            {
                result.error = ReadError::AllocationFailure;
                result.detail = exception.what();
                return result;
            }
        }

        ReadResult<SnapshotMetadata> parseMetadata(
            const std::vector<std::uint8_t>& bytes)
        {
            ReadResult<SnapshotMetadata> result;
            if (bytes.size() < 32)
            {
                result.error = ReadError::SnapshotFormat;
                result.detail = "snapshot metadata header is truncated";
                return result;
            }

            std::size_t cursor = 0;
            std::uint32_t version = 0;
            std::uint32_t processNameLength = 0;
            std::uint32_t moduleCount = 0;
            std::uint32_t pointerWidth = 0;
            std::uint64_t timestamp = 0;
            std::uint32_t reserved = 0;
            if (!takeScalar(bytes, cursor, version) ||
                !takeScalar(bytes, cursor, processNameLength) ||
                !takeScalar(bytes, cursor, moduleCount) ||
                !takeScalar(bytes, cursor, pointerWidth) ||
                !takeScalar(bytes, cursor, timestamp) ||
                !takeScalar(bytes, cursor, reserved) ||
                !takeScalar(bytes, cursor, reserved) ||
                version != kMetadataVersion || processNameLength > kMaximumStringBytes ||
                moduleCount > kMaximumModuleCount)
            {
                result.error = ReadError::SnapshotFormat;
                result.detail = "snapshot metadata header is invalid";
                return result;
            }
            if (pointerWidth != 0 && pointerWidth != 4 && pointerWidth != 8)
            {
                result.error = ReadError::SnapshotFormat;
                result.detail = "snapshot metadata pointer width is invalid";
                return result;
            }

            result.value.captureTimestamp = timestamp;
            result.value.pointerWidth = static_cast<std::uint8_t>(pointerWidth);
            if (!takeRawString(bytes, cursor, processNameLength, result.value.processName))
            {
                result.error = ReadError::SnapshotFormat;
                result.detail = "snapshot metadata process name is truncated";
                return result;
            }
            if (result.value.processName.size() != processNameLength)
            {
                result.error = ReadError::SnapshotFormat;
                result.detail = "snapshot metadata process name length mismatch";
                return result;
            }

            try
            {
                result.value.modules.reserve(moduleCount);
                for (std::uint32_t index = 0; index < moduleCount; ++index)
                {
                    std::uint32_t moduleNameLength = 0;
                    std::uint32_t moduleReserved = 0;
                    SnapshotModuleMetadata module;
                    if (!takeScalar(bytes, cursor, moduleNameLength) ||
                        !takeScalar(bytes, cursor, moduleReserved) ||
                        !takeScalar(bytes, cursor, module.base) ||
                        !takeScalar(bytes, cursor, module.size) ||
                        moduleNameLength > kMaximumStringBytes ||
                        !takeRawString(bytes, cursor, moduleNameLength, module.name) ||
                        module.name.size() != moduleNameLength)
                    {
                        result.error = ReadError::SnapshotFormat;
                        result.detail = "snapshot module metadata is truncated or invalid";
                        result.value = {};
                        return result;
                    }
                    (void)moduleReserved;
                    result.value.modules.push_back(std::move(module));
                }
            }
            catch (const std::exception& exception)
            {
                result.error = ReadError::AllocationFailure;
                result.detail = exception.what();
                result.value = {};
                return result;
            }

            const ReadStatus valid = validateMetadata(result.value);
            if (!valid.ok())
            {
                result.error = valid.error;
                result.bytesRead = valid.bytesRead;
                result.detail = valid.detail;
                result.value = {};
                return result;
            }
            // Future metadata extensions are bounded by metadataSize; unknown
            // trailing bytes are intentionally ignored for forward tolerance.
            return result;
        }

        ReadStatus readRegions(
            std::ifstream& file,
            std::uint64_t regionCount,
            std::vector<SnapshotRegion>& regions)
        {
            if (regionCount > kMaximumRegionCount)
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "snapshot region count is too large");
            try
            {
                regions.reserve(static_cast<std::size_t>(regionCount));
                for (std::uint64_t index = 0; index < regionCount; ++index)
                {
                    SnapshotRecord record{};
                    file.read(reinterpret_cast<char*>(&record), sizeof(record));
                    if (!file || record.byteCount == 0 ||
                        record.byteCount > static_cast<std::uint64_t>(
                            (std::numeric_limits<std::size_t>::max)()) ||
                        record.byteCount > static_cast<std::uint64_t>(
                            (std::numeric_limits<std::streamsize>::max)()))
                    {
                        return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                            "invalid snapshot region header");
                    }

                    SnapshotRegion region;
                    region.address = record.address;
                    region.bytes.resize(static_cast<std::size_t>(record.byteCount));
                    if (!validRegion(region))
                    {
                        return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                            "snapshot region failed address sanity check");
                    }
                    file.read(reinterpret_cast<char*>(region.bytes.data()),
                        static_cast<std::streamsize>(region.bytes.size()));
                    if (!file)
                    {
                        return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                            "snapshot region is truncated");
                    }
                    regions.push_back(std::move(region));
                }
                return validateRegionSequence(regions, true);
            }
            catch (const std::exception& exception)
            {
                return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
            }
        }

        ReadStatus writeRegions(
            std::ofstream& file,
            const std::vector<SnapshotRegion>& ordered)
        {
            for (const SnapshotRegion& region : ordered)
            {
                const SnapshotRecord record{
                    region.address,
                    static_cast<std::uint64_t>(region.bytes.size()),
                };
                file.write(reinterpret_cast<const char*>(&record), sizeof(record));
                file.write(reinterpret_cast<const char*>(region.bytes.data()),
                    static_cast<std::streamsize>(region.bytes.size()));
            }
            return file
                ? ReadStatus::success(0)
                : ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot output write failed");
        }

        ReadStatus orderedRegions(
            const std::vector<SnapshotRegion>& regions,
            std::vector<SnapshotRegion>& ordered)
        {
            if (regions.size() > static_cast<std::size_t>(kMaximumRegionCount))
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "snapshot region count is too large");
            try
            {
                ordered = regions;
                std::sort(ordered.begin(), ordered.end(),
                    [](const SnapshotRegion& left, const SnapshotRegion& right) {
                        return left.address < right.address;
                    });
                return validateRegionSequence(ordered, true);
            }
            catch (const std::exception& exception)
            {
                return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
            }
        }
    }

    ReadStatus SnapshotMemoryReader::load(const std::string& path)
    {
        if (path.empty())
            return ReadStatus::failure(ReadError::InvalidSize, 0,
                "snapshot path is empty");

        try
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot file could not be opened");

            std::array<char, 8> magic{};
            std::uint32_t version = 0;
            std::uint32_t flagsOrReserved = 0;
            file.read(magic.data(), static_cast<std::streamsize>(magic.size()));
            file.read(reinterpret_cast<char*>(&version), sizeof(version));
            file.read(reinterpret_cast<char*>(&flagsOrReserved), sizeof(flagsOrReserved));
            (void)flagsOrReserved;
            if (!file || std::memcmp(magic.data(), kMagic, magic.size()) != 0)
            {
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "invalid snapshot magic");
            }

            std::vector<SnapshotRegion> regions;
            if (version == kVersionV1)
            {
                std::uint64_t regionCount = 0;
                file.read(reinterpret_cast<char*>(&regionCount), sizeof(regionCount));
                if (!file)
                    return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                        "snapshot v1 header is truncated");
                const ReadStatus regionStatus = readRegions(file, regionCount, regions);
                if (!regionStatus.ok())
                    return regionStatus;
                const ReadStatus installStatus = loadRegions(std::move(regions));
                if (installStatus.ok())
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    formatVersion_ = kVersionV1;
                }
                return installStatus;
            }
            if (version != kVersionV2)
            {
                return ReadStatus::failure(ReadError::Unsupported, 0,
                    "unsupported snapshot version " + std::to_string(version));
            }

            std::uint64_t metadataSize = 0;
            std::uint64_t regionCount = 0;
            file.read(reinterpret_cast<char*>(&metadataSize), sizeof(metadataSize));
            file.read(reinterpret_cast<char*>(&regionCount), sizeof(regionCount));
            if (!file)
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot v2 header is truncated");
            if (metadataSize > kMaximumMetadataSize ||
                metadataSize > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::size_t>::max)()) ||
                metadataSize > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::streamsize>::max)()))
            {
                return ReadStatus::failure(ReadError::Overflow, 0,
                    "snapshot metadata size is too large");
            }

            std::vector<std::uint8_t> metadataBytes(static_cast<std::size_t>(metadataSize));
            if (metadataSize != 0)
            {
                file.read(reinterpret_cast<char*>(metadataBytes.data()),
                    static_cast<std::streamsize>(metadataBytes.size()));
                if (!file)
                    return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                        "snapshot metadata is truncated");
            }
            SnapshotMetadata metadata;
            if (metadataSize != 0)
            {
                const ReadResult<SnapshotMetadata> parsed = parseMetadata(metadataBytes);
                if (!parsed.ok())
                    return ReadStatus::failure(parsed.error, parsed.bytesRead, parsed.detail);
                metadata = parsed.value;
            }

            const ReadStatus regionStatus = readRegions(file, regionCount, regions);
            if (!regionStatus.ok())
                return regionStatus;
            return loadRegionsWithMetadata(std::move(regions), std::move(metadata));
        }
        catch (const std::exception& exception)
        {
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }
    }

    ReadStatus SnapshotMemoryReader::loadRegions(std::vector<SnapshotRegion> regions)
    {
        std::vector<SnapshotRegion> ordered;
        const ReadStatus status = orderedRegions(regions, ordered);
        if (!status.ok())
            return status;

        std::lock_guard<std::mutex> lock(mutex_);
        regions_ = std::move(ordered);
        metadata_ = {};
        hasMetadata_ = false;
        formatVersion_ = 0;
        state_ = MemoryReaderState::Ready;
        detail_ = "snapshot regions loaded without module metadata";
        return ReadStatus::success(0);
    }

    ReadStatus SnapshotMemoryReader::loadRegionsWithMetadata(
        std::vector<SnapshotRegion> regions,
        SnapshotMetadata metadata)
    {
        const ReadStatus metadataStatus = validateMetadata(metadata);
        if (!metadataStatus.ok())
            return metadataStatus;
        std::vector<SnapshotRegion> ordered;
        const ReadStatus regionStatus = orderedRegions(regions, ordered);
        if (!regionStatus.ok())
            return regionStatus;

        std::lock_guard<std::mutex> lock(mutex_);
        regions_ = std::move(ordered);
        metadata_ = std::move(metadata);
        hasMetadata_ = true;
        formatVersion_ = kVersionV2;
        state_ = MemoryReaderState::Ready;
        detail_ = "snapshot v2 loaded with " + std::to_string(regions_.size()) +
            " region(s) and " + std::to_string(metadata_.modules.size()) +
            " module metadata record(s)";
        return ReadStatus::success(0);
    }

    ReadStatus SnapshotMemoryReader::write(
        const std::string& path,
        const std::vector<SnapshotRegion>& regions)
    {
        if (path.empty())
            return ReadStatus::failure(ReadError::InvalidSize, 0,
                "snapshot path is empty");
        std::vector<SnapshotRegion> ordered;
        const ReadStatus regionStatus = orderedRegions(regions, ordered);
        if (!regionStatus.ok())
            return regionStatus;

        try
        {
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            if (!file)
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot output could not be opened");

            SnapshotHeaderV1 header{};
            std::memcpy(header.magic, kMagic, sizeof(header.magic));
            header.version = kVersionV1;
            header.regionCount = static_cast<std::uint64_t>(ordered.size());
            file.write(reinterpret_cast<const char*>(&header), sizeof(header));
            return writeRegions(file, ordered);
        }
        catch (const std::exception& exception)
        {
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }
    }

    ReadStatus SnapshotMemoryReader::writeWithMetadata(
        const std::string& path,
        const std::vector<SnapshotRegion>& regions,
        const SnapshotMetadata& metadata)
    {
        if (path.empty())
            return ReadStatus::failure(ReadError::InvalidSize, 0,
                "snapshot path is empty");
        const ReadStatus metadataStatus = validateMetadata(metadata);
        if (!metadataStatus.ok())
            return metadataStatus;

        const ReadResult<std::vector<std::uint8_t>> serialized = serializeMetadata(metadata);
        if (!serialized.ok())
            return {serialized.error, serialized.bytesRead, serialized.detail};
        std::vector<SnapshotRegion> ordered;
        const ReadStatus regionStatus = orderedRegions(regions, ordered);
        if (!regionStatus.ok())
            return regionStatus;

        try
        {
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            if (!file)
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot output could not be opened");

            SnapshotHeaderV2 header{};
            std::memcpy(header.magic, kMagic, sizeof(header.magic));
            header.version = kVersionV2;
            header.metadataSize = static_cast<std::uint64_t>(serialized.value.size());
            header.regionCount = static_cast<std::uint64_t>(ordered.size());
            file.write(reinterpret_cast<const char*>(&header), sizeof(header));
            file.write(reinterpret_cast<const char*>(serialized.value.data()),
                static_cast<std::streamsize>(serialized.value.size()));
            if (!file)
                return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                    "snapshot metadata write failed");
            return writeRegions(file, ordered);
        }
        catch (const std::exception& exception)
        {
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }
    }

    ReadStatus SnapshotMemoryReader::readBytes(
        std::uint64_t address,
        void* buffer,
        std::size_t size,
        ReadPolicy policy)
    {
        (void)policy;
        std::lock_guard<std::mutex> lock(mutex_);
        const auto finish = [&](ReadStatus status) {
            metrics_.record(size, status);
            return status;
        };

        if (state_ != MemoryReaderState::Ready)
            return finish(ReadStatus::failure(ReadError::NotInitialized, 0,
                "snapshot reader is not loaded"));
        if (buffer == nullptr)
            return finish(ReadStatus::failure(ReadError::InvalidBuffer, 0,
                "read buffer is null"));
        if (size == 0)
            return finish(ReadStatus::failure(ReadError::InvalidSize, 0,
                "read size must be greater than zero"));
        if (!isReadableCandidateAddress(address, size))
            return finish(ReadStatus::failure(ReadError::InvalidAddress, 0,
                "address failed centralized sanity check"));

        std::memset(buffer, 0, size);
        const std::uint64_t end = address + static_cast<std::uint64_t>(size);
        std::uint64_t cursor = address;
        std::size_t copied = 0;

        auto iterator = std::upper_bound(
            regions_.begin(), regions_.end(), cursor,
            [](std::uint64_t value, const SnapshotRegion& region) {
                return value < region.address;
            });
        if (iterator != regions_.begin())
            --iterator;

        while (iterator != regions_.end() && cursor < end)
        {
            const std::uint64_t regionStart = iterator->address;
            const std::uint64_t regionEnd = regionStart +
                static_cast<std::uint64_t>(iterator->bytes.size());
            if (cursor < regionStart)
                break;
            if (cursor >= regionEnd)
            {
                ++iterator;
                continue;
            }

            const std::uint64_t available = regionEnd - cursor;
            const std::uint64_t requested = end - cursor;
            const std::size_t chunk = static_cast<std::size_t>((std::min)(available, requested));
            const std::size_t regionOffset = static_cast<std::size_t>(cursor - regionStart);
            std::memcpy(
                static_cast<std::uint8_t*>(buffer) + copied,
                iterator->bytes.data() + regionOffset,
                chunk);
            copied += chunk;
            cursor += static_cast<std::uint64_t>(chunk);
            if (cursor < end)
                ++iterator;
        }

        if (copied == size)
            return finish(ReadStatus::success(copied));
        if (copied == 0)
            return finish(ReadStatus::failure(ReadError::Unmapped, 0,
                "snapshot contains no bytes at requested address"));
        return finish(ReadStatus::failure(ReadError::PartialRead, copied,
            "snapshot range contains an unmapped gap"));
    }

    std::unique_ptr<IScatterBatch> SnapshotMemoryReader::createScatterBatch(
        ReadPolicy policy)
    {
        (void)policy;
        try
        {
            return std::make_unique<SoftwareScatterBatch>(
                [this](std::uint64_t address, void* buffer, std::size_t size) {
                    return readBytes(address, buffer, size);
                });
        }
        catch (const std::exception&)
        {
            return nullptr;
        }
    }

    ReadResult<std::uint64_t> SnapshotMemoryReader::moduleBase(
        std::string_view moduleName)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ReadResult<std::uint64_t> result;
        if (moduleName.empty())
        {
            result.error = ReadError::InvalidSize;
            result.detail = "module name is empty";
            return result;
        }
        if (state_ != MemoryReaderState::Ready)
        {
            result.error = ReadError::NotInitialized;
            result.detail = "snapshot reader is not loaded";
            return result;
        }
        if (!hasMetadata_)
        {
            result.error = ReadError::Unavailable;
            result.detail = "snapshot module metadata is unavailable (TMZMEM01 v1)";
            return result;
        }
        const auto iterator = std::find_if(metadata_.modules.begin(), metadata_.modules.end(),
            [&](const SnapshotModuleMetadata& module) {
                return module.name == moduleName;
            });
        if (iterator == metadata_.modules.end())
        {
            result.error = ReadError::Unavailable;
            result.detail = "module is not present in snapshot metadata";
            return result;
        }
        result.value = iterator->base;
        return result;
    }

    MemoryCapabilities SnapshotMemoryReader::capabilities() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return {false, true, hasMetadata_ && !metadata_.modules.empty(), true, false};
    }

    SnapshotMetadata SnapshotMemoryReader::metadata() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return metadata_;
    }

    std::size_t SnapshotMemoryReader::regionCount() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return regions_.size();
    }

    std::uint32_t SnapshotMemoryReader::formatVersion() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return formatVersion_;
    }

    bool SnapshotMemoryReader::isInitialized() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_ == MemoryReaderState::Ready;
    }

    MemoryReaderStatus SnapshotMemoryReader::status() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return {
            state_,
            "Snapshot",
            {metadata_.processName, 0},
            detail_,
        };
    }

    ReadMetrics SnapshotMemoryReader::metrics() const noexcept
    {
        return metrics_.snapshot();
    }
}
