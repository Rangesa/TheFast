#include "memory_factory.hpp"

#include "mock_memory_reader.hpp"
#include "snapshot_memory_reader.hpp"
#include "vmm_memory_reader.hpp"

#include <utility>

namespace memory
{
    const char* toString(MemoryBackendType type) noexcept
    {
        switch (type)
        {
        case MemoryBackendType::Vmm: return "VMM";
        case MemoryBackendType::Snapshot: return "Snapshot";
        case MemoryBackendType::Mock: return "Mock";
        }
        return "Unknown";
    }

    MemoryReaderFactoryResult createMemoryReader(const MemoryConfig& config)
    {
        MemoryReaderFactoryResult result;
        switch (config.backend)
        {
        case MemoryBackendType::Vmm:
        {
            VmmSession session;
            VmmSessionConfig sessionConfig;
            sessionConfig.arguments = config.vmm.sessionArguments;
            result.status = session.open(sessionConfig);
            if (!result.status.ok())
                return result;

            const ReadResult<ProcessTarget> target = VmmProcessResolver::resolve(
                session, config.vmm.processName);
            if (!target.ok())
            {
                result.status = ReadStatus::failure(
                    target.error,
                    target.bytesRead,
                    "VMM initialized, but PID resolution failed: " + target.detail);
                return result;
            }

            auto reader = std::make_unique<VmmMemoryReader>();
            result.status = reader->initialize(
                std::move(session), target.value, config.vmm.defaultReadPolicy);
            if (!result.status.ok())
                return result;
            result.reader = std::move(reader);
            return result;
        }

        case MemoryBackendType::Snapshot:
        {
            if (config.snapshot.file.empty())
            {
                result.status = ReadStatus::failure(ReadError::InvalidSize, 0,
                    "snapshot backend requires --snapshot-file");
                return result;
            }
            auto reader = std::make_unique<SnapshotMemoryReader>();
            result.status = reader->load(config.snapshot.file.string());
            if (!result.status.ok())
                return result;
            result.reader = std::move(reader);
            return result;
        }

        case MemoryBackendType::Mock:
        {
            auto reader = std::make_unique<MockMemoryReader>();
            result.status = reader->initialize();
            if (!result.status.ok())
                return result;
            result.reader = std::move(reader);
            return result;
        }
        }

        result.status = ReadStatus::failure(ReadError::Unsupported, 0,
            "unknown memory backend type");
        return result;
    }
}
