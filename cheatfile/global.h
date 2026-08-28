#pragma once

#include <Windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "struct.hpp"

inline constexpr std::size_t kMaxTrackedPlayers = 1024;

// Snapshot state.  These are inline C++17 variables so the header remains
// single-definition safe while preserving the existing project architecture.
inline entitylist allplayer{};
inline FMinimalViewInfo ViewInfo{};
inline std::atomic_bool cameraReady{false};
inline std::atomic_bool sdkWorldReady{false};
inline std::atomic_bool applicationRunning{true};
inline double distancess[kMaxTrackedPlayers]{};

inline std::uint64_t UWorldf{};
inline std::uint64_t UWorld2f{};
inline std::uint64_t UWorld3f{};
inline std::uint64_t level{};
inline std::uint64_t worldactor{};
inline int worldcount{};
inline int playerCount{};

// GameState is intentionally not read from UWorld.  This optional pointer can
// only be populated by a separately validated runtime/snapshot resolver.
inline std::uint64_t GameStatef{};
inline std::uint64_t GameStatef2{};
inline std::uint64_t playerarrayf{};
inline std::uint64_t playerarrayf2{};

// Local-player chain state.
inline std::uint64_t owning{};
inline std::uint64_t LocalPlayers{};
inline std::uint64_t self{};
inline std::uint64_t localcontroller{};
inline std::uint64_t ackpawn{};
inline std::uint64_t localteam{};
inline std::int32_t localteamindex{-1};

// Camera manager is not exposed as a controller member by the supplied SDK.
// viewview is therefore only a runtime-validated pointer, never an offset.
inline std::uint64_t viewview{};

// Per-player reflection-visible pointers and values.
inline std::uint64_t playerStatePointer[kMaxTrackedPlayers]{};
inline std::uint64_t pawnPointer[kMaxTrackedPlayers]{};
inline std::uint64_t rootComponentPointer[kMaxTrackedPlayers]{};
inline std::uint64_t squadComponentPointer[kMaxTrackedPlayers]{};
inline std::int32_t squadIndex[kMaxTrackedPlayers]{};
inline std::uint64_t healthComponentPointer[kMaxTrackedPlayers]{};
inline std::uint64_t standardMeshPointer[kMaxTrackedPlayers]{};
inline std::uint64_t embarkMeshPointer[kMaxTrackedPlayers]{};
inline std::uint64_t firstPersonMeshPointer[kMaxTrackedPlayers]{};
inline bool positionValid[kMaxTrackedPlayers]{};
inline bool squadValid[kMaxTrackedPlayers]{};
inline bool meshCandidateValid[kMaxTrackedPlayers]{};
inline bool healthValid[kMaxTrackedPlayers]{};
inline FVector relativeLocation[kMaxTrackedPlayers]{};
inline std::string playerName[kMaxTrackedPlayers]{};

// Native skeletal fields are unresolved in the reflection SDK.  Keep only
// drawing IDs; no bone buffers or guessed ComponentToWorld fields remain.
inline std::vector<int> boneIds = {1, 4, 7, 8, 9, 10, 11, 32, 33, 34, 65, 66, 67, 69, 70, 71};

// Aimbot compatibility state.  It remains fail-closed until a validated bone
// layout supplies head coordinates and sets drawed[i] to true.
inline Vec3 head[kMaxTrackedPlayers][2]{};
inline Vec3 feet[kMaxTrackedPlayers][2]{};
inline bool drawed[kMaxTrackedPlayers]{};

inline int leftkey{};
inline int rightkey{};
inline int sidekey1{};
inline int sidekey2{};
inline float fovRadius = 50.0f;
inline std::vector<bool> currentKeyState(256, false);
inline std::vector<bool> recentKeyState(256, false);
inline float aim_sensitive = 1.0f;
inline float speed = 60.0f;
inline int targetIndex{-1};
inline bool checkaim{false};
inline int ii{};

inline double screenWidth = GetSystemMetrics(SM_CXSCREEN);
inline double screenHeight = GetSystemMetrics(SM_CYSCREEN);
inline int screenCenterX = static_cast<int>(screenWidth / 2.0);
inline int screenCenterY = static_cast<int>(screenHeight / 2.0);

inline Vec3 minScreenPos{};
inline Vec3 maxScreenPos{};
inline ImVec2 textPos[kMaxTrackedPlayers]{};
inline ImVec2 paddedBoxPos[kMaxTrackedPlayers]{};
inline ImVec2 paddedBoxSize[kMaxTrackedPlayers]{};
inline ImVec2 textSize[kMaxTrackedPlayers]{};

inline D3DMATRIX tempMatrix{};
