#pragma once

namespace memory
{
    // Deterministic tests for the backend-independent read contract.  These
    // tests never initialize VMM or access a target process.
    int runMemoryUnitTests();
}
