#pragma once

#include "render.hpp"
#include "mem.hpp"
#include "struct.hpp"
#include "offset.hpp"
#include "validator.hpp"
#include "runtime_context.hpp"
#include "runtime_parser.hpp"
#include "runtime_state.hpp"
#include "worker_group.hpp"
#include "aimbot.hpp"

#include "../ESP.hpp"
#include "../Module.hpp"
#include "../menu/Menu.hpp"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <utility>

namespace sdk_runtime
{
    inline bool addOffset(std::uint64_t base, std::uintptr_t offset, std::uint64_t& address)
    {
        if (!sdk_validation::isPlausiblePointer(base))
            return false;
        return memory::tryAddAddress(base, static_cast<std::uint64_t>(offset), address);
    }

    template <typename T>
    bool readField(RuntimeContext& context, std::uint64_t base,
        std::uintptr_t offset, T& value, const std::string& label)
    {
        std::uint64_t address{};
        if (!addOffset(base, offset, address))
        {
            context.validator.report(sdk_validation::Status::Fail, label, "invalid base/offset");
            value = T{};
            return false;
        }
        return context.validator.read(address, value, label);
    }

    inline bool readRequiredPointer(RuntimeContext& context, std::uint64_t base,
        std::uintptr_t offset, std::uint64_t& value, const std::string& label)
    {
        if (!readField(context, base, offset, value, label))
            return false;
        return context.validator.pointer(value, label);
    }

    inline bool readOptionalPointer(RuntimeContext& context, std::uint64_t base,
        std::uintptr_t offset, std::uint64_t& value, const std::string& label)
    {
        if (!readField(context, base, offset, value, label))
            return false;
        if (value == 0)
        {
            context.validator.report(sdk_validation::Status::Unresolved, label,
                "null optional candidate");
            return false;
        }
        return context.validator.pointer(value, label);
    }

    inline bool readArrayElementPointer(RuntimeContext& context, std::uint64_t data,
        int index, std::uint64_t& value, const std::string& label)
    {
        if (index < 0 ||
            static_cast<std::uint64_t>(index) >
                (std::numeric_limits<std::uint64_t>::max)() / sizeof(std::uint64_t))
        {
            context.validator.report(sdk_validation::Status::Fail, label,
                "invalid array element address");
            value = 0;
            return false;
        }

        std::uint64_t elementAddress{};
        if (!memory::tryAddAddress(data,
            static_cast<std::uint64_t>(index) * sizeof(std::uint64_t),
            elementAddress, sizeof(std::uint64_t)))
        {
            context.validator.report(sdk_validation::Status::Fail, label,
                "invalid array element address");
            value = 0;
            return false;
        }

        return context.validator.read(elementAddress, value, label);
    }

    inline bool isValidScreenValue(const FVector& value) noexcept
    {
        return sdk_validation::isFinite(value) &&
            std::isfinite(value.x) && std::isfinite(value.y) &&
            std::isfinite(value.z);
    }

    inline void clearEntitySnapshot(runtime_state::GameSnapshot& snapshot)
    {
        snapshot = runtime_state::GameSnapshot{};
    }

    inline void reportUnresolvedNativeLayouts(RuntimeContext& context)
    {
        context.validator.report(sdk_validation::Status::Unresolved,
            "ADiscoveryCharacter runtime class",
            "class identity was not validated; DiscoveryCharacter offsets are runtime candidates");
        context.validator.report(sdk_validation::Status::Unresolved,
            "CurrentHealth/MaxHealth",
            "UDiscoveryDamageModelAttributeSet chain requires AbilitySystem AttributeSet lookup; no SDK offset confirms it");
        context.validator.report(sdk_validation::Status::Unresolved,
            "Skeletal mesh native layout",
            "BoneArray/CachedBoneArray and ComponentToWorld are not reflection-visible");
        context.validator.report(sdk_validation::Status::Unresolved,
            "PlayerController->PlayerCameraManager chain",
            "controller camera-manager member is absent from the supplied reflection dump");
        context.validator.report(sdk_validation::Status::Unresolved,
            "TeamId route",
            "AEmbarkCharacterBase::TeamId and AEmbarkPawn::TeamId are both SDK candidates; no runtime object identity selects one");
    }

