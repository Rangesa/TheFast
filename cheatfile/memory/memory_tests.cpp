#include "memory_tests.hpp"

#include "mock_memory_reader.hpp"
#include "snapshot_memory_reader.hpp"

#include <array>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <vector>

namespace memory
{
    namespace
    {
        class TestRunner
        {
        public:
            void expect(bool condition, const char* name)
            {
                if (condition)
                {
                    std::cout << "[PASS] " << name << '\n';
                    return;
                }
                ++failures_;
                std::cout << "[FAIL] " << name << '\n';
            }

            [[nodiscard]] int failures() const noexcept { return failures_; }

        private:
            int failures_{};
        };

        std::vector<std::uint8_t> bytes(std::initializer_list<std::uint8_t> values)
        {
            return {values};
        }

        template <typename T>
        void appendScalar(std::vector<std::uint8_t>& output, T value)
        {
            const std::size_t oldSize = output.size();
            output.resize(oldSize + sizeof(T));
            std::memcpy(output.data() + oldSize, &value, sizeof(T));
        }

        bool writeRawSnapshot(const std::string& path,
            const std::vector<std::uint8_t>& content)
        {
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            if (!file)
                return false;
            file.write(reinterpret_cast<const char*>(content.data()),
                static_cast<std::streamsize>(content.size()));
            return static_cast<bool>(file);
        }
    }

    int runMemoryUnitTests()
    {
        TestRunner tests;
        MockMemoryReader reader;
        tests.expect(reader.initialize().ok(), "MockMemoryReader startup");
        tests.expect(reader.addRegion(0x10000, bytes({1, 2, 3, 4, 5, 6, 7, 8})).ok(),
            "MockMemoryReader mapped region");

        const ReadResult<std::uint32_t> success = reader.read<std::uint32_t>(0x10000);
        tests.expect(success.ok() && success.bytesRead == sizeof(std::uint32_t) &&
            success.value == 0x04030201U,
            "read<T> success");

        reader.setFault(MockReadFault::ApiFailure);
        const ReadResult<std::uint64_t> apiFailure = reader.read<std::uint64_t>(0x10000);
        tests.expect(!apiFailure.ok() && apiFailure.error == ReadError::ApiFailure &&
            apiFailure.value == 0,
            "read<T> API failure does not expose default as success");

        reader.setFault(MockReadFault::PartialRead, 4);
        const ReadResult<std::uint64_t> partial = reader.read<std::uint64_t>(0x10000);
        tests.expect(!partial.ok() && partial.error == ReadError::PartialRead &&
            partial.bytesRead == 4 && partial.value == 0,
            "read<T> partial read is first-class error");

        reader.setFault(MockReadFault::ZeroByte);
        const ReadResult<std::uint32_t> zero = reader.read<std::uint32_t>(0x10000);
        tests.expect(!zero.ok() && zero.error == ReadError::ZeroByteRead &&
            zero.bytesRead == 0 && zero.value == 0,
            "zero-byte read is not success");

        reader.setFault(MockReadFault::None);
        const ReadResult<std::uint32_t> invalid = reader.read<std::uint32_t>(0x1000);
        tests.expect(!invalid.ok() && invalid.error == ReadError::InvalidAddress,
            "central invalid-address rejection");
        const ReadResult<std::uint32_t> unmapped = reader.read<std::uint32_t>(0x20000);
        tests.expect(!unmapped.ok() && unmapped.error == ReadError::Unmapped,
            "unmapped read failure");
        const ReadStatus nullBuffer = reader.readBytes(0x10000, nullptr, 4);
        tests.expect(!nullBuffer.ok() && nullBuffer.error == ReadError::InvalidBuffer,
            "short/null buffer failure");

        reader.setFault(MockReadFault::ShortBuffer);
        std::array<std::uint8_t, 4> shortBuffer{};
        const ReadStatus injectedShortBuffer = reader.readBytes(
            0x10000, shortBuffer.data(), shortBuffer.size());
        tests.expect(!injectedShortBuffer.ok() &&
            injectedShortBuffer.error == ReadError::InvalidBuffer,
            "injected short-buffer failure");

        reader.setFault(MockReadFault::None);
        const ReadResult<std::vector<std::uint16_t>> array =
            reader.readArray<std::uint16_t>(0x10000, 2);
        tests.expect(array.ok() && array.value.size() == 2 &&
            array.bytesRead == sizeof(std::uint16_t) * 2,
            "array read success");
        const std::size_t overflowingCount =
            (std::numeric_limits<std::size_t>::max)() / sizeof(std::uint64_t) + 1;
        const ReadResult<std::vector<std::uint64_t>> overflow =
            reader.readArray<std::uint64_t>(0x10000, overflowingCount);
        tests.expect(!overflow.ok() && overflow.error == ReadError::Overflow,
            "array byte-count overflow rejection");
        const std::size_t dwordOverflowCount =
            static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()) /
                sizeof(std::uint64_t) + 1;
        const ReadResult<std::vector<std::uint64_t>> dwordOverflow =
            reader.readArray<std::uint64_t>(0x10000, dwordOverflowCount);
        tests.expect(!dwordOverflow.ok() && dwordOverflow.error == ReadError::Overflow,
            "array DWORD conversion overflow rejection");

