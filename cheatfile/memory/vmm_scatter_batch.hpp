#pragma once

#include "scatter_batch.hpp"
#include "vmm_memory_reader.hpp"

#include <mutex>
#include <vector>

namespace memory
{
    class VmmScatterBatch final : public IScatterBatch
    {
    public:
        VmmScatterBatch(std::shared_ptr<VmmReaderState> state, ReadPolicy policy);
        ~VmmScatterBatch() override = default;

        ReadStatus add(
            std::uint64_t address,
            void* buffer,
            std::size_t size) override;

        ReadStatus execute() override;
        ScatterItemStatus itemStatus(std::size_t index) const override;
        std::size_t size() const noexcept override;
        ReadStatus status() const override;
        void clear() noexcept override;

    private:
        struct Item
        {
            std::uint64_t address{};
            void* buffer{};
            std::size_t size{};
            DWORD bytesRead{};
            ReadStatus status{};
        };

        std::shared_ptr<VmmReaderState> state_;
        ReadPolicy policy_{};
        ScatterSession session_;
        std::vector<Item> items_;
        mutable std::mutex mutex_;
        ReadStatus lastStatus_{};
        bool prepareFailed_{false};
        bool executed_{false};
    };
}
