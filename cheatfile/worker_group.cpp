#include "worker_group.hpp"

#include <utility>

void WorkerControl::reset() noexcept
{
    stopRequested_.store(false, std::memory_order_release);
}

void WorkerControl::requestStop() noexcept
{
    stopRequested_.store(true, std::memory_order_release);
    condition_.notify_all();
}

bool WorkerControl::waitFor(std::chrono::milliseconds duration)
{
    std::unique_lock<std::mutex> lock(mutex_);
    return condition_.wait_for(lock, duration, [this] {
        return stopRequested_.load(std::memory_order_acquire);
    });
}

WorkerGroup::~WorkerGroup()
{
    shutdown();
}

bool WorkerGroup::start(std::vector<Task> tasks)
{
    if (tasks.empty())
        return false;

    {
        std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex_);
        if (started_.load(std::memory_order_acquire) || !workers_.empty())
            return false;

        control_.reset();
        taskExceptions_.store(0, std::memory_order_release);
        try
        {
            for (Task& task : tasks)
            {
                workers_.emplace_back([this, task = std::move(task)]() mutable {
                    try
                    {
                        task(control_);
                    }
                    catch (...)
                    {
                        taskExceptions_.fetch_add(1, std::memory_order_acq_rel);
                        control_.requestStop();
                    }
                });
            }
            started_.store(true, std::memory_order_release);
            return true;
        }
        catch (...)
        {
            // The lifecycle lock is released before join() so the failure
            // path cannot deadlock while waiting for already-created tasks.
        }
    }

    requestStop();
    join();
    return false;
}

void WorkerGroup::requestStop() noexcept
{
    control_.requestStop();
}

void WorkerGroup::join() noexcept
{
    std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex_);
    for (std::thread& worker : workers_)
    {
        if (worker.joinable())
            worker.join();
    }
    workers_.clear();
    started_.store(false, std::memory_order_release);
}

void WorkerGroup::shutdown() noexcept
{
    requestStop();
    join();
}

WorkerGroupStatus WorkerGroup::status() const noexcept
{
    std::lock_guard<std::mutex> lifecycleLock(lifecycleMutex_);
    return {
        workers_.size(),
        started_.load(std::memory_order_acquire),
        control_.stopRequested(),
        taskExceptions_.load(std::memory_order_acquire),
    };
}
