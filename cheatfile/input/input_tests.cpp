#include "input_tests.hpp"

#include "backends.hpp"
#include "input_cli.hpp"
#include "input_manager.hpp"
#include "kmbox_protocol.hpp"
#include "makcu_protocol.hpp"

#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>

namespace input {

namespace {

class TestRunner
{
public:
    void expect(bool condition, const char* name)
    {
        if (condition)
        {
            std::cout << "[PASS] " << name << '\n';
            return;
        }
        ++failures_;
        std::cout << "[FAIL] " << name << '\n';
    }

    [[nodiscard]] int failures() const noexcept { return failures_; }

private:
    int failures_{};
};

[[nodiscard]] bool containsWrite(const std::vector<std::string>& writes,
    const std::string& expected)
{
    for (const auto& write : writes)
    {
        if (write == expected)
            return true;
    }
    return false;
}

} // namespace

int runInputUnitTests()
{
    TestRunner tests;

    char program[] = "tmz.exe";
    char command[] = "input-test";
    char backendOption[] = "--input-backend";
    char makcuValue[] = "makcu";
    char portOption[] = "--serial-port";
    char portValue[] = "COM9";
    char baudOption[] = "--serial-baud";
    char baudValue[] = "9600";
    char* cliArguments[] = {program, command, backendOption, makcuValue, portOption,
        portValue, baudOption, baudValue};
    const InputCliOptions parsed = parseInputCommandLine(
        static_cast<int>(sizeof(cliArguments) / sizeof(cliArguments[0])), cliArguments);
    tests.expect(parsed.mode == InputRunMode::Diagnostic &&
            parsed.config.backend == InputBackendKind::Makcu &&
            parsed.config.serial.port == "COM9" && parsed.config.serial.baudRate == 9600,
        "runtime backend and serial CLI selection");

    tests.expect(makcu_protocol::versionQuery() == "km.version()\r\n",
        "MAKCU version command framing");
    tests.expect(makcu_protocol::moveRelative(12, -3) == "km.move(12,-3)\r",
        "MAKCU movement command framing");
    tests.expect(kmbox_protocol::moveRelative(12, -3) == "km.move(12,-3)\r\n",
        "KMBox movement command framing");

    std::string identity;
    tests.expect(makcu_protocol::parseVersionResponse("km.MAKCU\r\n>>> ", identity) &&
            identity == "km.MAKCU",
        "MAKCU identity response parser");
    tests.expect(!makcu_protocol::parseVersionResponse("unknown\r\n", identity),
        "MAKCU rejects unknown identity");

    MockTransport transport;
    SerialConfig mockConfig{};
    mockConfig.port = "MOCK";
    tests.expect(transport.open(mockConfig), "MockTransport open");
    const char payload[] = "abc";
    const TransportResult writeResult = transport.write(payload, 3, std::chrono::milliseconds(10));
    tests.expect(writeResult.succeeded(), "MockTransport complete write");
    transport.setPartialWrite(1);
    const TransportResult partialResult = transport.write("abcd", 4, std::chrono::milliseconds(10));
    tests.expect(partialResult.status == TransportIOStatus::Partial,
        "MockTransport rejects partial write as success");
    tests.expect(transport.flush(std::chrono::milliseconds(10)).succeeded(),
        "MockTransport flush");
    transport.setFlushFailure(true);
    tests.expect(transport.flush(std::chrono::milliseconds(10)).status == TransportIOStatus::Error,
        "MockTransport flush error handling");
    transport.disconnect();
    char disconnectedBuffer[1]{};
    const TransportResult disconnectedRead = transport.read(disconnectedBuffer, sizeof(disconnectedBuffer),
        std::chrono::milliseconds(1));
    tests.expect(disconnectedRead.status == TransportIOStatus::Disconnected,
        "MockTransport disconnect state");

    RelativeMoveQuantizer quantizer;
    const RelativeMove firstQuantized = quantizer.quantize(0.4, -0.4);
    tests.expect(firstQuantized.dx == 0 && firstQuantized.dy == 0,
        "fractional movement quantization");
    const RelativeMove quantized = quantizer.quantize(0.6, -0.6);
    tests.expect(quantized.dx == 1 && quantized.dy == -1,
        "quantizer preserves fractional residual");

    InputCapabilities boundedCapabilities = MockInputBackend::defaultCapabilities();
    boundedCapabilities.minDx = -10;
    boundedCapabilities.maxDx = 10;
    boundedCapabilities.minDy = -20;
    boundedCapabilities.maxDy = 20;
    CoalescingMoveQueue queue;
    tests.expect(queue.push({8, 15}, boundedCapabilities) &&
            queue.push({8, 15}, boundedCapabilities),
        "coalescing queue accepts bounded commands");
    RelativeMove queuedMove{};
    tests.expect(queue.pop(queuedMove) && queuedMove.dx == 10 && queuedMove.dy == 20,
        "coalescing queue replaces stale backlog and clamps");
    tests.expect(!queue.hasPending(), "coalescing queue drains to empty");

    NullInputBackend nullBackend;
    tests.expect(nullBackend.initialize() && nullBackend.status().state == InputBackendState::Ready,
        "NullInputBackend startup");
    tests.expect(!nullBackend.capabilities().relativeMove && nullBackend.moveRelative(1, 1),
        "NullInputBackend never transmits");
    nullBackend.shutdown();
    tests.expect(nullBackend.status().state == InputBackendState::Disconnected,
        "NullInputBackend shutdown");

    MockInputBackend mockBackend(boundedCapabilities);
    tests.expect(mockBackend.initialize(), "MockInputBackend startup");
    tests.expect(mockBackend.moveRelative(100, -100), "MockInputBackend accepts movement");
    const auto mockMoves = mockBackend.moves();
    tests.expect(mockMoves.size() == 1 && mockMoves.front().dx == 10 &&
            mockMoves.front().dy == -20,
        "MockInputBackend clamps movement");
    mockBackend.setMoveFailure(true);
    tests.expect(!mockBackend.moveRelative(1, 1) &&
            mockBackend.status().state == InputBackendState::Error,
        "MockInputBackend error handling");

    InputBackendConfig makcuConfig{};
    makcuConfig.backend = InputBackendKind::Makcu;
    makcuConfig.serial.port = "MOCK";
    makcuConfig.autoReconnect = true;
    makcuConfig.reconnectInterval = std::chrono::milliseconds(0);
    makcuConfig.suppressEcho = false;
    auto makcuTransport = std::make_unique<MockTransport>();
    auto* makcuTransportView = makcuTransport.get();
    makcuTransportView->enqueueResponse("km.MAKCU\r\n>>> ");
    MakcuBackend makcu(std::move(makcuConfig), std::move(makcuTransport));
    tests.expect(makcu.initialize(), "MakcuBackend mock startup and identity query");
    tests.expect(makcu.identity() == "km.MAKCU", "MakcuBackend identity capture");
    tests.expect(makcu.moveRelative(4, -5), "MakcuBackend movement through transport");
    tests.expect(containsWrite(makcuTransportView->writes(), "km.move(4,-5)\r"),
        "MakcuBackend uses independent protocol serializer");
    makcuTransportView->enqueueResponse("km.MAKCU\r\n>>> ");
    makcuTransportView->disconnect();
    tests.expect(makcu.moveRelative(1, 1),
        "MakcuBackend reconnects before the next movement");
    tests.expect(makcu.isConnected(), "MakcuBackend ready after transport loss");
    makcu.shutdown();

    InputBackendConfig disconnectedMakcuConfig{};
    disconnectedMakcuConfig.backend = InputBackendKind::Makcu;
    disconnectedMakcuConfig.serial.port = "MOCK-DISCONNECTED";
    disconnectedMakcuConfig.autoReconnect = false;
    auto disconnectedMakcuTransport = std::make_unique<MockTransport>(false);
    MakcuBackend disconnectedMakcu(std::move(disconnectedMakcuConfig),
        std::move(disconnectedMakcuTransport));
    tests.expect(!disconnectedMakcu.initialize() &&
            disconnectedMakcu.status().state == InputBackendState::Error,
        "MakcuBackend disconnected startup fails closed");
    disconnectedMakcu.shutdown();

    InputBackendConfig kmboxConfig{};
    kmboxConfig.backend = InputBackendKind::Kmbox;
    kmboxConfig.serial.port = "MOCK";
    auto kmboxTransport = std::make_unique<MockTransport>();
    auto* kmboxTransportView = kmboxTransport.get();
    KmboxBackend kmbox(std::move(kmboxConfig), std::move(kmboxTransport));
    tests.expect(kmbox.initialize() && kmbox.moveRelative(2, 3),
        "KmboxBackend startup and movement");
    tests.expect(containsWrite(kmboxTransportView->writes(), "km.move(2,3)\r\n"),
        "KmboxBackend preserves legacy framing");
    kmbox.shutdown();

    auto managerBackend = std::make_unique<MockInputBackend>(boundedCapabilities);
    auto* managerBackendView = managerBackend.get();
    InputManager manager;
    tests.expect(manager.initialize(std::move(managerBackend)), "InputManager startup");
    tests.expect(manager.moveRelative(100, -100), "InputManager queues movement");
    tests.expect(manager.waitUntilIdle(std::chrono::milliseconds(500)),
        "InputManager single writer drains queue");
    const auto managerMoves = managerBackendView->moves();
    tests.expect(managerMoves.size() == 1 && managerMoves.front().dx == 10 &&
            managerMoves.front().dy == -20,
        "InputManager applies capabilities before transmission");
    manager.shutdown();
    tests.expect(manager.status().state == InputBackendState::Disconnected,
        "InputManager clean shutdown");

    std::cout << (tests.failures() == 0 ? "[PASS] all input unit tests\n" :
        "[FAIL] input unit tests failed\n");
    return tests.failures() == 0 ? 0 : 1;
}

} // namespace input
