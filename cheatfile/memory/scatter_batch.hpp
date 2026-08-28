#pragma once

#include "memory_types.hpp"

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace memory
{
    struct ScatterItemStatus
    {
        std::uint64_t address{};
        std::size_t size{};
        ReadStatus status{};
    };

    class IScatterBatch
    {
    public:
        virtual ~IScatterBatch() = default;

        virtual ReadStatus add(
            std::uint64_t address,
            void* buffer,
            std::size_t size) = 0;

        // The caller owns the buffer and must keep it alive and unchanged
        // until execute() completes (the VMM backend uses PrepareEx).

        virtual ReadStatus execute() = 0;
        virtual ScatterItemStatus itemStatus(std::size_t index) const = 0;
        virtual std::size_t size() const noexcept = 0;
        virtual ReadStatus status() const = 0;
        virtual void clear() noexcept = 0;
    };

    template <typename T>
    ReadStatus addValue(IScatterBatch& batch, std::uint64_t address, T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>,
            "scatter values must be trivially copyable");
        value = T{};
        return batch.add(address, &value, sizeof(T));
    }
}
