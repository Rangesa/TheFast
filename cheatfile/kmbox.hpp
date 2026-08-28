#pragma once

// Compatibility include retained for the project layout.  Serial ownership,
// protocol framing, reconnect policy, and movement now live in the input
// subsystem; application code must use input::globalInput().
#include "input/backends.hpp"
#include "input/input_manager.hpp"
