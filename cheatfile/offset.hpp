#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

// These are reflection-visible member offsets from the SDK supplied with this
// update.  They are intentionally kept separate from process-global RVAs and
// from native/private layouts that the reflection dump does not expose.
namespace offsets
{
    namespace UWorld
    {
        // SDK: Class.cpp, UWorld::PersistentLevel
        inline constexpr std::uintptr_t PersistentLevel = 0x118;
        // SDK: Class.cpp, UWorld::OwningGameInstance
        inline constexpr std::uintptr_t OwningGameInstance = 0x588;
    }

    namespace UGameInstance
    {
        // SDK: Class.cpp, UGameInstance::LocalPlayers
        inline constexpr std::uintptr_t LocalPlayers = 0x118;
    }

    namespace UPlayer
    {
        // SDK: Class.cpp, UPlayer::PlayerController
        inline constexpr std::uintptr_t PlayerController = 0x98;
    }

    namespace AController
    {
        // SDK: Class.cpp, AController::PlayerState
        inline constexpr std::uintptr_t PlayerState = 0x3F8;
        // SDK: Class.cpp, AController::Pawn
        inline constexpr std::uintptr_t Pawn = 0x408;
        // SDK: Class.cpp, AController::Character
        inline constexpr std::uintptr_t Character = 0x420;
        // SDK: Class.cpp, AController::ControlRotation
        inline constexpr std::uintptr_t ControlRotation = 0x448;
    }

    namespace AGameStateBase
    {
        // SDK: Class.cpp, AGameStateBase::PlayerArray
        inline constexpr std::uintptr_t PlayerArray = 0x478;
    }

    namespace APlayerState
    {
        // SDK: Class.cpp, APlayerState::PawnPrivate
        inline constexpr std::uintptr_t PawnPrivate = 0x440;
        // SDK: Class.cpp, APlayerState::PlayerNamePrivate
        inline constexpr std::uintptr_t PlayerNamePrivate = 0x460;
    }

    namespace AActor
    {
        // SDK: Class.cpp, AActor::RootComponent
        inline constexpr std::uintptr_t RootComponent = 0x240;
    }

    namespace USceneComponent
    {
        // SDK: Class.cpp, USceneComponent::RelativeLocation
        inline constexpr std::uintptr_t RelativeLocation = 0x258;
        // SDK: Class.cpp, USceneComponent::RelativeRotation
        inline constexpr std::uintptr_t RelativeRotation = 0x270;
        // SDK: Class.cpp, USceneComponent::RelativeScale3D
        inline constexpr std::uintptr_t RelativeScale3D = 0x288;
        // SDK: Class.cpp, USceneComponent::ComponentVelocity
        inline constexpr std::uintptr_t ComponentVelocity = 0x2A0;
    }

    namespace ACharacter
    {
        // SDK: Class.cpp, ACharacter::Mesh.  This is the standard 3P
        // candidate; selecting the correct runtime object still needs a
        // validated class identity.
        inline constexpr std::uintptr_t Mesh = 0x448;
    }

    namespace AEmbarkCharacterBase
    {
        // SDK: Class.cpp, AEmbarkCharacterBase::AbilitySystem
        inline constexpr std::uintptr_t AbilitySystem = 0x7A8;
        // SDK: Class.cpp, AEmbarkCharacterBase::EmbarkMesh
        inline constexpr std::uintptr_t EmbarkMesh = 0x7C8;
        // SDK: Class.cpp, AEmbarkCharacterBase::TeamId
        inline constexpr std::uintptr_t TeamId = 0x802;
    }

    namespace AEmbarkPawn
    {
        // SDK: Class.cpp, AEmbarkPawn::AbilitySystem
        inline constexpr std::uintptr_t AbilitySystem = 0x468;
        // SDK: Class.cpp, AEmbarkPawn::TeamId
        inline constexpr std::uintptr_t TeamId = 0x4F1;
    }

    namespace ADiscoveryCharacter
    {
        // SDK: Class.cpp, ADiscoveryCharacter::FirstPersonMesh
        inline constexpr std::uintptr_t FirstPersonMesh = 0xC30;
        // SDK: Class.cpp, ADiscoveryCharacter::FollowCamera
        inline constexpr std::uintptr_t FollowCamera = 0xC60;
        // SDK: Class.cpp, ADiscoveryCharacter::HealthComponent
        inline constexpr std::uintptr_t HealthComponent = 0xD00;
        // SDK: Class.cpp, ADiscoveryCharacter::AimComponent
        inline constexpr std::uintptr_t AimComponent = 0xD78;
        // SDK: Class.cpp, ADiscoveryCharacter::InventoryComponent
        inline constexpr std::uintptr_t InventoryComponent = 0xD88;
        // SDK: Class.cpp, ADiscoveryCharacter::SquadComponent
        inline constexpr std::uintptr_t SquadComponent = 0xDA0;
        // SDK: Class.cpp, ADiscoveryCharacter::CameraManagerComponent
        inline constexpr std::uintptr_t CameraManagerComponent = 0xDB0;
        // SDK: Class.cpp, ADiscoveryCharacter::OcclusionPointsComponent
        inline constexpr std::uintptr_t OcclusionPointsComponent = 0xDE0;
        // SDK: Class.cpp, ADiscoveryCharacter::OutlineComponent
        inline constexpr std::uintptr_t OutlineComponent = 0xE60;
        // SDK: Class.cpp, ADiscoveryCharacter::AimAssistComponent
        inline constexpr std::uintptr_t AimAssistComponent = 0xE68;
    }

