#pragma once

#include "memory_reader.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace memory
{
    enum class MemoryBackendType
    {
        Vmm,
        Snapshot,
        Mock,
    };

    [[nodiscard]] const char* toString(MemoryBackendType type) noexcept;

    struct VmmMemoryConfig
    {
        std::string processName{"Discovery.exe"};
        std::vector<std::string> sessionArguments;
        ReadPolicy defaultReadPolicy{ReadPolicy::correctness()};
    };

    struct SnapshotMemoryConfig
    {
        std::filesystem::path file;
    };

    struct MockMemoryConfig
    {
    };

    struct MemoryConfig
    {
        MemoryBackendType backend{MemoryBackendType::Vmm};
        VmmMemoryConfig vmm;
        SnapshotMemoryConfig snapshot;
        MockMemoryConfig mock;
    };

    struct MemoryReaderFactoryResult
    {
        std::unique_ptr<IMemoryReader> reader;
        ReadStatus status{ReadStatus::failure(ReadError::ApiFailure, 0,
            "memory reader was not created")};

        [[nodiscard]] bool ok() const noexcept
        {
            return reader != nullptr && status.ok();
        }
    };

    [[nodiscard]] MemoryReaderFactoryResult createMemoryReader(
        const MemoryConfig& config);
}
