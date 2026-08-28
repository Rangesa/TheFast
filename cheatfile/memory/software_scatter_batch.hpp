#pragma once

#include "scatter_batch.hpp"

#include <functional>
#include <mutex>
#include <vector>

namespace memory
{
    class SoftwareScatterBatch final : public IScatterBatch
    {
    public:
        using Operation = std::function<ReadStatus(
            std::uint64_t address,
            void* buffer,
            std::size_t size)>;
        using MetricSink = std::function<void(bool success)>;
        using PrepareOperation = std::function<ReadStatus(
            std::uint64_t address,
            void* buffer,
            std::size_t size)>;
        using ExecuteOperation = std::function<ReadStatus()>;

        explicit SoftwareScatterBatch(
            Operation readOperation,
            MetricSink metrics = {},
            PrepareOperation prepareOperation = {},
            ExecuteOperation executeOperation = {});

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
            ReadStatus status{};
        };

        Operation readOperation_;
        MetricSink metrics_;
        PrepareOperation prepareOperation_;
        ExecuteOperation executeOperation_;
        std::vector<Item> items_;
        mutable std::mutex mutex_;
        ReadStatus lastStatus_{};
        bool prepareFailed_{false};
        bool executed_{false};
    };
}