    namespace USquadComponent
    {
        // SDK: Class.cpp, USquadComponent::SquadIndex
        inline constexpr std::uintptr_t SquadIndex = 0x180;
        // SDK: Class.cpp, USquadComponent::PlayerIndexInSquad
        inline constexpr std::uintptr_t PlayerIndexInSquad = 0x184;
    }

    namespace UHealthComponent
    {
        // SDK: Class.cpp, UHealthComponent::HealthMin.  This is not current
        // health and must never be used as a current-health read.
        inline constexpr std::uintptr_t HealthMin = 0x5D0;
        // SDK: Class.cpp, UHealthComponent::HealthMax.  This is not the
        // runtime current-health attribute.
        inline constexpr std::uintptr_t HealthMax = 0x5D8;
        // SDK: Class.cpp, UHealthComponent::StartingHealth.  This is not
        // current health.
        inline constexpr std::uintptr_t StartingHealth = 0x5E8;
    }

    namespace UDiscoveryDamageModelAttributeSet
    {
        // SDK: Class.cpp, UDiscoveryDamageModelAttributeSet::Health
        inline constexpr std::uintptr_t Health = 0xB0;
        // SDK: Class.cpp, UDiscoveryDamageModelAttributeSet::MaxHealth
        inline constexpr std::uintptr_t MaxHealth = 0xC8;
        // SDK: Class.cpp, UDiscoveryDamageModelAttributeSet::Overshield
        inline constexpr std::uintptr_t Overshield = 0xE0;
        // SDK: Class.cpp, UDiscoveryDamageModelAttributeSet::MaxOvershield
        inline constexpr std::uintptr_t MaxOvershield = 0xF8;
        // SDK: Class.cpp, UDiscoveryDamageModelAttributeSet::DamageTaken
        inline constexpr std::uintptr_t DamageTaken = 0x110;
        // SDK: Class.cpp,
        // UDiscoveryDamageModelAttributeSet::IncomingDamageMultiplier
        inline constexpr std::uintptr_t IncomingDamageMultiplier = 0x128;
    }

    namespace FGameplayAttributeData
    {
        // SDK: Struct.cpp, FGameplayAttributeData::BaseValue
        inline constexpr std::uintptr_t BaseValue = 0x08;
        // SDK: Struct.cpp, FGameplayAttributeData::CurrentValue
        inline constexpr std::uintptr_t CurrentValue = 0x0C;
    }

    namespace FAngelscriptGameplayAttributeData
    {
        // SDK: Struct.cpp, FAngelscriptGameplayAttributeData::AttributeName
        inline constexpr std::uintptr_t AttributeName = 0x10;
    }

    namespace APlayerCameraManager
    {
        // SDK: Class.cpp, APlayerCameraManager::PCOwner
        inline constexpr std::uintptr_t PCOwner = 0x420;
        // SDK: Class.cpp, APlayerCameraManager::DefaultFOV
        inline constexpr std::uintptr_t DefaultFOV = 0x430;
        // SDK: Class.cpp, APlayerCameraManager::ViewTarget
        // This member is an embedded FTViewTarget, not a pointer.
        inline constexpr std::uintptr_t ViewTarget = 0x460;
    }

    namespace FTViewTarget
    {
        // SDK: Struct.cpp, FTViewTarget::Target
        inline constexpr std::uintptr_t Target = 0x00;
        // SDK: Struct.cpp, FTViewTarget::POV
        inline constexpr std::uintptr_t POV = 0x10;
        // SDK: Struct.cpp, FTViewTarget::PlayerState
        inline constexpr std::uintptr_t PlayerState = 0x940;
    }

    namespace FMinimalViewInfo
    {
        // SDK: Struct.cpp, FMinimalViewInfo::Location
        inline constexpr std::uintptr_t Location = 0x10;
        // SDK: Struct.cpp, FMinimalViewInfo::Rotation
        inline constexpr std::uintptr_t Rotation = 0x30;
        // SDK: Struct.cpp, FMinimalViewInfo::FOV
        inline constexpr std::uintptr_t FOV = 0x58;
    }

    namespace FCameraCacheEntry
    {
        // SDK: Struct.cpp, FCameraCacheEntry::POV
        inline constexpr std::uintptr_t POV = 0x10;
    }

    namespace TArray
    {
        // SDK: Struct.cpp TArray-shaped fields: Data/Num/Max native header.
        inline constexpr std::uintptr_t Data = 0x00;
        inline constexpr std::uintptr_t Num = 0x08;
        inline constexpr std::uintptr_t Max = 0x0C;
    }

    namespace FString
    {
        // SDK: Struct.cpp FString-shaped fields: Data/Num/Max native header.
        inline constexpr std::uintptr_t Data = 0x00;
        inline constexpr std::uintptr_t Num = 0x08;
        inline constexpr std::uintptr_t Max = 0x0C;
    }

    namespace native_unresolved
    {
        // Deliberately no numeric constants here.  The supplied reflection
        // SDK does not establish these native/private layouts:
        // - process-global GWorld/GObjects/GNames RVAs
        // - UWorld::GameState (not exposed as a named member)
        // - BoneArray/CachedBoneArray
        // - ComponentToWorld
        // - PlayerController -> PlayerCameraManager
        // - CameraCachePrivate/POV acquisition chain
        // - AbilitySystem -> UDiscoveryDamageModelAttributeSet lookup
    }

    namespace runtime
    {
        // Optional values may only be populated by an external, separately
        // validated runtime/snapshot resolver.  Empty is the safe default.
        inline std::optional<std::uintptr_t> ValidatedGWorldSlotRva{};
        inline std::optional<std::uintptr_t> ValidatedGameStatePointer{};
        inline std::optional<std::uintptr_t> ValidatedCameraManagerPointer{};
    }
}
