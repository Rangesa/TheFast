#pragma once

#include "memory_cli.hpp"

namespace memory
{
    [[nodiscard]] int runReplayDiagnostic(const MemoryCliOptions& options);
    [[nodiscard]] int runProductionReplayIntegrationTests();
}