    inline void readCharacterCandidates(RuntimeContext& context,
        runtime_state::GameSnapshot& snapshot, int index,
        std::uint64_t character, const std::string& label)
    {
        if (index < 0 || index >= static_cast<int>(runtime_state::kMaxTrackedPlayers) ||
            !sdk_validation::isPlausiblePointer(character))
        {
            return;
        }

        runtime_state::PlayerSnapshot& player =
            snapshot.players[static_cast<std::size_t>(index)];

        std::uint64_t healthComponent{};
        if (readRequiredPointer(context, character,
            offsets::ADiscoveryCharacter::HealthComponent, healthComponent,
            label + ".HealthComponent"))
        {
            player.healthComponent = healthComponent;
        }

        std::uint64_t squadComponent{};
        if (readRequiredPointer(context, character,
            offsets::ADiscoveryCharacter::SquadComponent, squadComponent,
            label + ".SquadComponent"))
        {
            player.squadComponent = squadComponent;
            std::int32_t value{};
            if (readField(context, squadComponent, offsets::USquadComponent::SquadIndex,
                value, label + ".SquadComponent.SquadIndex"))
            {
                if (value >= 0 && value <= 64)
                {
                    player.squadIndex = value;
                    player.squadValid = true;
                    context.validator.report(sdk_validation::Status::Pass,
                        label + ".SquadIndex", std::to_string(value));
                }
                else
                {
                    context.validator.report(sdk_validation::Status::Fail,
                        label + ".SquadIndex", "out of sane range: " + std::to_string(value));
                }
            }
        }

        std::uint64_t standardMesh{};
        std::uint64_t embarkMesh{};
        std::uint64_t firstPersonMesh{};
        const bool haveStandard = readOptionalPointer(context, character,
            offsets::ACharacter::Mesh, standardMesh, label + ".ACharacter.Mesh");
        const bool haveEmbark = readOptionalPointer(context, character,
            offsets::AEmbarkCharacterBase::EmbarkMesh, embarkMesh,
            label + ".AEmbarkCharacterBase.EmbarkMesh");
        const bool haveFirstPerson = readOptionalPointer(context, character,
            offsets::ADiscoveryCharacter::FirstPersonMesh, firstPersonMesh,
            label + ".FirstPersonMesh");
        player.standardMesh = standardMesh;
        player.embarkMesh = embarkMesh;
        player.firstPersonMesh = firstPersonMesh;
        player.meshCandidateValid = haveStandard || haveEmbark || haveFirstPerson;

        context.validator.report(sdk_validation::Status::Unresolved,
            "Mesh selection for " + label,
            "standard 3P, Embark, and first-person candidates require runtime class/usage validation");
    }

    inline bool resolveValidatedWorld(RuntimeContext& context, std::uint64_t& world)
    {
        runtime_parser::ProductionParser parser(context);
        const runtime_parser::ParseResult result = parser.resolveWorld();
        world = result.world;
        return result.ok();
    }