        reader.setScatterPrepareFailure(true);
        auto prepareBatch = reader.createScatterBatch();
        std::uint32_t prepareValue = 0;
        tests.expect(prepareBatch != nullptr &&
            !prepareBatch->add(0x10000, &prepareValue, sizeof(prepareValue)).ok() &&
            !prepareBatch->execute().ok() &&
            prepareBatch->status().error == ReadError::ApiFailure,
            "scatter prepare failure is not success");

        reader.setScatterPrepareFailure(false);
        reader.setScatterExecuteFailure(true);
        auto executeBatch = reader.createScatterBatch();
        std::uint32_t executeValue = 0;
        tests.expect(executeBatch != nullptr &&
            executeBatch->add(0x10000, &executeValue, sizeof(executeValue)).ok() &&
            executeBatch->execute().error == ReadError::ApiFailure,
            "scatter execute failure is reported");

        reader.setScatterExecuteFailure(false);
        reader.setFault(MockReadFault::PartialRead, 2);
        auto partialBatch = reader.createScatterBatch();
        std::uint64_t partialValue = 0;
        tests.expect(partialBatch != nullptr &&
            partialBatch->add(0x10000, &partialValue, sizeof(partialValue)).ok() &&
            partialBatch->execute().error == ReadError::PartialRead &&
            partialBatch->itemStatus(0).status.bytesRead == 2,
            "scatter partial result is visible per item");

        reader.setFault(MockReadFault::None);
        const ReadMetrics metrics = reader.metrics();
        tests.expect(metrics.calls >= 8 && metrics.failures >= 4 &&
            metrics.partialReads >= 2 && metrics.invalidAddressRejects >= 1 &&
            metrics.scatterBatches >= 3 && metrics.scatterFailures >= 2,
            "read metrics count failures and scatter results");

        const std::string snapshotPath = "memory_reader_test.snapshot";
        const std::vector<SnapshotRegion> snapshotRegions = {
            {0x11000, bytes({10, 20, 30, 40})},
            {0x11008, bytes({50, 60, 70, 80})},
        };
        tests.expect(SnapshotMemoryReader::write(snapshotPath, snapshotRegions).ok(),
            "snapshot file write");

        SnapshotMemoryReader snapshot;
        tests.expect(snapshot.load(snapshotPath).ok(), "snapshot reader load");
        const ReadResult<std::uint32_t> replayA = snapshot.read<std::uint32_t>(0x11000);
        const ReadResult<std::uint32_t> replayB = snapshot.read<std::uint32_t>(0x11000);
        tests.expect(replayA.ok() && replayB.ok() && replayA.value == replayB.value &&
            replayA.bytesRead == replayB.bytesRead,
            "snapshot deterministic replay");

        std::uint8_t crossing[8]{};
        const ReadStatus gap = snapshot.readBytes(0x11002, crossing, sizeof(crossing));
        tests.expect(!gap.ok() && gap.error == ReadError::PartialRead && gap.bytesRead == 2,
            "snapshot unmapped gap is partial failure");
        const ReadResult<std::uint32_t> snapshotUnmapped = snapshot.read<std::uint32_t>(0x12000);
        tests.expect(!snapshotUnmapped.ok() && snapshotUnmapped.error == ReadError::Unmapped,
            "snapshot unmapped page failure");
        tests.expect(snapshot.moduleBase("Discovery.exe").error == ReadError::Unavailable,
            "snapshot v1 module metadata remains explicitly unavailable");

