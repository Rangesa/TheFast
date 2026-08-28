#include "software_scatter_batch.hpp"

#include <cstring>
#include <utility>

namespace memory
{
    SoftwareScatterBatch::SoftwareScatterBatch(
        Operation readOperation,
        MetricSink metrics,
        PrepareOperation prepareOperation,
        ExecuteOperation executeOperation)
        : readOperation_(std::move(readOperation)),
          metrics_(std::move(metrics)),
          prepareOperation_(std::move(prepareOperation)),
          executeOperation_(std::move(executeOperation))
    {
        if (!readOperation_)
        {
            lastStatus_ = ReadStatus::failure(ReadError::NotInitialized, 0,
                "software scatter read operation is not configured");
        }
    }

    ReadStatus SoftwareScatterBatch::add(
        std::uint64_t address,
        void* buffer,
        std::size_t size)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!readOperation_)
            return lastStatus_;
        if (executed_)
        {
            lastStatus_ = ReadStatus::failure(ReadError::ApiFailure, 0,
                "scatter batch must be cleared before adding new ranges");
            return lastStatus_;
        }
        if (buffer == nullptr)
        {
            lastStatus_ = ReadStatus::failure(ReadError::InvalidBuffer, 0,
                "scatter buffer is null");
            return lastStatus_;
        }
        if (size == 0)
        {
            lastStatus_ = ReadStatus::failure(ReadError::InvalidSize, 0,
                "scatter size must be greater than zero");
            return lastStatus_;
        }
        if (!isReadableCandidateAddress(address, size))
        {
            lastStatus_ = ReadStatus::failure(ReadError::InvalidAddress, 0,
                "scatter address failed centralized sanity check");
            return lastStatus_;
        }

        std::memset(buffer, 0, size);

        if (prepareOperation_)
        {
            const ReadStatus prepareStatus = prepareOperation_(address, buffer, size);
            if (!prepareStatus.ok())
            {
                prepareFailed_ = true;
                lastStatus_ = prepareStatus;
                return lastStatus_;
            }
        }

        items_.push_back({
            address,
            buffer,
            size,
            ReadStatus::failure(ReadError::ApiFailure, 0,
                "scatter item is pending execution"),
        });
        lastStatus_ = ReadStatus::success(0);
        return lastStatus_;
    }

    ReadStatus SoftwareScatterBatch::execute()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!readOperation_)
            return lastStatus_;
        if (prepareFailed_)
        {
            if (metrics_)
                metrics_(false);
            return lastStatus_;
        }
        if (items_.empty())
        {
            lastStatus_ = ReadStatus::failure(ReadError::InvalidSize, 0,
                "scatter batch is empty");
            if (metrics_)
                metrics_(false);
            return lastStatus_;
        }
        if (executeOperation_)
        {
            const ReadStatus executeStatus = executeOperation_();
            if (!executeStatus.ok())
            {
                for (Item& item : items_)
                    item.status = executeStatus;
                executed_ = true;
                if (metrics_)
                    metrics_(false);
                lastStatus_ = executeStatus;
                return lastStatus_;
            }
        }

        bool allOk = true;
        ReadStatus firstFailure = ReadStatus::success(0);
        std::size_t totalBytes = 0;
        for (Item& item : items_)
        {
            std::memset(item.buffer, 0, item.size);
            item.status = readOperation_(item.address, item.buffer, item.size);
            totalBytes += item.status.bytesRead;
            if (!item.status.ok() && allOk)
            {
                allOk = false;
                firstFailure = item.status;
            }
        }

        executed_ = true;
        if (metrics_)
            metrics_(allOk);
        lastStatus_ = allOk ? ReadStatus::success(totalBytes) : firstFailure;
        return lastStatus_;
    }

    ScatterItemStatus SoftwareScatterBatch::itemStatus(std::size_t index) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (index >= items_.size())
        {
            return {
                0,
                0,
                ReadStatus::failure(ReadError::InvalidSize, 0,
                    "scatter item index out of range"),
            };
        }
        const Item& item = items_[index];
        return {item.address, item.size, item.status};
    }

    std::size_t SoftwareScatterBatch::size() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_.size();
    }

    ReadStatus SoftwareScatterBatch::status() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return lastStatus_;
    }

    void SoftwareScatterBatch::clear() noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        items_.clear();
        prepareFailed_ = false;
        executed_ = false;
        lastStatus_ = ReadStatus::success(0);
    }
}