    inline void refreshLocalChain(RuntimeContext& context,
        runtime_state::GameSnapshot& snapshot, std::uint64_t world)
    {
        if (!readRequiredPointer(context, world, offsets::UWorld::PersistentLevel,
            snapshot.level, "UWorld.PersistentLevel"))
        {
            return;
        }

        if (!readRequiredPointer(context, world, offsets::UWorld::OwningGameInstance,
            snapshot.owningGameInstance, "UWorld.OwningGameInstance"))
        {
            return;
        }

        TArrayHeader localPlayers{};
        std::uint64_t localPlayersAddress{};
        if (!addOffset(snapshot.owningGameInstance, offsets::UGameInstance::LocalPlayers,
            localPlayersAddress) ||
            !context.validator.arrayHeader(localPlayersAddress, "UGameInstance.LocalPlayers",
                localPlayers, 64))
        {
            return;
        }
        snapshot.localPlayers = localPlayers.Data;
        if (localPlayers.Num == 0)
        {
            context.validator.report(sdk_validation::Status::Fail,
                "UGameInstance.LocalPlayers[0]", "array is empty");
            return;
        }

        if (!readArrayElementPointer(context, localPlayers.Data, 0, snapshot.localPlayer,
            "UGameInstance.LocalPlayers[0]") ||
            !context.validator.pointer(snapshot.localPlayer, "ULocalPlayer pointer"))
        {
            return;
        }

        if (!readRequiredPointer(context, snapshot.localPlayer,
            offsets::UPlayer::PlayerController, snapshot.localController,
            "UPlayer.PlayerController"))
        {
            return;
        }
        runtime_state::PlayerSnapshot& local = snapshot.players[0];
        if (!readRequiredPointer(context, snapshot.localController,
            offsets::AController::PlayerState, local.playerState,
            "AController.PlayerState"))
        {
            return;
        }
        if (!readRequiredPointer(context, snapshot.localController,
            offsets::AController::Pawn, snapshot.localPawn, "AController.Pawn"))
        {
            return;
        }

        std::uint64_t controllerCharacter{};
        if (readRequiredPointer(context, snapshot.localController,
            offsets::AController::Character, controllerCharacter, "AController.Character"))
        {
            readCharacterCandidates(context, snapshot, 0, controllerCharacter,
                "LocalCharacter");
        }
        else
        {
            readCharacterCandidates(context, snapshot, 0, snapshot.localPawn,
                "LocalPawn candidate");
        }

        if (readRequiredPointer(context, snapshot.localPawn, offsets::AActor::RootComponent,
            local.rootComponent, "AActor.RootComponent(local)"))
        {
            if (readField(context, local.rootComponent,
                offsets::USceneComponent::RelativeLocation, local.relativeLocation,
                "USceneComponent.RelativeLocation(local)"))
            {
                local.positionValid = isValidScreenValue(local.relativeLocation);
                context.validator.report(local.positionValid
                    ? sdk_validation::Status::Pass : sdk_validation::Status::Fail,
                    "Local RelativeLocation finite",
                    local.positionValid ? "finite" : "non-finite");
            }
        }

        snapshot.localTeam = local.squadComponent;
        if (local.squadValid)
        {
            snapshot.localTeamIndex = local.squadIndex;
            context.validator.report(sdk_validation::Status::Pass,
                "Local SquadIndex", std::to_string(snapshot.localTeamIndex));
        }
    }

    inline void refreshPlayerArray(RuntimeContext& context,
        runtime_state::GameSnapshot& snapshot)
    {
        if (!offsets::runtime::ValidatedGameStatePointer.has_value())
        {
            context.validator.report(sdk_validation::Status::Unresolved,
                "UWorld->GameState",
                "no named GameState member is present in the supplied reflection SDK; no legacy field is used");
            return;
        }

        snapshot.gameState = *offsets::runtime::ValidatedGameStatePointer;
        if (!context.validator.pointer(snapshot.gameState, "Validated GameState pointer"))
            return;

        TArrayHeader players{};
        std::uint64_t playerArrayAddress{};
        if (!addOffset(snapshot.gameState, offsets::AGameStateBase::PlayerArray,
            playerArrayAddress) ||
            !context.validator.arrayHeader(playerArrayAddress, "AGameStateBase.PlayerArray",
                players, 100000))
        {
            return;
        }

        snapshot.playerArray = players.Data;
        snapshot.playerCount = (std::min)(players.Num,
            static_cast<std::int32_t>(runtime_state::kMaxTrackedPlayers));
        snapshot.playerListCount = snapshot.playerCount;
        for (int index = 0; index < snapshot.playerListCount; ++index)
        {
            snapshot.playerIndices[static_cast<std::size_t>(index)] = index;
        }

        context.validator.report(sdk_validation::Status::Pass,
            "PlayerArray count", std::to_string(snapshot.playerCount));
    }

    inline void refreshWorldState(RuntimeContext& context,
        runtime_state::GameSnapshot& snapshot, std::uint64_t world)
    {
        clearEntitySnapshot(snapshot);
        snapshot.world = world;
        snapshot.world2 = world;
        reportUnresolvedNativeLayouts(context);
        refreshLocalChain(context, snapshot, world);
        refreshPlayerArray(context, snapshot);
    }
}

