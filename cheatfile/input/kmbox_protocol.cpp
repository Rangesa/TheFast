#include "kmbox_protocol.hpp"

#include <array>
#include <cstdio>

namespace input::kmbox_protocol {

std::string moveRelative(std::int32_t dx, std::int32_t dy)
{
    std::array<char, 64> buffer{};
    const int length = std::snprintf(buffer.data(), buffer.size(), "km.move(%d,%d)\r\n", dx, dy);
    if (length <= 0 || static_cast<std::size_t>(length) >= buffer.size())
        return {};
    return {buffer.data(), static_cast<std::size_t>(length)};
}

} // namespace input::kmbox_protocol
