#include "runtime_parser.hpp"

#include "offset.hpp"

#include <exception>
#include <vector>

namespace runtime_parser
{
    namespace
    {
        ParseState stateFor(memory::ReadError error) noexcept
        {
            return error == memory::ReadError::Unsupported ||
                error == memory::ReadError::Unavailable
                ? ParseState::Unresolved
                : ParseState::Failed;
        }
    }

    ParseResult ProductionParser::resolveWorld()
    {
        ParseResult result;
        if (!offsets::runtime::ValidatedGWorldSlotRva.has_value())
        {
            result.state = ParseState::Unresolved;
            result.detail = "no separately validated GWorld/global resolver was supplied";
            context_.validator.report(sdk_validation::Status::Unresolved,
                "GWorld/global UWorld resolver", result.detail);
            return result;
        }

        const memory::ReadResult<std::uint64_t> module =
            context_.memory.moduleBase(context_.moduleName);
        if (!module.ok())
        {
            result.state = stateFor(module.error);
            result.error = module.error;
            result.detail = module.detail;
            context_.validator.report(
                result.state == ParseState::Unresolved
                    ? sdk_validation::Status::Unresolved
                    : sdk_validation::Status::Fail,
                context_.moduleName + " module base", module.detail);
            return result;
        }

        std::uint64_t slot{};
        if (!memory::tryAddAddress(module.value,
            *offsets::runtime::ValidatedGWorldSlotRva, slot))
        {
            result.state = ParseState::Failed;
            result.error = memory::ReadError::InvalidAddress;
            result.detail = "validated GWorld slot address failed sanity check";
            context_.validator.report(sdk_validation::Status::Fail,
                "GWorld slot", result.detail);
            return result;
        }

        if (!context_.validator.read(slot, result.world, "GWorld slot") ||
            !context_.validator.pointer(result.world, "UWorld pointer"))
        {
            result.state = ParseState::Failed;
            result.error = memory::ReadError::ApiFailure;
            result.detail = "validated GWorld slot or UWorld pointer failed validation";
            result.world = 0;
            return result;
        }

        result.state = ParseState::Resolved;
        return result;
    }

    memory::ReadStatus ProductionParser::probeRead(
        std::uint64_t address,
        std::size_t size)
    {
        if (size == 0)
        {
            return memory::ReadStatus::failure(memory::ReadError::InvalidSize, 0,
                "parser probe size must be greater than zero");
        }
        try
        {
            std::vector<std::uint8_t> buffer(size);
            return context_.memory.readBytes(address, buffer.data(), buffer.size());
        }
        catch (const std::exception& exception)
        {
            return memory::ReadStatus::failure(memory::ReadError::AllocationFailure, 0,
                exception.what());
        }
    }
}
