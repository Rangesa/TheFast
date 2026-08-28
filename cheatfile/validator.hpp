#pragma once

#include <cmath>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>

#include "mem.hpp"
#include "offset.hpp"
#include "struct.hpp"

namespace sdk_validation
{
    enum class Status
    {
        Pass,
        Fail,
        Unresolved
    };

    inline const char* statusText(Status status) noexcept
    {
        switch (status)
        {
        case Status::Pass: return "PASS";
        case Status::Fail: return "FAIL";
        case Status::Unresolved: return "UNRESOLVED";
        }
        return "UNRESOLVED";
    }

    inline bool isPlausiblePointer(std::uint64_t value) noexcept
    {
        // Sanity only; a canonical value is not proof of a mapped object.
        return memory::isReadableCandidateAddress(value);
    }

    inline bool isFinite(const FVector& value) noexcept
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    class RuntimeValidator
    {
    public:
        explicit RuntimeValidator(memory::IMemoryReader& reader) : reader_(reader) {}

        void report(Status status, const std::string& label, const std::string& detail) const
        {
            const std::string message = std::string("[") + statusText(status) + "] " + label + ": " + detail;
            std::lock_guard<std::mutex> lock(mutex_);
            const auto it = lastMessages_.find(label);
            if (it != lastMessages_.end() && it->second == message)
                return;
            lastMessages_[label] = message;
            std::cout << message << std::endl;
        }

        template <typename T>
        bool read(std::uint64_t address, T& value, const std::string& label) const
        {
            const memory::ReadResult<T> result = reader_.read<T>(address);
            if (!result.ok())
            {
                value = T{};
                std::ostringstream detail;
                detail << "read failed at 0x" << hex(address)
                    << " error=" << memory::toString(result.error)
                    << " bytes=" << result.bytesRead;
                if (!result.detail.empty())
                    detail << " (" << result.detail << ")";
                report(Status::Fail, label, detail.str());
                return false;
            }
            value = result.value;
            return true;
        }

        bool pointer(std::uint64_t value, const std::string& label) const
        {
            if (!isPlausiblePointer(value))
            {
                report(Status::Fail, label, "invalid pointer 0x" + hex(value));
                return false;
            }
            report(Status::Pass, label, "0x" + hex(value));
            return true;
        }

        bool arrayHeader(std::uint64_t address, const std::string& label,
            TArrayHeader& header, std::int32_t maxAllowed = 100000) const
        {
            if (!read(address, header, label + ".header"))
                return false;
            if (!header.IsSane(maxAllowed))
            {
                std::ostringstream detail;
                detail << "invalid Data=0x" << hex(header.Data)
                    << " Num=" << header.Num << " Max=" << header.Max;
                report(Status::Fail, label, detail.str());
                return false;
            }
            std::ostringstream detail;
            detail << "Data=0x" << hex(header.Data) << " Num=" << header.Num
                << " Max=" << header.Max;
            report(Status::Pass, label, detail.str());
            return true;
        }

        bool fstringHeader(std::uint64_t address, const std::string& label,
            FString& value, std::int32_t maxAllowed = 1024) const
        {
            if (!read(address, value, label + ".header"))
                return false;
            if (!value.IsSane(maxAllowed))
            {
                std::ostringstream detail;
                detail << "invalid Data=0x" << hex(value.Data)
                    << " Num=" << value.Num << " Max=" << value.Max;
                report(Status::Fail, label, detail.str());
                return false;
            }
            std::ostringstream detail;
            detail << "Data=0x" << hex(value.Data) << " Num=" << value.Num
                << " Max=" << value.Max;
            report(Status::Pass, label, detail.str());
            return true;
        }

        static void printStaticLayoutValidation()
        {
            printLayout("FVector", sizeof(FVector), 0x18);
            printLayout("FVector2D", sizeof(FVector2D), 0x10);
            printLayout("FName", sizeof(FName), 0x08);
            printLayout("FTransform", sizeof(FTransform), 0x60);
            printLayout("TArray/FString header", sizeof(TArrayHeader), 0x10);
            printLayout("FAngelscriptGameplayAttributeData", sizeof(FAngelscriptGameplayAttributeData), 0x18);
            printLayout("FMinimalViewInfo", sizeof(FMinimalViewInfo), 0x930);
            printLayout("FTViewTarget", sizeof(FTViewTarget), 0x950);
            printLayout("FCameraCacheEntry", sizeof(FCameraCacheEntry), 0x940);
        }

    private:
        static std::string hex(std::uint64_t value)
        {
            std::ostringstream stream;
            stream << std::hex << value;
            return stream.str();
        }

        static void printLayout(const char* label, std::size_t actual, std::size_t expected)
        {
            std::cout << ((actual == expected) ? "[PASS] " : "[FAIL] ")
                << "layout " << label << ": sizeof=0x" << std::hex << actual
                << " expected=0x" << expected << std::dec << std::endl;
        }

        memory::IMemoryReader& reader_;
        mutable std::mutex mutex_;
        mutable std::unordered_map<std::string, std::string> lastMessages_;
    };
}