inline void getAllDataloop(RuntimeContext& context,
    runtime_state::RuntimeState& state, WorkerControl& control)
{
    while (!control.stopRequested())
    {
        if (control.waitFor(std::chrono::milliseconds(500)))
            break;

        std::uint64_t world{};
        if (!sdk_runtime::resolveValidatedWorld(context, world))
        {
            state.updateGame([](runtime_state::GameSnapshot& next) {
                sdk_runtime::clearEntitySnapshot(next);
            });
            continue;
        }

        state.updateGame([&](runtime_state::GameSnapshot& next) {
            sdk_runtime::refreshWorldState(context, next, world);
            next.worldReady = true;
        });
    }
}

inline FVector ProjectWorldToScreen(const runtime_state::CameraSnapshot& camera,
    const runtime_state::ScreenMetrics& screen, const FVector& worldLocation)
{
    if (!camera.ready || !screen.valid || !sdk_validation::isFinite(worldLocation) ||
        !sdk_validation::isFinite(camera.viewInfo.Location) ||
        !std::isfinite(camera.viewInfo.FOV) || camera.viewInfo.FOV <= 1.0f ||
        camera.viewInfo.FOV >= 179.0f)
    {
        return {};
    }

    const FVector axisX(camera.matrix.m[0][0], camera.matrix.m[0][1], camera.matrix.m[0][2]);
    const FVector axisY(camera.matrix.m[1][0], camera.matrix.m[1][1], camera.matrix.m[1][2]);
    const FVector axisZ(camera.matrix.m[2][0], camera.matrix.m[2][1], camera.matrix.m[2][2]);
    const FVector delta = worldLocation - camera.viewInfo.Location;
    const FVector transformed(delta.Dot(axisY), delta.Dot(axisZ), delta.Dot(axisX));
    if (transformed.z <= 0.001)
        return {};

    const double centerX = screen.width / 2.0;
    const double centerY = screen.height / 2.0;
    const double focalLength = centerY /
        std::tan(static_cast<double>(camera.viewInfo.FOV) * M_PI / 360.0);
    if (!std::isfinite(focalLength))
        return {};

    FVector projected{};
    projected.x = centerX + transformed.x * focalLength / transformed.z;
    projected.y = centerY - transformed.y * focalLength / transformed.z;
    projected.z = transformed.z;
    return sdk_validation::isFinite(projected) ? projected : FVector{};
}

inline void printViewInfo(const FMinimalViewInfo& value)
{
    std::cout << "Camera Location: X=" << value.Location.x
        << ", Y=" << value.Location.y << ", Z=" << value.Location.z << std::endl;
    std::cout << "Camera Rotation: Pitch=" << value.Rotation.pitch
        << ", Yaw=" << value.Rotation.Yaw << ", Roll=" << value.Rotation.Roll << std::endl;
    std::cout << "Camera FOV: " << value.FOV << std::endl;
}

