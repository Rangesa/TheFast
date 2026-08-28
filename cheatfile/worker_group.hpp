#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class WorkerControl
{
public:
    void reset() noexcept;
    void requestStop() noexcept;

    [[nodiscard]] bool stopRequested() const noexcept
    {
        return stopRequested_.load(std::memory_order_acquire);
    }

    [[nodiscard]] bool waitFor(std::chrono::milliseconds duration);

private:
    std::atomic_bool stopRequested_{true};
    mutable std::mutex mutex_;
    std::condition_variable condition_;
};

struct WorkerGroupStatus
{
    std::size_t workerCount{};
    bool started{};
    bool stopRequested{};
    std::uint32_t taskExceptions{};
};

class WorkerGroup
{
public:
    using Task = std::function<void(WorkerControl&)>;

    WorkerGroup() = default;
    ~WorkerGroup();

    WorkerGroup(const WorkerGroup&) = delete;
    WorkerGroup& operator=(const WorkerGroup&) = delete;

    [[nodiscard]] bool start(std::vector<Task> tasks);
    void requestStop() noexcept;
    void join() noexcept;
    void shutdown() noexcept;

    [[nodiscard]] bool started() const noexcept { return started_.load(std::memory_order_acquire); }
    [[nodiscard]] WorkerGroupStatus status() const noexcept;

private:
    WorkerControl control_;
    mutable std::mutex lifecycleMutex_;
    std::vector<std::thread> workers_;
    std::atomic_bool started_{};
    std::atomic_uint32_t taskExceptions_{};
};
