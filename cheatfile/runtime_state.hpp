#pragma once

#include "struct.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace runtime_state
{
    inline constexpr std::size_t kMaxTrackedPlayers = 1024;

    struct PlayerSnapshot
    {
        std::uint64_t playerState{};
        std::uint64_t pawn{};
        std::uint64_t rootComponent{};
        std::uint64_t squadComponent{};
        std::int32_t squadIndex{};
        std::uint64_t healthComponent{};
        std::uint64_t standardMesh{};
        std::uint64_t embarkMesh{};
        std::uint64_t firstPersonMesh{};
        double distance{};
        bool positionValid{};
        bool squadValid{};
        bool meshCandidateValid{};
        bool healthValid{};
        FVector relativeLocation{};
        std::string playerName;
    };

    struct GameSnapshot
    {
        std::uint64_t world{};
        std::uint64_t world2{};
        std::uint64_t world3{};
        std::uint64_t level{};
        std::uint64_t worldActor{};
        std::int32_t worldCount{};
        std::int32_t playerCount{};
        std::uint64_t gameState{};
        std::uint64_t gameState2{};
        std::uint64_t playerArray{};
        std::uint64_t playerArray2{};
        std::uint64_t owningGameInstance{};
        std::uint64_t localPlayers{};
        std::uint64_t localPlayer{};
        std::uint64_t localController{};
        std::uint64_t localPawn{};
        std::uint64_t localTeam{};
        std::int32_t localTeamIndex{-1};
        bool worldReady{};
        std::int32_t playerListCount{};
        std::array<std::int32_t, kMaxTrackedPlayers> playerIndices{};
        std::array<PlayerSnapshot, kMaxTrackedPlayers> players{};
    };

    struct CameraSnapshot
    {
        std::uint64_t cameraManager{};
        FMinimalViewInfo viewInfo{};
        D3DMATRIX matrix{};
        bool ready{};
    };

    struct RenderPlayerSnapshot
    {
        Vec3 head[2]{};
        Vec3 feet[2]{};
        bool drawn{};
        Vec3 minScreenPosition{};
        Vec3 maxScreenPosition{};
        Vec2 textPosition{};
        Vec2 paddedBoxPosition{};
        Vec2 paddedBoxSize{};
        Vec2 textSize{};
    };

    struct RenderSnapshot
    {
        std::int32_t playerCount{};
        std::array<RenderPlayerSnapshot, kMaxTrackedPlayers> players{};
    };

    struct InputState
    {
        std::array<std::uint8_t, 256 * 2 / 8> keyStateBitmap{};
        std::array<std::uint8_t, 256 / 8> keyStateRecentBitmap{};
        std::int32_t leftKey{};
        std::int32_t rightKey{};
        std::int32_t sideKey1{};
        std::int32_t sideKey2{};
        float fovRadius{50.0f};
        float aimSensitive{1.0f};
        float speed{60.0f};
        bool checkAim{};
    };

    struct ScreenMetrics
    {
        double width{};
        double height{};
        int centerX{};
        int centerY{};
        bool valid{};
    };

    [[nodiscard]] ScreenMetrics queryScreenMetrics() noexcept;

    template <typename T>
    class SnapshotChannel
    {
    public:
        SnapshotChannel()
            : current_(std::make_shared<const T>())
        {
        }

        explicit SnapshotChannel(T initial)
            : current_(std::make_shared<const T>(std::move(initial)))
        {
        }

        SnapshotChannel(const SnapshotChannel&) = delete;
        SnapshotChannel& operator=(const SnapshotChannel&) = delete;

        [[nodiscard]] std::shared_ptr<const T> current() const
        {
            std::lock_guard<std::mutex> lock(publishMutex_);
            return current_;
        }

        void publish(T next)
        {
            std::lock_guard<std::mutex> writerLock(writerMutex_);
            publishLocked(std::move(next));
        }

        template <typename Function>
        void update(Function&& function)
        {
            std::lock_guard<std::mutex> writerLock(writerMutex_);
            std::shared_ptr<const T> base;
            {
                std::lock_guard<std::mutex> lock(publishMutex_);
                base = current_;
            }
            T next = base ? *base : T{};
            function(next);
            publishLocked(std::move(next));
        }

    private:
        void publishLocked(T next)
        {
            auto published = std::make_shared<const T>(std::move(next));
            std::lock_guard<std::mutex> lock(publishMutex_);
            current_ = std::move(published);
        }

        mutable std::mutex publishMutex_;
        std::mutex writerMutex_;
        std::shared_ptr<const T> current_;
    };

    class RuntimeState
    {
    public:
        RuntimeState();

        [[nodiscard]] std::shared_ptr<const GameSnapshot> gameSnapshot() const
        {
            return game_.current();
        }

        [[nodiscard]] std::shared_ptr<const CameraSnapshot> cameraSnapshot() const
        {
            return camera_.current();
        }

        [[nodiscard]] std::shared_ptr<const RenderSnapshot> renderSnapshot() const
        {
            return render_.current();
        }

        [[nodiscard]] std::shared_ptr<const InputState> inputState() const
        {
            return input_.current();
        }

        [[nodiscard]] std::shared_ptr<const ScreenMetrics> screenMetrics() const
        {
            return screen_.current();
        }

        void publishGame(GameSnapshot next) { game_.publish(std::move(next)); }
        void publishCamera(CameraSnapshot next) { camera_.publish(std::move(next)); }
        void publishRender(RenderSnapshot next) { render_.publish(std::move(next)); }
        void publishInput(InputState next) { input_.publish(std::move(next)); }
        void publishScreenMetrics(ScreenMetrics next) { screen_.publish(std::move(next)); }

        template <typename Function>
        void updateGame(Function&& function) { game_.update(std::forward<Function>(function)); }

        template <typename Function>
        void updateCamera(Function&& function) { camera_.update(std::forward<Function>(function)); }

        template <typename Function>
        void updateRender(Function&& function) { render_.update(std::forward<Function>(function)); }

        template <typename Function>
        void updateInput(Function&& function) { input_.update(std::forward<Function>(function)); }

        void refreshScreenMetrics()
        {
            publishScreenMetrics(queryScreenMetrics());
        }

    private:
        SnapshotChannel<GameSnapshot> game_;
        SnapshotChannel<CameraSnapshot> camera_;
        SnapshotChannel<RenderSnapshot> render_;
        SnapshotChannel<InputState> input_;
        SnapshotChannel<ScreenMetrics> screen_;
    };
}
