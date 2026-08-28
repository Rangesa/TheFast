#pragma once

#include "memory_reader.hpp"

#include <iosfwd>
#include <string_view>

namespace memory
{
    void printMemoryDiagnostics(
        IMemoryReader& reader,
        std::ostream& output,
        std::string_view moduleName = {},
        bool verbose = false);
}
