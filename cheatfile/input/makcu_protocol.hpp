#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace input::makcu_protocol {

// These are the only MAKCU commands used by this project.  The syntax is
// grounded in the repository's existing MAKCU adapter and diagnostic notes;
// no additional firmware commands are inferred here.
[[nodiscard]] std::string versionQuery();
[[nodiscard]] std::string moveRelative(std::int32_t dx, std::int32_t dy);
[[nodiscard]] std::string setEcho(bool enabled);
[[nodiscard]] bool parseVersionResponse(std::string_view response, std::string& identity);

} // namespace input::makcu_protocol
