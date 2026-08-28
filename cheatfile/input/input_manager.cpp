#include "input_manager.hpp"

#include <utility>

namespace input {

InputManager::~InputManager()
{
    shutdown();
}

bool InputManager::initialize(const InputBackendConfig& config)
{
    return initialize(makeInputBackend(config));
}

bool InputManager::initialize(std::unique_ptr<IInputBackend> backend)
{
    shutdown();
    if (!backend)
        return false;

    const bool initialized = backend->initialize();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        backend_ = std::move(backend);
        queue_.clear();
        stopRequested_ = false;
        inFlight_ = false;
    }
    writer_ = std::thread(&InputManager::writerLoop, this);
    workCondition_.notify_one();
    return initialized;
}

void InputManager::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopRequested_ = true;
        queue_.clear();
    }
    workCondition_.notify_all();
    if (writer_.joinable())
        writer_.join();

    std::unique_ptr<IInputBackend> backend;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        backend = std::move(backend_);
        inFlight_ = false;
        idleCondition_.notify_all();
    }
    if (backend)
        backend->shutdown();
}

bool InputManager::moveRelative(std::int32_t dx, std::int32_t dy)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!backend_)
        return false;
    const InputCapabilities deviceCapabilities = backend_->capabilities();
    if (!deviceCapabilities.relativeMove)
        return false;
    const bool accepted = queue_.push({dx, dy}, deviceCapabilities);
    if (accepted)
        workCondition_.notify_one();
    return accepted;
}

bool InputManager::isConnected() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return backend_ && backend_->isConnected();
}

InputCapabilities InputManager::capabilities() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return backend_ ? backend_->capabilities() : InputCapabilities{};
}

InputBackendStatus InputManager::status() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return backend_ ? backend_->status() : InputBackendStatus{};
}

bool InputManager::waitUntilIdle(std::chrono::milliseconds timeout) const
{
    std::unique_lock<std::mutex> lock(mutex_);
    return idleCondition_.wait_for(lock, timeout, [this] {
        return !queue_.hasPending() && !inFlight_;
    });
}

void InputManager::writerLoop()
{
    for (;;)
    {
        RelativeMove move{};
        bool hasMove = false;
        IInputBackend* backend = nullptr;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            workCondition_.wait_for(lock, std::chrono::milliseconds(25), [this] {
                return stopRequested_ || queue_.hasPending();
            });
            if (stopRequested_)
                break;

            backend = backend_.get();
            hasMove = queue_.pop(move);
            inFlight_ = hasMove;
        }

        if (backend)
        {
            backend->service();
            if (hasMove)
            {
                (void)backend->moveRelative(move.dx, move.dy);
            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            inFlight_ = false;
            idleCondition_.notify_all();
        }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    inFlight_ = false;
    idleCondition_.notify_all();
}

InputManager& globalInput()
{
    static InputManager manager;
    return manager;
}

bool initializeGlobalInput(const InputBackendConfig& config)
{
    return globalInput().initialize(config);
}

void shutdownGlobalInput()
{
    globalInput().shutdown();
}

} // namespace input
