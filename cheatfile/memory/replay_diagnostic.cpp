#include "replay_diagnostic.hpp"

#include "memory_diagnostics.hpp"
#include "mock_memory_reader.hpp"
#include "snapshot_memory_reader.hpp"
#include "../runtime_context.hpp"
#include "../runtime_parser.hpp"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <vector>

namespace memory
{
    namespace
    {
        class TestRunner
        {
        public:
            void expect(bool condition, const char* label)
            {
                if (condition)
                {
                    std::cout << "[PASS] " << label << '\n';
                    return;
                }
                ++failures_;
                std::cout << "[FAIL] " << label << '\n';
            }

            [[nodiscard]] int failures() const noexcept { return failures_; }

        private:
            int failures_{};
        };

        std::vector<std::uint8_t> replayBytes()
        {
            return {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
        }

        bool parserCanStart(RuntimeContext& context)
        {
            runtime_parser::ProductionParser parser(context);
            const runtime_parser::ParseResult result = parser.resolveWorld();
            // The supplied project intentionally has no validated game-global
            // root.  Reaching this explicit Unresolved result is the expected
            // fail-closed production behavior; it is not a layout guess.
            return result.state == runtime_parser::ParseState::Unresolved;
        }
    }

    int runReplayDiagnostic(const MemoryCliOptions& options)
    {
        if (options.config.backend != MemoryBackendType::Snapshot)
        {
            std::cerr << "[FAIL] replay requires --memory-backend snapshot\n";
            return 2;
        }
        if (options.config.snapshot.file.empty())
        {
            std::cerr << "[FAIL] replay requires --snapshot-file\n";
            return 2;
        }

        SnapshotMemoryReader reader;
        const ReadStatus loadStatus = reader.load(
            options.config.snapshot.file.string());
        if (!loadStatus.ok())
        {
            std::cerr << "[FAIL] snapshot load error=" << toString(loadStatus.error)
                      << " (" << loadStatus.detail << ")\n";
            return 1;
        }

        const MemoryReaderStatus status = reader.status();
        std::cout << "[PASS] replay backend=" << status.backend
                  << " state=" << toString(status.state)
                  << " version=" << reader.formatVersion()
                  << " regions=" << reader.regionCount() << '\n';
        const SnapshotMetadata snapshotMetadata = reader.metadata();
        if (snapshotMetadata.processName.empty() && snapshotMetadata.modules.empty())
        {
            std::cout << "[UNRESOLVED] snapshot module metadata unavailable\n";
        }
        else
        {
            std::cout << "[MEM] snapshot metadata: process="
                      << (snapshotMetadata.processName.empty()
                          ? "<unavailable>" : snapshotMetadata.processName)
                      << " pointer_width=" << static_cast<unsigned>(snapshotMetadata.pointerWidth)
                      << " capture_timestamp=" << snapshotMetadata.captureTimestamp
                      << " modules=" << snapshotMetadata.modules.size() << '\n';
            constexpr std::size_t kMaximumDisplayedModules = 16;
            const std::size_t displayedModules =
                (std::min)(snapshotMetadata.modules.size(), kMaximumDisplayedModules);
            for (std::size_t index = 0; index < displayedModules; ++index)
            {
                const SnapshotModuleMetadata& module = snapshotMetadata.modules[index];
                std::cout << "[MEM] module: " << module.name << " base=0x"
                          << std::hex << module.base << std::dec
                          << " size=0x" << std::hex << module.size << std::dec << '\n';
            }
            if (snapshotMetadata.modules.size() > displayedModules)
                std::cout << "[MEM] module metadata display truncated at "
                          << kMaximumDisplayedModules << " entries\n";
        }
        printMemoryDiagnostics(reader, std::cout, options.config.vmm.processName, true);

        RuntimeContext context(reader, options.config.vmm.processName);
        const bool parserStarted = parserCanStart(context);
        std::cout << (parserStarted ? "[PASS] " : "[FAIL] ")
                  << "production parser replay entrypoint\n";
        const runtime_parser::ParseResult result =
            runtime_parser::ProductionParser(context).resolveWorld();
        std::cout << "[" << (result.state == runtime_parser::ParseState::Unresolved
            ? "UNRESOLVED" : result.ok() ? "PASS" : "FAIL")
            << "] parser state=" << (result.state == runtime_parser::ParseState::Resolved
                ? "Resolved" : result.state == runtime_parser::ParseState::Failed
                    ? "Failed" : "Unresolved") << '\n';
        printMemoryDiagnostics(reader, std::cout, options.config.vmm.processName, true);
        return parserStarted ? 0 : 1;
    }