inline void getMatrix(RuntimeContext& context,
    runtime_state::RuntimeState& state, WorkerControl& control)
{
    while (!control.stopRequested())
    {
        if (!offsets::runtime::ValidatedCameraManagerPointer.has_value())
        {
            state.updateCamera([](runtime_state::CameraSnapshot& next) {
                next = runtime_state::CameraSnapshot{};
            });
            context.validator.report(sdk_validation::Status::Unresolved,
                "CameraCache/POV",
                "no validated APlayerCameraManager pointer was supplied; old controller/camera offsets are not used");
            if (control.waitFor(std::chrono::milliseconds(500)))
                break;
            continue;
        }

        const std::uint64_t cameraManager =
            *offsets::runtime::ValidatedCameraManagerPointer;
        if (!context.validator.pointer(cameraManager,
            "Validated APlayerCameraManager pointer"))
        {
            state.updateCamera([](runtime_state::CameraSnapshot& next) {
                next = runtime_state::CameraSnapshot{};
            });
            if (control.waitFor(std::chrono::milliseconds(500)))
                break;
            continue;
        }

        std::uint64_t pov{};
        if (!sdk_runtime::addOffset(cameraManager,
            offsets::APlayerCameraManager::ViewTarget + offsets::FTViewTarget::POV, pov))
        {
            state.updateCamera([](runtime_state::CameraSnapshot& next) {
                next = runtime_state::CameraSnapshot{};
            });
            if (control.waitFor(std::chrono::milliseconds(500)))
                break;
            continue;
        }

        FVector location{};
        FRotator rotation{};
        float fov{};
        const bool locationRead = sdk_runtime::readField(context, pov,
            offsets::FMinimalViewInfo::Location, location, "FMinimalViewInfo.Location");
        const bool rotationRead = sdk_runtime::readField(context, pov,
            offsets::FMinimalViewInfo::Rotation, rotation, "FMinimalViewInfo.Rotation");
        const bool fovRead = sdk_runtime::readField(context, pov,
            offsets::FMinimalViewInfo::FOV, fov, "FMinimalViewInfo.FOV");

        if (!locationRead || !rotationRead || !fovRead ||
            !sdk_validation::isFinite(location) || !std::isfinite(rotation.pitch) ||
            !std::isfinite(rotation.Yaw) || !std::isfinite(rotation.Roll) ||
            !std::isfinite(fov) || fov <= 1.0f || fov >= 179.0f)
        {
            state.updateCamera([](runtime_state::CameraSnapshot& next) {
                next = runtime_state::CameraSnapshot{};
            });
            context.validator.report(sdk_validation::Status::Fail,
                "Camera POV values", "read failed or values are not finite/sane");
            if (control.waitFor(std::chrono::milliseconds(100)))
                break;
            continue;
        }

        runtime_state::CameraSnapshot next{};
        next.cameraManager = cameraManager;
        next.viewInfo.Location = location;
        next.viewInfo.Rotation = rotation;
        next.viewInfo.FOV = fov;
        next.matrix = Matrix(FVector(rotation.pitch, rotation.Yaw, rotation.Roll), location);
        next.ready = true;
        state.publishCamera(std::move(next));
        context.validator.report(sdk_validation::Status::Pass,
            "Camera POV values", "Location/Rotation/FOV validated through ViewTarget.POV");
        if (control.waitFor(std::chrono::milliseconds(25)))
            break;
    }
}

inline std::string get_name_from_fstring(RuntimeContext& context,
    const runtime_state::GameSnapshot& snapshot, int index)
{
    if (index < 0 || index >= static_cast<int>(runtime_state::kMaxTrackedPlayers) ||
        !sdk_validation::isPlausiblePointer(
            snapshot.players[static_cast<std::size_t>(index)].playerState))
    {
        return {};
    }

    const std::uint64_t playerState =
        snapshot.players[static_cast<std::size_t>(index)].playerState;
    FString nameHeader{};
    std::uint64_t nameHeaderAddress{};
    if (!sdk_runtime::addOffset(playerState, offsets::APlayerState::PlayerNamePrivate,
        nameHeaderAddress) ||
        !context.validator.fstringHeader(nameHeaderAddress,
            "APlayerState.PlayerNamePrivate", nameHeader, 256))
    {
        return {};
    }

    const int length = (std::min)(nameHeader.Num, 256);
    std::wstring wide;
    wide.reserve(static_cast<std::size_t>(length));
    for (int characterIndex = 0; characterIndex < length; ++characterIndex)
    {
        wchar_t character{};
        std::uint64_t characterAddress{};
        if (!memory::tryAddAddress(nameHeader.Data,
            static_cast<std::uint64_t>(characterIndex) * sizeof(wchar_t),
            characterAddress, sizeof(wchar_t)))
        {
            context.validator.report(sdk_validation::Status::Fail,
                "PlayerName data", "invalid character address");
            return {};
        }
        if (!context.validator.read(characterAddress, character, "PlayerName data"))
            return {};
        if (character == L'\0')
            break;
        wide.push_back(character);
    }

    if (wide.empty())
        return {};

    const int required = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
        static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (required <= 0)
    {
        std::string fallback;
        fallback.reserve(wide.size());
        for (const wchar_t character : wide)
            fallback.push_back(static_cast<char>(character));
        return fallback;
    }

    std::string utf8(static_cast<std::size_t>(required), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
        utf8.data(), required, nullptr, nullptr);
    return utf8;
}

