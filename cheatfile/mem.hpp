#pragma once

// Compatibility include for the existing game-facing headers.  The former
// DMA implementation and its unchecked wrappers were intentionally removed;
// callers must use an explicitly injected memory::IMemoryReader.
#include "memory/memory_reader.hpp"