        const std::string v2Path = "memory_reader_test_v2.snapshot";
        const SnapshotMetadata metadata{
            "Discovery.exe",
            {{"Discovery.exe", 0x140000000ULL, 0x01000000ULL}},
            42,
            8,
        };
        tests.expect(SnapshotMemoryReader::writeWithMetadata(
            v2Path, snapshotRegions, metadata).ok(),
            "snapshot v2 metadata write");
        SnapshotMemoryReader snapshotV2;
        const ReadStatus v2Load = snapshotV2.load(v2Path);
        const ReadResult<std::uint64_t> v2Module = snapshotV2.moduleBase("Discovery.exe");
        tests.expect(v2Load.ok() && snapshotV2.formatVersion() == 2 &&
            snapshotV2.capabilities().moduleMetadata && v2Module.ok() &&
            v2Module.value == metadata.modules[0].base,
            "snapshot v2 metadata load and moduleBase contract");

        const std::string invalidMagicPath = "memory_reader_invalid_magic.snapshot";
        std::vector<std::uint8_t> invalidMagic(24, 0);
        appendScalar(invalidMagic, std::uint32_t{1});
        tests.expect(writeRawSnapshot(invalidMagicPath, invalidMagic) &&
            snapshotV2.load(invalidMagicPath).error == ReadError::SnapshotFormat,
            "snapshot invalid magic");

        const std::string unsupportedVersionPath = "memory_reader_unsupported.snapshot";
        std::vector<std::uint8_t> unsupportedVersion;
        unsupportedVersion.insert(unsupportedVersion.end(),
            {'T', 'M', 'Z', 'M', 'E', 'M', '0', '1'});
        appendScalar(unsupportedVersion, std::uint32_t{99});
        appendScalar(unsupportedVersion, std::uint32_t{0});
        appendScalar(unsupportedVersion, std::uint64_t{0});
        tests.expect(writeRawSnapshot(unsupportedVersionPath, unsupportedVersion) &&
            snapshotV2.load(unsupportedVersionPath).error == ReadError::Unsupported,
            "snapshot unsupported version");

        const std::string truncatedMetadataPath = "memory_reader_truncated_metadata.snapshot";
        std::vector<std::uint8_t> truncatedMetadata;
        truncatedMetadata.insert(truncatedMetadata.end(),
            {'T', 'M', 'Z', 'M', 'E', 'M', '0', '1'});
        appendScalar(truncatedMetadata, std::uint32_t{2});
        appendScalar(truncatedMetadata, std::uint32_t{0});
        appendScalar(truncatedMetadata, std::uint64_t{32});
        appendScalar(truncatedMetadata, std::uint64_t{0});
        appendScalar(truncatedMetadata, std::uint32_t{1});
        tests.expect(writeRawSnapshot(truncatedMetadataPath, truncatedMetadata) &&
            snapshotV2.load(truncatedMetadataPath).error == ReadError::SnapshotFormat,
            "snapshot truncated metadata");

        const std::string truncatedRegionPath = "memory_reader_truncated_region.snapshot";
        std::vector<std::uint8_t> truncatedRegion;
        truncatedRegion.insert(truncatedRegion.end(),
            {'T', 'M', 'Z', 'M', 'E', 'M', '0', '1'});
        appendScalar(truncatedRegion, std::uint32_t{1});
        appendScalar(truncatedRegion, std::uint32_t{0});
        appendScalar(truncatedRegion, std::uint64_t{1});
        appendScalar(truncatedRegion, std::uint64_t{0x10000});
        appendScalar(truncatedRegion, std::uint64_t{8});
        truncatedRegion.push_back(1);
        tests.expect(writeRawSnapshot(truncatedRegionPath, truncatedRegion) &&
            snapshotV2.load(truncatedRegionPath).error == ReadError::SnapshotFormat,
            "snapshot truncated region");

        tests.expect(!snapshotV2.loadRegions({
            {0x10000, bytes({1, 2, 3, 4})},
            {0x10002, bytes({5, 6, 7, 8})},
        }).ok(), "snapshot overlapping regions rejected");
        tests.expect(!snapshotV2.loadRegions({
            {0xFFFFFFFFFFFFULL, bytes({1, 2})},
        }).ok(), "snapshot address overflow rejected");

        std::remove(snapshotPath.c_str());
        std::remove(v2Path.c_str());
        std::remove(invalidMagicPath.c_str());
        std::remove(unsupportedVersionPath.c_str());
        std::remove(truncatedMetadataPath.c_str());
        std::remove(truncatedRegionPath.c_str());
        reader.shutdown();
        tests.expect(!reader.isInitialized(), "MockMemoryReader clean shutdown");

        std::cout << (tests.failures() == 0 ? "[PASS] all memory unit tests\n" :
            "[FAIL] memory unit tests failed\n");
        return tests.failures() == 0 ? 0 : 1;
    }
}
