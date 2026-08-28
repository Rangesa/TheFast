#include "mock_memory_reader.hpp"

#include "software_scatter_batch.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <utility>

namespace memory
{
    namespace
    {
        bool validRegion(std::uint64_t address, std::size_t size)
        {
            return size != 0 && isReadableCandidateAddress(address, size);
        }
    }

    ReadStatus MockMemoryReader::initialize()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        initialized_ = true;
        return ReadStatus::success(0);
    }

    void MockMemoryReader::shutdown() noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        initialized_ = false;
    }

    ReadStatus MockMemoryReader::addRegion(
        std::uint64_t address,
        std::vector<std::uint8_t> bytes)
    {
        if (!validRegion(address, bytes.size()))
            return ReadStatus::failure(ReadError::InvalidAddress, 0,
                "mock region failed address/size validation");

        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::uint64_t end = address + static_cast<std::uint64_t>(bytes.size());
            for (const Region& region : regions_)
            {
                const std::uint64_t regionEnd = region.address +
                    static_cast<std::uint64_t>(region.bytes.size());
                if (address < regionEnd && region.address < end)
                    return ReadStatus::failure(ReadError::SnapshotFormat, 0,
                        "mock regions overlap");
            }
            regions_.push_back({address, std::move(bytes)});
            std::sort(regions_.begin(), regions_.end(),
                [](const Region& left, const Region& right) {
                    return left.address < right.address;
                });
            return ReadStatus::success(0);
        }
        catch (const std::exception& exception)
        {
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }
    }

    void MockMemoryReader::clearRegions()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        regions_.clear();
    }

    void MockMemoryReader::setFault(MockReadFault fault, std::size_t partialBytes) noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fault_ = fault;
        partialBytes_ = partialBytes;
    }

    void MockMemoryReader::setScatterPrepareFailure(bool enabled) noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        scatterPrepareFailure_ = enabled;
    }

    void MockMemoryReader::setScatterExecuteFailure(bool enabled) noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        scatterExecuteFailure_ = enabled;
    }

    void MockMemoryReader::setModuleBase(std::string moduleName, std::uint64_t base)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        moduleBases_[std::move(moduleName)] = base;
    }

    ReadStatus MockMemoryReader::readNormal(
        std::uint64_t address,
        void* buffer,
        std::size_t size) const
    {
        const std::uint64_t end = address + static_cast<std::uint64_t>(size);
        std::uint64_t cursor = address;
        std::size_t copied = 0;

        auto iterator = std::upper_bound(
            regions_.begin(), regions_.end(), cursor,
            [](std::uint64_t value, const Region& region) {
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
            return ReadStatus::success(copied);
        if (copied == 0)
            return ReadStatus::failure(ReadError::Unmapped, 0,
                "mock has no mapped bytes at requested address");
        return ReadStatus::failure(ReadError::PartialRead, copied,
            "mock range contains an unmapped gap");
    }

    ReadStatus MockMemoryReader::readBytes(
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

        if (!initialized_)
            return finish(ReadStatus::failure(ReadError::NotInitialized, 0,
                "mock reader is not initialized"));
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
        switch (fault_)
        {
        case MockReadFault::ApiFailure:
            return finish(ReadStatus::failure(ReadError::ApiFailure, 0,
                "mock API failure injected"));
        case MockReadFault::ZeroByte:
            return finish(ReadStatus::failure(ReadError::ZeroByteRead, 0,
                "mock zero-byte result injected"));
        case MockReadFault::InvalidAddress:
            return finish(ReadStatus::failure(ReadError::InvalidAddress, 0,
                "mock invalid-address result injected"));
        case MockReadFault::ShortBuffer:
            return finish(ReadStatus::failure(ReadError::InvalidBuffer, 0,
                "mock short-buffer result injected"));
        case MockReadFault::PartialRead:
        {
            const std::size_t bytes = (std::min)(
                (std::max)(std::size_t{1}, partialBytes_), size - 1);
            return finish(ReadStatus::failure(ReadError::PartialRead, bytes,
                "mock partial-read result injected"));
        }
        case MockReadFault::None:
            break;
        }

        return finish(readNormal(address, buffer, size));
    }

    std::unique_ptr<IScatterBatch> MockMemoryReader::createScatterBatch(
        ReadPolicy policy)
    {
        try
        {
            return std::make_unique<SoftwareScatterBatch>(
                [this, policy](std::uint64_t address, void* buffer, std::size_t size) {
                    return readBytes(address, buffer, size, policy);
                },
                [this](bool success) {
                    metrics_.recordScatter(success);
                },
                [this](std::uint64_t, void*, std::size_t) {
                    std::lock_guard<std::mutex> lock(mutex_);
                    return scatterPrepareFailure_
                        ? ReadStatus::failure(ReadError::ApiFailure, 0,
                            "mock scatter prepare failure injected")
                        : ReadStatus::success(0);
                },
                [this]() {
                    std::lock_guard<std::mutex> lock(mutex_);
                    return scatterExecuteFailure_
                        ? ReadStatus::failure(ReadError::ApiFailure, 0,
                            "mock scatter execute failure injected")
                        : ReadStatus::success(0);
                });
        }
        catch (const std::exception&)
        {
            return nullptr;
        }
    }

    ReadResult<std::uint64_t> MockMemoryReader::moduleBase(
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
        if (!initialized_)
        {
            result.error = ReadError::NotInitialized;
            result.detail = "mock reader is not initialized";
            return result;
        }
        const auto iterator = moduleBases_.find(std::string(moduleName));
        if (iterator == moduleBases_.end())
        {
            result.error = ReadError::Unavailable;
            result.detail = "mock module base was not configured";
            return result;
        }
        if (!isReadableCandidateAddress(iterator->second))
        {
            result.error = ReadError::InvalidAddress;
            result.detail = "mock module base failed centralized address sanity check";
            return result;
        }
        result.value = iterator->second;
        return result;
    }

    MemoryCapabilities MockMemoryReader::capabilities() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return {false, true, !moduleBases_.empty(), true, false};
    }

    bool MockMemoryReader::isInitialized() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return initialized_;
    }

    MemoryReaderStatus MockMemoryReader::status() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return {
            initialized_ ? MemoryReaderState::Ready : MemoryReaderState::Disconnected,
            "Mock",
            {"Mock", initialized_ ? 1U : 0U},
            initialized_ ? "mock reader ready" : "mock reader is not initialized",
        };
    }

    ReadMetrics MockMemoryReader::metrics() const noexcept
    {
        return metrics_.snapshot();
    }
}
