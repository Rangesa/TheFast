#include "makcu_protocol.hpp"

#include <array>
#include <cstdio>

namespace input::makcu_protocol {

namespace {

[[nodiscard]] std::string formatCommand(const char* format, std::int32_t first,
    std::int32_t second, char terminator)
{
    std::array<char, 64> buffer{};
    const int length = std::snprintf(buffer.data(), buffer.size(), format, first, second);
    if (length <= 0 || static_cast<std::size_t>(length) >= buffer.size())
        return {};
    std::string result(buffer.data(), static_cast<std::size_t>(length));
    result.push_back(terminator);
    return result;
}

} // namespace

std::string versionQuery()
{
    // Verified local syntax: km.version() followed by CR/LF.
    return "km.version()\r\n";
}

std::string moveRelative(std::int32_t dx, std::int32_t dy)
{
    // Verified local syntax: km.move(dx,dy) followed by CR.
    return formatCommand("km.move(%d,%d)", dx, dy, '\r');
}

std::string setEcho(bool enabled)
{
    return std::string("km.echo(") + (enabled ? "1" : "0") + ")\r";
}

bool parseVersionResponse(std::string_view response, std::string& identity)
{
    constexpr std::string_view marker = "km.MAKCU";
    const std::size_t markerPosition = response.find(marker);
    if (markerPosition == std::string_view::npos)
        return false;

    const std::size_t lineEnd = response.find_first_of("\r\n", markerPosition);
    const std::size_t length = lineEnd == std::string_view::npos
        ? response.size() - markerPosition
        : lineEnd - markerPosition;
    identity.assign(response.substr(markerPosition, length));
    return !identity.empty();
}

} // namespace input::makcu_protocol
