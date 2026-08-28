#pragma once

#include "memory_types.hpp"
#include "scatter_batch.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

namespace memory
{
    class IMemoryReader
    {
    public:
        virtual ~IMemoryReader() = default;

        // This is the only low-level memory read contract.  Implementations
        // must return an error unless every requested byte was read.
        virtual ReadStatus readBytes(
            std::uint64_t address,
            void* buffer,
            std::size_t size,
            ReadPolicy policy = {}) = 0;

        virtual std::unique_ptr<IScatterBatch> createScatterBatch(
            ReadPolicy policy = {}) = 0;

        // Module lookup is backend-specific metadata.  It remains on the
        // reader interface so parsers do not call VMMDLL directly; snapshot
        // and mock readers return Unsupported unless metadata is provided.
        virtual ReadResult<std::uint64_t> moduleBase(std::string_view moduleName) = 0;

        [[nodiscard]] virtual MemoryCapabilities capabilities() const noexcept = 0;

        // Not every memory backend exposes OS keyboard state.  A backend that
        // does not support it returns an explicit Unsupported result rather
        // than making callers depend on a concrete backend type.
        [[nodiscard]] virtual ReadResult<KeyboardState> readKeyboardState()
        {
            ReadResult<KeyboardState> result;
            result.error = ReadError::Unsupported;
            result.detail = "keyboard state is not supported by this memory backend";
            return result;
        }

        [[nodiscard]] virtual bool isInitialized() const noexcept = 0;
        [[nodiscard]] virtual MemoryReaderStatus status() const = 0;
        [[nodiscard]] virtual ReadMetrics metrics() const noexcept = 0;

        template <typename T>
        ReadResult<T> read(std::uint64_t address, ReadPolicy policy = {})
        {
            static_assert(std::is_trivially_copyable_v<T>,
                "memory values must be trivially copyable");

            ReadResult<T> result;
            T value{};
            const ReadStatus status = readBytes(address, &value, sizeof(T), policy);
            result.bytesRead = status.bytesRead;
            result.detail = status.detail;
            if (!status.ok())
            {
                result.error = status.error;
                return result;
            }
            if (status.bytesRead != sizeof(T))
            {
                result.error = status.bytesRead == 0
                    ? ReadError::ZeroByteRead
                    : ReadError::PartialRead;
                result.detail = "reader reported success without a complete value";
                return result;
            }
            result.value = value;
            return result;
        }

        template <typename T>
        ReadResult<std::vector<T>> readArray(
            std::uint64_t address,
            std::size_t count,
            ReadPolicy policy = {})
        {
            static_assert(std::is_trivially_copyable_v<T>,
                "memory array values must be trivially copyable");

            ReadResult<std::vector<T>> result;
            if (count == 0)
            {
                result.error = ReadError::InvalidSize;
                result.detail = "array count must be greater than zero";
                return result;
            }
            if (count > (std::numeric_limits<std::size_t>::max)() / sizeof(T))
            {
                result.error = ReadError::Overflow;
                result.detail = "array byte count overflow";
                return result;
            }

            const std::size_t byteCount = count * sizeof(T);
            if (byteCount > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()))
            {
                result.error = ReadError::Overflow;
                result.detail = "array byte count exceeds the VMMDLL DWORD limit";
                return result;
            }
            try
            {
                result.value.resize(count);
            }
            catch (const std::exception& exception)
            {
                result.error = ReadError::AllocationFailure;
                result.detail = exception.what();
                return result;
            }

            const ReadStatus status = readBytes(
                address, result.value.data(), byteCount, policy);
            result.bytesRead = status.bytesRead;
            result.detail = status.detail;
            if (!status.ok())
            {
                result.error = status.error;
                result.value.clear();
                return result;
            }
            if (status.bytesRead != byteCount)
            {
                result.error = status.bytesRead == 0
                    ? ReadError::ZeroByteRead
                    : ReadError::PartialRead;
                result.detail = "reader reported success without a complete array";
                result.value.clear();
                return result;
            }
            return result;
        }

        template <typename T>
        ReadStatus readValue(
            std::uint64_t address,
            T& value,
            ReadPolicy policy = {})
        {
            const ReadResult<T> result = read<T>(address, policy);
            value = result.ok() ? result.value : T{};
            return {
                result.error,
                result.bytesRead,
                result.detail,
            };
        }
    };
}
