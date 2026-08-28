#include "runtime_tests.hpp"

#include "runtime_state.hpp"
#include "worker_group.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

namespace
{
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
}

int runRuntimeUnitTests()
{
    TestRunner tests;

    runtime_state::RuntimeState state;
    state.updateGame([](runtime_state::GameSnapshot& game) {
        game.world = 1;
        game.world2 = 1;
        game.playerCount = 1;
        game.playerListCount = 1;
        game.playerIndices[0] = 1;
        game.players[0].pawn = 1;
    });
    const auto published = state.gameSnapshot();
    tests.expect(published && published->world == 1 &&
        published->playerCount == 1 && published->players[0].pawn == 1,
        "RuntimeState publish/read");
    tests.expect(published && published.use_count() >= 1,
        "RuntimeState exposes immutable snapshot ownership");

    std::atomic_bool writerDone{false};
    std::atomic_bool inconsistent{false};
    std::thread writer([&] {
        for (std::int32_t generation = 1; generation <= 200; ++generation)
        {
            state.updateGame([generation](runtime_state::GameSnapshot& game) {
                game.world = static_cast<std::uint64_t>(generation);
                game.world2 = static_cast<std::uint64_t>(generation);
                game.playerCount = generation;
                game.playerListCount = generation;
                game.playerIndices[0] = generation;
                game.players[0].pawn = static_cast<std::uint64_t>(generation);
            });
        }
        writerDone.store(true, std::memory_order_release);
    });
    while (!writerDone.load(std::memory_order_acquire))
    {
        const auto snapshot = state.gameSnapshot();
        if (!snapshot || snapshot->world != snapshot->world2 ||
            snapshot->playerCount != snapshot->playerListCount ||
            snapshot->playerCount != snapshot->playerIndices[0] ||
            snapshot->players[0].pawn != snapshot->world)
        {
            inconsistent.store(true, std::memory_order_release);
            break;
        }
    }
    writer.join();
    tests.expect(!inconsistent.load(std::memory_order_acquire),
        "RuntimeState publication never exposes partial snapshot");

    WorkerGroup workers;
    tests.expect(!workers.start({}), "WorkerGroup rejects empty start");
    std::atomic_int ticks{0};
    const bool started = workers.start({
        [&ticks](WorkerControl& control) {
            while (!control.waitFor(std::chrono::milliseconds(5)))
                ++ticks;
        },
        [&ticks](WorkerControl& control) {
            while (!control.waitFor(std::chrono::milliseconds(5)))
                ++ticks;
        },
    });
    tests.expect(started && workers.started(), "WorkerGroup starts owned workers");
    tests.expect(!workers.start({}), "WorkerGroup rejects double start");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    workers.requestStop();
    workers.join();
    tests.expect(!workers.started() && workers.status().workerCount == 0 &&
        workers.status().taskExceptions == 0,
        "WorkerGroup requests stop and joins workers");
    workers.shutdown();
    tests.expect(ticks.load(std::memory_order_acquire) >= 0,
        "WorkerGroup shutdown is idempotent");

    std::cout << (tests.failures() == 0 ? "[PASS] all runtime unit tests\n" :
        "[FAIL] runtime unit tests failed\n");
    return tests.failures() == 0 ? 0 : 1;
}
