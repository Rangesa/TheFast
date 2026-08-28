#pragma once

namespace input {

// In-process deterministic tests.  They use MockTransport/MockInputBackend
// only and never initialize DMA or open a physical serial device.
int runInputUnitTests();

} // namespace input