inline void draw_skeleton(RuntimeContext& context, int index)
{
    (void)index;
    context.validator.report(sdk_validation::Status::Unresolved,
        "Skeleton/box ESP",
        "disabled until native BoneArray/CachedBoneArray and ComponentToWorld are runtime-validated");
}

inline void cheat(RuntimeContext& context, runtime_state::RuntimeState& state)
{
    ShowFPS();
    state.refreshScreenMetrics();
    const auto screen = state.screenMetrics();
    if (screen && AimAssist::i().relativeFOV != nullptr &&
        *AimAssist::i().relativeFOV && AimAssist::i().fov != nullptr)
    {
        drawFov(static_cast<float>(AimAssist::i().fov->x), *screen);
    }

    runtime_state::RenderSnapshot render{};
    const auto currentGame = state.gameSnapshot();
    if (!currentGame)
    {
        state.publishRender(std::move(render));
        return;
    }

    state.updateGame([&](runtime_state::GameSnapshot& game) {
        render.playerCount = game.playerCount;
        if (game.playerCount <= 0 || game.playerArray == 0)
            return;

        const int count = (std::min)(game.playerListCount,
            static_cast<std::int32_t>(runtime_state::kMaxTrackedPlayers));
        for (int listIndex = 0; listIndex < count; ++listIndex)
        {
            const int index = game.playerIndices[static_cast<std::size_t>(listIndex)];
            if (index < 0 || index >= static_cast<int>(runtime_state::kMaxTrackedPlayers))
                continue;

            runtime_state::PlayerSnapshot& player =
                game.players[static_cast<std::size_t>(index)];
            player = runtime_state::PlayerSnapshot{};
            runtime_state::RenderPlayerSnapshot& renderPlayer =
                render.players[static_cast<std::size_t>(index)];

            const std::string playerStateLabel =
                "AGameStateBase.PlayerArray[" + std::to_string(index) + "]";
            if (!sdk_runtime::readArrayElementPointer(context, game.playerArray, index,
                player.playerState, playerStateLabel) ||
                !context.validator.pointer(player.playerState, playerStateLabel))
            {
                continue;
            }

            if (!sdk_runtime::readRequiredPointer(context, player.playerState,
                offsets::APlayerState::PawnPrivate, player.pawn,
                "APlayerState.PawnPrivate[" + std::to_string(index) + "]"))
            {
                continue;
            }

            if (sdk_runtime::readRequiredPointer(context, player.pawn,
                offsets::AActor::RootComponent, player.rootComponent,
                "AActor.RootComponent[" + std::to_string(index) + "]"))
            {
                if (sdk_runtime::readField(context, player.rootComponent,
                    offsets::USceneComponent::RelativeLocation, player.relativeLocation,
                    "USceneComponent.RelativeLocation[" + std::to_string(index) + "]"))
                {
                    player.positionValid = sdk_runtime::isValidScreenValue(
                        player.relativeLocation);
                    context.validator.report(player.positionValid
                        ? sdk_validation::Status::Pass : sdk_validation::Status::Fail,
                        "RelativeLocation finite[" + std::to_string(index) + "]",
                        player.positionValid ? "finite" : "non-finite");
                }
            }

            sdk_runtime::readCharacterCandidates(context, game, index, player.pawn,
                "Player[" + std::to_string(index) + "]");

            if (ESP::i().isPlayername != nullptr && *ESP::i().isPlayername)
                player.playerName = get_name_from_fstring(context, game, index);

            context.validator.report(sdk_validation::Status::Unresolved,
                "Health-based ESP",
                "current/max health are unavailable without the validated GAS AttributeSet chain");

            if (ESP::i().isSkeleton != nullptr && *ESP::i().isSkeleton)
                draw_skeleton(context, index);

            // Native bone fields are intentionally unresolved; preserve the
            // previous fail-closed behavior by leaving renderPlayer.drawn false.
            renderPlayer.drawn = false;
        }
    });
    state.publishRender(std::move(render));
}
