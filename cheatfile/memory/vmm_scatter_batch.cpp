#include "vmm_scatter_batch.hpp"

#include <cstring>
#include <limits>

namespace memory
{
    VmmScatterBatch::VmmScatterBatch(
        std::shared_ptr<VmmReaderState> state,
        ReadPolicy policy)
        : state_(std::move(state)), policy_(policy)
    {
        if (state_ && policy_.cache == ReadCachePolicy::Default)
            policy_ = state_->defaultPolicy;
        if (!state_ || !state_->session.isOpen() || !state_->target.resolved())
        {
            lastStatus_ = ReadStatus::failure(ReadError::NotInitialized, 0,
                "cannot create scatter batch before VMM reader initialization");
            return;
        }

        std::lock_guard<std::mutex> lock(state_->apiMutex);
        lastStatus_ = session_.open(
            state_->session.nativeHandle(),
            state_->target.pid,
            toVmmdllFlags(policy_));
    }

    ReadStatus VmmScatterBatch::add(
        std::uint64_t address,
        void* buffer,
        std::size_t size)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!session_.isOpen())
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
            state_->metrics.record(size, lastStatus_);
            return lastStatus_;
        }
        if (size > static_cast<std::size_t>((std::numeric_limits<DWORD>::max)()))
        {
            lastStatus_ = ReadStatus::failure(ReadError::Overflow, 0,
                "scatter size exceeds VMMDLL DWORD limit");
            return lastStatus_;
        }

        std::memset(buffer, 0, size);

        Item item;
        item.address = address;
        item.buffer = buffer;
        item.size = size;
        item.bytesRead = 0;
        item.status = ReadStatus::failure(ReadError::ApiFailure, 0,
            "scatter item has not executed");

        {
            std::lock_guard<std::mutex> apiLock(state_->apiMutex);
            if (!VMMDLL_Scatter_PrepareEx(
                session_.nativeHandle(),
                address,
                static_cast<DWORD>(size),
                static_cast<PBYTE>(buffer),
                &item.bytesRead))
            {
                prepareFailed_ = true;
                item.status = ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMMDLL_Scatter_PrepareEx failed");
                items_.push_back(item);
                lastStatus_ = item.status;
                return lastStatus_;
            }
        }

        item.status = ReadStatus::failure(ReadError::ApiFailure, 0,
            "scatter item is pending execution");
        items_.push_back(item);
        lastStatus_ = ReadStatus::success(0);
        return lastStatus_;
    }

    ReadStatus VmmScatterBatch::execute()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!session_.isOpen())
            return lastStatus_;
        if (prepareFailed_)
        {
            lastStatus_ = ReadStatus::failure(ReadError::ApiFailure, 0,
                "scatter execute skipped after prepare failure");
            state_->metrics.recordScatter(false);
            return lastStatus_;
        }
        if (items_.empty())
        {
            lastStatus_ = ReadStatus::failure(ReadError::InvalidSize, 0,
                "scatter batch is empty");
            state_->metrics.recordScatter(false);
            return lastStatus_;
        }

        for (Item& item : items_)
        {
            item.bytesRead = 0;
            if (item.buffer != nullptr)
                std::memset(item.buffer, 0, item.size);
        }

        BOOL apiOk = FALSE;
        {
            std::lock_guard<std::mutex> apiLock(state_->apiMutex);
            apiOk = VMMDLL_Scatter_ExecuteRead(session_.nativeHandle());
        }
        if (!apiOk)
        {
            ReadStatus firstFailure = ReadStatus::success(0);
            bool haveFailure = false;
            for (Item& item : items_)
            {
                if (item.bytesRead > item.size)
                {
                    item.status = ReadStatus::failure(ReadError::ApiFailure,
                        item.bytesRead, "scatter returned an invalid byte count");
                }
                else if (item.bytesRead != 0 && item.bytesRead < item.size)
                {
                    item.status = ReadStatus::failure(ReadError::PartialRead,
                        item.bytesRead,
                        "VMMDLL_Scatter_ExecuteRead failed after a partial read");
                }
                else
                {
                    item.status = ReadStatus::failure(ReadError::ApiFailure,
                        item.bytesRead, "VMMDLL_Scatter_ExecuteRead failed");
                }
                state_->metrics.record(item.size, item.status);
                if (!item.status.ok() && !haveFailure)
                {
                    firstFailure = item.status;
                    haveFailure = true;
                }
            }
            executed_ = true;
            state_->metrics.recordScatter(false);
            lastStatus_ = haveFailure ? firstFailure : ReadStatus::failure(
                ReadError::ApiFailure, 0, "VMMDLL_Scatter_ExecuteRead failed");
            return lastStatus_;
        }

        bool allOk = true;
        ReadStatus firstFailure = ReadStatus::success(0);
        std::size_t totalBytes = 0;
        for (Item& item : items_)
        {
            totalBytes += item.bytesRead;
            if (item.bytesRead == item.size)
            {
                item.status = ReadStatus::success(item.bytesRead);
            }
            else if (item.bytesRead == 0)
            {
                item.status = ReadStatus::failure(ReadError::ZeroByteRead, 0,
                    "scatter item returned zero bytes");
            }
            else
            {
                item.status = ReadStatus::failure(ReadError::PartialRead, item.bytesRead,
                    "scatter item returned fewer bytes than requested");
            }

            state_->metrics.record(item.size, item.status);
            if (!item.status.ok() && allOk)
            {
                firstFailure = item.status;
                allOk = false;
            }
        }

        executed_ = true;
        state_->metrics.recordScatter(allOk);
        lastStatus_ = allOk
            ? ReadStatus::success(totalBytes)
            : firstFailure;
        return lastStatus_;
    }

    ScatterItemStatus VmmScatterBatch::itemStatus(std::size_t index) const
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

    std::size_t VmmScatterBatch::size() const noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_.size();
    }

    ReadStatus VmmScatterBatch::status() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return lastStatus_;
    }

    void VmmScatterBatch::clear() noexcept
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (session_.isOpen() && state_)
        {
            std::lock_guard<std::mutex> apiLock(state_->apiMutex);
            if (!VMMDLL_Scatter_Clear(
                session_.nativeHandle(),
                state_->target.pid,
                toVmmdllFlags(policy_)))
            {
                lastStatus_ = ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMMDLL_Scatter_Clear failed");
            }
        }
        items_.clear();
        prepareFailed_ = false;
        executed_ = false;
        if (lastStatus_.ok())
            lastStatus_ = ReadStatus::success(0);
    }
}