    int runProductionReplayIntegrationTests()
    {
        TestRunner tests;
        const std::string path = "production_replay_test.tmzmem";
        const SnapshotMetadata metadata{
            "Discovery.exe",
            {{"Discovery.exe", 0x140000000ULL, 0x01000000ULL}},
            123456789ULL,
            8,
        };
        const std::vector<SnapshotRegion> regions = {
            {0x10000, replayBytes()},
        };

        tests.expect(SnapshotMemoryReader::writeWithMetadata(
            path, regions, metadata).ok(), "production replay v2 snapshot write");

        SnapshotMemoryReader first;
        tests.expect(first.load(path).ok() && first.formatVersion() == 2,
            "production replay v2 snapshot load");
        const ReadResult<std::uint64_t> firstModule = first.moduleBase("Discovery.exe");
        tests.expect(firstModule.ok() && firstModule.value == metadata.modules[0].base,
            "production replay module metadata");
        MemoryCliOptions replayOptions;
        replayOptions.command = MemoryCommand::Replay;
        replayOptions.config.backend = MemoryBackendType::Snapshot;
        replayOptions.config.snapshot.file = path;
        tests.expect(runReplayDiagnostic(replayOptions) == 0,
            "production replay diagnostic entrypoint");
        RuntimeContext firstContext(first);
        runtime_parser::ProductionParser firstParser(firstContext);
        const runtime_parser::ParseResult firstParse = firstParser.resolveWorld();
        tests.expect(firstParse.state == runtime_parser::ParseState::Unresolved,
            "production parser uses explicit unresolved root");
        const ReadStatus firstProbe = firstParser.probeRead(0x10000, 4);
        tests.expect(firstProbe.ok() && firstProbe.bytesRead == 4,
            "production parser injected reader success");

        SnapshotMemoryReader second;
        tests.expect(second.load(path).ok(), "production replay second load");
        RuntimeContext secondContext(second);
        runtime_parser::ProductionParser secondParser(secondContext);
        const runtime_parser::ParseResult secondParse = secondParser.resolveWorld();
        const ReadStatus secondProbe = secondParser.probeRead(0x10000, 4);
        tests.expect(firstParse.state == secondParse.state &&
            firstParse.world == secondParse.world &&
            firstProbe.error == secondProbe.error &&
            firstProbe.bytesRead == secondProbe.bytesRead,
            "deterministic production replay");

        MockMemoryReader mock;
        tests.expect(mock.initialize().ok() && mock.addRegion(
            0x10000, replayBytes()).ok(), "mock parser integration setup");
        RuntimeContext mockContext(mock);
        runtime_parser::ProductionParser mockParser(mockContext);
        tests.expect(parserCanStart(mockContext) &&
            mockParser.probeRead(0x10000, 4).ok(),
            "mock parser success injection");
        mock.setFault(MockReadFault::ApiFailure);
        tests.expect(!mockParser.probeRead(0x10000, 4).ok(),
            "mock parser API failure is fail-closed");
        mock.setFault(MockReadFault::PartialRead, 2);
        tests.expect(mockParser.probeRead(0x10000, 4).error == ReadError::PartialRead,
            "mock parser partial read is fail-closed");
        mock.setFault(MockReadFault::ZeroByte);
        tests.expect(mockParser.probeRead(0x10000, 4).error == ReadError::ZeroByteRead,
            "mock parser zero-byte read is fail-closed");
        mock.setFault(MockReadFault::InvalidAddress);
        tests.expect(mockParser.probeRead(0x10000, 4).error == ReadError::InvalidAddress,
            "mock parser invalid-address injection");

        std::remove(path.c_str());
        std::cout << (tests.failures() == 0
            ? "[PASS] production replay integration tests\n"
            : "[FAIL] production replay integration tests failed\n");
        return tests.failures() == 0 ? 0 : 1;
    }
}
