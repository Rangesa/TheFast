#pragma once

#include "render.hpp"
#include "mem.hpp"
#include "struct.hpp"
#include "offset.hpp"
#include "global.h"
#include "validator.hpp"
#include "runtime_context.hpp"
#include "runtime_parser.hpp"
#include "aimbot.hpp"

#include "../ESP.hpp"
#include "../Module.hpp"
#include "../menu/Menu.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>
#include <iterator>
#include <vector>

inline ESP& espInstance = Singleton<ESP>::i();
inline Transform view;
inline Vec2 screenpos, headpos;
inline DOUBLE viewMatrix[4][4]{};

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

    bool readRequiredPointer(RuntimeContext& context, std::uint64_t base,
        std::uintptr_t offset,
        std::uint64_t& value, const std::string& label)
    {
        if (!readField(context, base, offset, value, label))
            return false;
        return context.validator.pointer(value, label);
    }

    bool readOptionalPointer(RuntimeContext& context, std::uint64_t base,
        std::uintptr_t offset,
        std::uint64_t& value, const std::string& label)
    {
        if (!readField(context, base, offset, value, label))
            return false;
        if (value == 0)
        {
            context.validator.report(sdk_validation::Status::Unresolved, label, "null optional candidate");
            return false;
        }
        return context.validator.pointer(value, label);
    }

    bool readArrayElementPointer(RuntimeContext& context, std::uint64_t data, int index,
        std::uint64_t& value, const std::string& label)
    {
        if (index < 0 ||
            static_cast<std::uint64_t>(index) >
                (std::numeric_limits<std::uint64_t>::max)() / sizeof(std::uint64_t))
        {
            context.validator.report(sdk_validation::Status::Fail, label, "invalid array element address");
            value = 0;
            return false;
        }

        std::uint64_t elementAddress{};
        if (!memory::tryAddAddress(data,
            static_cast<std::uint64_t>(index) * sizeof(std::uint64_t),
            elementAddress, sizeof(std::uint64_t)))
        {
            context.validator.report(sdk_validation::Status::Fail, label, "invalid array element address");
            value = 0;
            return false;
        }

        return context.validator.read(elementAddress, value, label);
    }

    bool isValidScreenValue(const FVector& value) noexcept
    {
        return sdk_validation::isFinite(value) &&
            std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    void clearEntitySnapshot()
    {
        allplayer = {};
        playerCount = 0;
        GameStatef = 0;
        GameStatef2 = 0;
        playerarrayf = 0;
        playerarrayf2 = 0;
        owning = 0;
        LocalPlayers = 0;
        self = 0;
        localcontroller = 0;
        ackpawn = 0;
        localteam = 0;
        level = 0;
        localteamindex = -1;

        std::fill(std::begin(playerStatePointer), std::end(playerStatePointer), 0);
        std::fill(std::begin(pawnPointer), std::end(pawnPointer), 0);
        std::fill(std::begin(rootComponentPointer), std::end(rootComponentPointer), 0);
        std::fill(std::begin(squadComponentPointer), std::end(squadComponentPointer), 0);
        std::fill(std::begin(squadIndex), std::end(squadIndex), 0);
        std::fill(std::begin(healthComponentPointer), std::end(healthComponentPointer), 0);
        std::fill(std::begin(standardMeshPointer), std::end(standardMeshPointer), 0);
        std::fill(std::begin(embarkMeshPointer), std::end(embarkMeshPointer), 0);
        std::fill(std::begin(firstPersonMeshPointer), std::end(firstPersonMeshPointer), 0);
        std::fill(std::begin(positionValid), std::end(positionValid), false);
        std::fill(std::begin(squadValid), std::end(squadValid), false);
        std::fill(std::begin(meshCandidateValid), std::end(meshCandidateValid), false);
        std::fill(std::begin(healthValid), std::end(healthValid), false);
        std::fill(std::begin(drawed), std::end(drawed), false);
        std::fill(&head[0][0], &head[0][0] + (kMaxTrackedPlayers * 2), Vec3{});
        std::fill(&feet[0][0], &feet[0][0] + (kMaxTrackedPlayers * 2), Vec3{});
        std::fill(std::begin(distancess), std::end(distancess), 0.0);
        std::fill(std::begin(playerName), std::end(playerName), std::string{});
    }

    void reportUnresolvedNativeLayouts(RuntimeContext& context)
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

    void readCharacterCandidates(RuntimeContext& context, int index,
        std::uint64_t character, const std::string& label)
    {
        if (index < 0 || index >= static_cast<int>(kMaxTrackedPlayers) ||
            !sdk_validation::isPlausiblePointer(character))
        {
            return;
        }

        std::uint64_t healthComponent{};
        if (readRequiredPointer(context, character, offsets::ADiscoveryCharacter::HealthComponent,
            healthComponent, label + ".HealthComponent"))
        {
            healthComponentPointer[index] = healthComponent;
        }

        std::uint64_t squadComponent{};
        if (readRequiredPointer(context, character, offsets::ADiscoveryCharacter::SquadComponent,
            squadComponent, label + ".SquadComponent"))
        {
            squadComponentPointer[index] = squadComponent;
            std::int32_t value{};
            if (readField(context, squadComponent, offsets::USquadComponent::SquadIndex,
                value, label + ".SquadComponent.SquadIndex"))
            {
                if (value >= 0 && value <= 64)
                {
                    squadIndex[index] = value;
                    squadValid[index] = true;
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
        const bool haveStandard = readOptionalPointer(context, character, offsets::ACharacter::Mesh,
            standardMesh, label + ".ACharacter.Mesh");
        const bool haveEmbark = readOptionalPointer(context, character, offsets::AEmbarkCharacterBase::EmbarkMesh,
            embarkMesh, label + ".AEmbarkCharacterBase.EmbarkMesh");
        const bool haveFirstPerson = readOptionalPointer(context, character, offsets::ADiscoveryCharacter::FirstPersonMesh,
            firstPersonMesh, label + ".FirstPersonMesh");
        standardMeshPointer[index] = standardMesh;
        embarkMeshPointer[index] = embarkMesh;
        firstPersonMeshPointer[index] = firstPersonMesh;
        meshCandidateValid[index] = haveStandard || haveEmbark || haveFirstPerson;

        context.validator.report(sdk_validation::Status::Unresolved,
            "Mesh selection for " + label,
            "standard 3P, Embark, and first-person candidates require runtime class/usage validation");
    }

    bool resolveValidatedWorld(RuntimeContext& context, std::uint64_t& world)
    {
        runtime_parser::ProductionParser parser(context);
        const runtime_parser::ParseResult result = parser.resolveWorld();
        world = result.world;
        return result.ok();
    }

    void refreshLocalChain(RuntimeContext& context, std::uint64_t world)
    {
        if (!readRequiredPointer(context, world, offsets::UWorld::PersistentLevel,
            level, "UWorld.PersistentLevel"))
        {
            return;
        }

        if (!readRequiredPointer(context, world, offsets::UWorld::OwningGameInstance,
            owning, "UWorld.OwningGameInstance"))
        {
            return;
        }

        TArrayHeader localPlayers{};
        std::uint64_t localPlayersAddress{};
        if (!addOffset(owning, offsets::UGameInstance::LocalPlayers, localPlayersAddress) ||
            !context.validator.arrayHeader(localPlayersAddress, "UGameInstance.LocalPlayers",
                localPlayers, 64))
        {
            return;
        }
        LocalPlayers = localPlayers.Data;
        if (localPlayers.Num == 0)
        {
            context.validator.report(sdk_validation::Status::Fail,
                "UGameInstance.LocalPlayers[0]", "array is empty");
            return;
        }

        if (!readArrayElementPointer(context, localPlayers.Data, 0, self,
            "UGameInstance.LocalPlayers[0]") ||
            !context.validator.pointer(self, "ULocalPlayer pointer"))
        {
            return;
        }

        if (!readRequiredPointer(context, self, offsets::UPlayer::PlayerController,
            localcontroller, "UPlayer.PlayerController"))
        {
            return;
        }
        if (!readRequiredPointer(context, localcontroller, offsets::AController::PlayerState,
            playerStatePointer[0], "AController.PlayerState"))
        {
            return;
        }
        if (!readRequiredPointer(context, localcontroller, offsets::AController::Pawn,
            ackpawn, "AController.Pawn"))
        {
            return;
        }

        std::uint64_t controllerCharacter{};
        if (readRequiredPointer(context, localcontroller, offsets::AController::Character,
            controllerCharacter, "AController.Character"))
        {
            readCharacterCandidates(context, 0, controllerCharacter, "LocalCharacter");
        }
        else
        {
            readCharacterCandidates(context, 0, ackpawn, "LocalPawn candidate");
        }

        if (readRequiredPointer(context, ackpawn, offsets::AActor::RootComponent,
            rootComponentPointer[0], "AActor.RootComponent(local)"))
        {
            if (readField(context, rootComponentPointer[0], offsets::USceneComponent::RelativeLocation,
                relativeLocation[0], "USceneComponent.RelativeLocation(local)"))
            {
                positionValid[0] = isValidScreenValue(relativeLocation[0]);
                context.validator.report(positionValid[0] ? sdk_validation::Status::Pass : sdk_validation::Status::Fail,
                    "Local RelativeLocation finite",
                    positionValid[0] ? "finite" : "non-finite");
            }
        }

        localteam = squadComponentPointer[0];
        if (squadValid[0])
        {
            localteamindex = squadIndex[0];
            context.validator.report(sdk_validation::Status::Pass,
                "Local SquadIndex", std::to_string(localteamindex));
        }
    }

    void refreshPlayerArray(RuntimeContext& context)
    {
        if (!offsets::runtime::ValidatedGameStatePointer.has_value())
        {
            context.validator.report(sdk_validation::Status::Unresolved,
                "UWorld->GameState",
                "no named GameState member is present in the supplied reflection SDK; no legacy field is used");
            return;
        }

        GameStatef = *offsets::runtime::ValidatedGameStatePointer;
        if (!context.validator.pointer(GameStatef, "Validated GameState pointer"))
            return;
        GameStatef2 = GameStatef;

        TArrayHeader players{};
        std::uint64_t playerArrayAddress{};
        if (!addOffset(GameStatef, offsets::AGameStateBase::PlayerArray, playerArrayAddress) ||
            !context.validator.arrayHeader(playerArrayAddress, "AGameStateBase.PlayerArray", players, 100000))
        {
            return;
        }

        playerarrayf = players.Data;
        playerarrayf2 = playerarrayf;
        playerCount = (std::min)(players.Num, static_cast<std::int32_t>(kMaxTrackedPlayers));
        for (int index = 0; index < playerCount; ++index)
            allplayer.i[allplayer.sum++] = index;

        context.validator.report(sdk_validation::Status::Pass,
            "PlayerArray count", std::to_string(playerCount));
    }

    void refreshWorldState(RuntimeContext& context, std::uint64_t world)
    {
        clearEntitySnapshot();
        UWorldf = world;
        UWorld2f = world;
        reportUnresolvedNativeLayouts(context);
        refreshLocalChain(context, world);
        refreshPlayerArray(context);
    }
}

inline void getAllDataloop(RuntimeContext& context)
{
    while (applicationRunning.load(std::memory_order_acquire))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        std::uint64_t world{};
        if (!sdk_runtime::resolveValidatedWorld(context, world))
        {
            sdk_runtime::clearEntitySnapshot();
            sdkWorldReady.store(false);
            continue;
        }

        sdkWorldReady.store(true);
        sdk_runtime::refreshWorldState(context, world);
    }
}

inline FVector ProjectWorldToScreen(const FVector& worldLocation)
{
    if (!cameraReady.load() || !sdk_validation::isFinite(worldLocation) ||
        !sdk_validation::isFinite(ViewInfo.Location) ||
        !std::isfinite(ViewInfo.FOV) || ViewInfo.FOV <= 1.0f || ViewInfo.FOV >= 179.0f)
    {
        return {};
    }

    const FVector axisX(tempMatrix.m[0][0], tempMatrix.m[0][1], tempMatrix.m[0][2]);
    const FVector axisY(tempMatrix.m[1][0], tempMatrix.m[1][1], tempMatrix.m[1][2]);
    const FVector axisZ(tempMatrix.m[2][0], tempMatrix.m[2][1], tempMatrix.m[2][2]);
    const FVector delta = worldLocation - ViewInfo.Location;
    const FVector transformed(delta.Dot(axisY), delta.Dot(axisZ), delta.Dot(axisX));
    if (transformed.z <= 0.001)
        return {};

    const double centerX = screenWidth / 2.0;
    const double centerY = screenHeight / 2.0;
    const double focalLength = centerY / std::tan(static_cast<double>(ViewInfo.FOV) * M_PI / 360.0);
    if (!std::isfinite(focalLength))
        return {};

    FVector screen{};
    screen.x = centerX + transformed.x * focalLength / transformed.z;
    screen.y = centerY - transformed.y * focalLength / transformed.z;
    screen.z = transformed.z;
    return sdk_validation::isFinite(screen) ? screen : FVector{};
}

inline void printViewInfo(const FMinimalViewInfo& value)
{
    std::cout << "Camera Location: X=" << value.Location.x
        << ", Y=" << value.Location.y << ", Z=" << value.Location.z << std::endl;
    std::cout << "Camera Rotation: Pitch=" << value.Rotation.pitch
        << ", Yaw=" << value.Rotation.Yaw << ", Roll=" << value.Rotation.Roll << std::endl;
    std::cout << "Camera FOV: " << value.FOV << std::endl;
}

inline void getMatrix(RuntimeContext& context)
{
    while (applicationRunning.load(std::memory_order_acquire))
    {
        if (!offsets::runtime::ValidatedCameraManagerPointer.has_value())
        {
            cameraReady.store(false);
            context.validator.report(sdk_validation::Status::Unresolved,
                "CameraCache/POV", 
                "no validated APlayerCameraManager pointer was supplied; old controller/camera offsets are not used");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }

        viewview = *offsets::runtime::ValidatedCameraManagerPointer;
        if (!context.validator.pointer(viewview, "Validated APlayerCameraManager pointer"))
        {
            cameraReady.store(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }

        std::uint64_t pov{};
        if (!sdk_runtime::addOffset(viewview,
            offsets::APlayerCameraManager::ViewTarget + offsets::FTViewTarget::POV, pov))
        {
            cameraReady.store(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }

        FVector location{};
        FRotator rotation{};
        float fov{};
        const bool locationRead = sdk_runtime::readField(context, pov, offsets::FMinimalViewInfo::Location,
            location, "FMinimalViewInfo.Location");
        const bool rotationRead = sdk_runtime::readField(context, pov, offsets::FMinimalViewInfo::Rotation,
            rotation, "FMinimalViewInfo.Rotation");
        const bool fovRead = sdk_runtime::readField(context, pov, offsets::FMinimalViewInfo::FOV,
            fov, "FMinimalViewInfo.FOV");

        if (!locationRead || !rotationRead || !fovRead || !sdk_validation::isFinite(location) ||
            !std::isfinite(rotation.pitch) || !std::isfinite(rotation.Yaw) ||
            !std::isfinite(rotation.Roll) || !std::isfinite(fov) || fov <= 1.0f || fov >= 179.0f)
        {
            cameraReady.store(false);
            context.validator.report(sdk_validation::Status::Fail,
                "Camera POV values", "read failed or values are not finite/sane");
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        ViewInfo.Location = location;
        ViewInfo.Rotation = rotation;
        ViewInfo.FOV = fov;
        tempMatrix = Matrix(FVector(rotation.pitch, rotation.Yaw, rotation.Roll), location);
        cameraReady.store(true);
        context.validator.report(sdk_validation::Status::Pass,
            "Camera POV values", "Location/Rotation/FOV validated through ViewTarget.POV");
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

inline std::string get_name_from_fstring(RuntimeContext& context, int index)
{
    if (index < 0 || index >= static_cast<int>(kMaxTrackedPlayers) ||
        !sdk_validation::isPlausiblePointer(playerStatePointer[index]))
    {
        return {};
    }

    FString nameHeader{};
    std::uint64_t nameHeaderAddress{};
    if (!sdk_runtime::addOffset(playerStatePointer[index],
        offsets::APlayerState::PlayerNamePrivate, nameHeaderAddress) ||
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
        if (!context.validator.read(
            characterAddress,
            character,
            "PlayerName data"))
        {
            return {};
        }
        if (character == L'\0')
            break;
        wide.push_back(character);
    }

    if (wide.empty())
        return {};

    const int required = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
        nullptr, 0, nullptr, nullptr);
    if (required <= 0)
        return std::string(wide.begin(), wide.end());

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

inline void cheat(RuntimeContext& context)
{
    ShowFPS();
    if (*(AimAssist::i().relativeFOV))
        drawFov(AimAssist::i().fov->x);

    if (playerCount <= 0 || playerarrayf == 0)
        return;

    const int count = (std::min)(allplayer.sum, static_cast<int>(kMaxTrackedPlayers));
    for (int listIndex = 0; listIndex < count; ++listIndex)
    {
        const int index = allplayer.i[listIndex];
        if (index < 0 || index >= static_cast<int>(kMaxTrackedPlayers))
            continue;

        drawed[index] = false;
        head[index][1] = {};
        feet[index][1] = {};
        healthValid[index] = false;

        std::uint64_t playerState{};
        const std::string playerStateLabel =
            "AGameStateBase.PlayerArray[" + std::to_string(index) + "]";
        if (!sdk_runtime::readArrayElementPointer(context, playerarrayf, index, playerState,
            playerStateLabel) || !context.validator.pointer(playerState, playerStateLabel))
        {
            continue;
        }
        playerStatePointer[index] = playerState;

        if (!sdk_runtime::readRequiredPointer(context, playerState, offsets::APlayerState::PawnPrivate,
            pawnPointer[index], "APlayerState.PawnPrivate[" + std::to_string(index) + "]"))
        {
            continue;
        }

        if (sdk_runtime::readRequiredPointer(context, pawnPointer[index], offsets::AActor::RootComponent,
            rootComponentPointer[index], "AActor.RootComponent[" + std::to_string(index) + "]"))
        {
            if (sdk_runtime::readField(context, rootComponentPointer[index], offsets::USceneComponent::RelativeLocation,
                relativeLocation[index], "USceneComponent.RelativeLocation[" + std::to_string(index) + "]"))
            {
                positionValid[index] = sdk_runtime::isValidScreenValue(relativeLocation[index]);
                context.validator.report(positionValid[index] ? sdk_validation::Status::Pass : sdk_validation::Status::Fail,
                    "RelativeLocation finite[" + std::to_string(index) + "]",
                    positionValid[index] ? "finite" : "non-finite");
            }
        }

        sdk_runtime::readCharacterCandidates(context, index, pawnPointer[index],
            "Player[" + std::to_string(index) + "]");

        if (ESP::i().isPlayername != nullptr && *ESP::i().isPlayername)
            playerName[index] = get_name_from_fstring(context, index);

        // Current health is deliberately not substituted with HealthMin,
        // HealthMax, or StartingHealth.  Without the GAS AttributeSet lookup,
        // health-based filtering and health bars remain disabled.
        context.validator.report(sdk_validation::Status::Unresolved,
            "Health-based ESP", "current/max health are unavailable without the validated GAS AttributeSet chain");

        // No native bone read is allowed here.  This keeps the old mesh/bone
        // offsets from silently producing false geometry or aim targets.
        if (ESP::i().isSkeleton != nullptr && *ESP::i().isSkeleton)
            draw_skeleton(context, index);
    }
}
