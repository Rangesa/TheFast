#pragma once

#include <cstdint>
#include <string>

namespace input::kmbox_protocol {

// Preserves the command framing used by the pre-refactor kmbox call site.
[[nodiscard]] std::string moveRelative(std::int32_t dx, std::int32_t dy);

} // namespace input::kmbox_protocol
