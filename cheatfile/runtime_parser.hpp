#pragma once

#include "runtime_context.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace runtime_parser
{
    enum class ParseState
    {
        Resolved,
        Unresolved,
        Failed,
    };

    struct ParseResult
    {
        ParseState state{ParseState::Unresolved};
        std::uint64_t world{};
        memory::ReadError error{memory::ReadError::None};
        std::string detail;

        [[nodiscard]] bool ok() const noexcept
        {
            return state == ParseState::Resolved;
        }
    };

    class ProductionParser
    {
    public:
        explicit ProductionParser(RuntimeContext& context) : context_(context) {}

        [[nodiscard]] ParseResult resolveWorld();

        // Diagnostic-only raw probe used by replay integration tests.  It is
        // not a game-layout field and does not introduce a new offset.
        [[nodiscard]] memory::ReadStatus probeRead(
            std::uint64_t address,
            std::size_t size);

    private:
        RuntimeContext& context_;
    };
}
