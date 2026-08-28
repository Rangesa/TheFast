#pragma once

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <limits>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d9types.h>
#include <d3d9.h>
#include <imgui.h>

#pragma comment(lib, "d3d9.lib")

#ifndef M_PI
#define M_PI 3.14159265358979323846264338327950288419716939937510
#endif

// The SDK's TArray/FString fields use the native 64-bit header:
// Data (pointer) + Num (int32) + Max (int32) = 0x10 bytes.
struct TArrayHeader
{
    std::uint64_t Data{};
    std::int32_t Num{};
    std::int32_t Max{};

    [[nodiscard]] bool IsSane(std::int32_t maxAllowed = 100000) const noexcept
    {
        return Num >= 0 && Max >= Num && Max <= maxAllowed &&
            (Num == 0 || Data >= 0x10000);
    }
};

struct FString
{
    std::uint64_t Data{};
    std::int32_t Num{};
    std::int32_t Max{};

    [[nodiscard]] bool IsSane(std::int32_t maxAllowed = 1024) const noexcept
    {
        return Num >= 0 && Max >= Num && Max <= maxAllowed &&
            (Num == 0 || Data >= 0x10000);
    }
};

struct FName
{
    std::int32_t ComparisonIndex{};
    std::int32_t Number{};
};

struct FGameplayAttributeData
{
    std::uint8_t Pad_0000[0x08]{};
    float BaseValue{};
    float CurrentValue{};
};

// SDK: Struct.cpp, FAngelscriptGameplayAttributeData.  This is the type used
// by UDiscoveryDamageModelAttributeSet; it is not the health-component object.
struct FAngelscriptGameplayAttributeData : FGameplayAttributeData
{
    FName AttributeName{};
};

static_assert(sizeof(TArrayHeader) == 0x10);
static_assert(sizeof(FString) == 0x10);
static_assert(sizeof(FName) == 0x08);
static_assert(sizeof(FGameplayAttributeData) == 0x10);
static_assert(sizeof(FAngelscriptGameplayAttributeData) == 0x18);
static_assert(offsetof(TArrayHeader, Data) == 0x00);
static_assert(offsetof(TArrayHeader, Num) == 0x08);
static_assert(offsetof(TArrayHeader, Max) == 0x0C);
static_assert(offsetof(FString, Data) == 0x00);
static_assert(offsetof(FString, Num) == 0x08);
static_assert(offsetof(FString, Max) == 0x0C);
static_assert(offsetof(FGameplayAttributeData, BaseValue) == 0x08);
static_assert(offsetof(FGameplayAttributeData, CurrentValue) == 0x0C);
static_assert(offsetof(FAngelscriptGameplayAttributeData, AttributeName) == 0x10);

struct entitylist
{
    int i[10000]{};
    int sum{};
};

class Vec2
{
public:
    double x{}, y{};

    Vec2() = default;
    Vec2(double x_, double y_) : x(x_), y(y_) {}
    Vec2(ImVec2 value) : x(static_cast<double>(value.x)), y(static_cast<double>(value.y)) {}

    Vec2& operator=(const ImVec2& value)
    {
        x = static_cast<double>(value.x);
        y = static_cast<double>(value.y);
        return *this;
    }

    Vec2 operator+(const Vec2& value) const { return {x + value.x, y + value.y}; }
    Vec2 operator-(const Vec2& value) const { return {x - value.x, y - value.y}; }
    Vec2 operator*(const Vec2& value) const { return {x * value.x, y * value.y}; }
    Vec2 operator/(const Vec2& value) const { return {x / value.x, y / value.y}; }
    Vec2 operator*(double value) const { return {x * value, y * value}; }
    Vec2 operator/(double value) const { return {x / value, y / value}; }

    bool operator==(const Vec2& value) const { return x == value.x && y == value.y; }
    bool operator!=(const Vec2& value) const { return !(*this == value); }

    ImVec2 ToImVec2() const { return {static_cast<float>(x), static_cast<float>(y)}; }
    double Length() const { return std::sqrt(x * x + y * y); }
    double DistanceTo(const Vec2& value) const { return (*this - value).Length(); }
};

class Vec3
{
public:
    double x{}, y{}, z{};

    Vec3() = default;
    Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& value) const { return {x + value.x, y + value.y, z + value.z}; }
    Vec3 operator-(const Vec3& value) const { return {x - value.x, y - value.y, z - value.z}; }
    Vec3 operator*(const Vec3& value) const { return {x * value.x, y * value.y, z * value.z}; }
    Vec3 operator/(const Vec3& value) const { return {x / value.x, y / value.y, z / value.z}; }
    Vec3 operator*(double value) const { return {x * value, y * value, z * value}; }
    Vec3 operator/(double value) const { return {x / value, y / value, z / value}; }

    bool operator==(const Vec3& value) const { return x == value.x && y == value.y && z == value.z; }
    bool operator!=(const Vec3& value) const { return !(*this == value); }

    double Length() const { return std::sqrt(x * x + y * y + z * z); }
    double DistanceTo(const Vec3& value) const { return (*this - value).Length(); }
};

using MAT4X4 = struct _MAT4X4
{
    double c[4][4]{};
};

class Transform
{
public:
    double Matrix[4][4]{};
    MAT4X4 viewMatrix1{};
    double screenWidth2 = GetSystemMetrics(SM_CXSCREEN);
    double screenHeight2 = GetSystemMetrics(SM_CYSCREEN);

    bool WorldToScreen(const Vec3& position, Vec3& screenPosition) const
    {
        const double cameraZ = Matrix[0][3] * position.x + Matrix[1][3] * position.y +
            Matrix[2][3] * position.z + Matrix[3][3];
        if (cameraZ < 0.01)
            return false;

        const double centerX = screenWidth2 / 2.0;
        const double centerY = screenHeight2 / 2.0;
        const double ratio = 1.0 / cameraZ;
        screenPosition.x = centerX + (Matrix[0][0] * position.x + Matrix[1][0] * position.y +
            Matrix[2][0] * position.z + Matrix[3][0]) * ratio * centerX;
        screenPosition.y = centerY - (Matrix[0][1] * position.x + Matrix[1][1] * position.y +
            Matrix[2][1] * (position.z + 120.0) + Matrix[3][1]) * ratio * centerY;
        screenPosition.z = centerY - (Matrix[0][1] * position.x + Matrix[1][1] * position.y +
            Matrix[2][1] * (position.z - 120.0) + Matrix[3][1]) * ratio * centerY;
        return true;
    }

    bool bone2s(const Vec3& position, Vec3* screenPosition) const
    {
        if (screenPosition == nullptr)
            return false;

        const double viewW = viewMatrix1.c[0][3] * position.x + viewMatrix1.c[1][3] * position.y +
            viewMatrix1.c[2][3] * position.z + viewMatrix1.c[3][3];
        if (viewW < 0.01)
            return false;

        const double reciprocalW = 1.0 / viewW;
        screenPosition->x = screenWidth2 / 2.0 + (viewMatrix1.c[0][0] * position.x +
            viewMatrix1.c[1][0] * position.y + viewMatrix1.c[2][0] * position.z +
            viewMatrix1.c[3][0]) * reciprocalW * screenWidth2 / 2.0;
        screenPosition->y = screenHeight2 / 2.0 - (viewMatrix1.c[0][1] * position.x +
            viewMatrix1.c[1][1] * position.y + viewMatrix1.c[2][1] * position.z +
            viewMatrix1.c[3][1]) * reciprocalW * screenHeight2 / 2.0;
        screenPosition->z = screenHeight2 / 2.0 - (viewMatrix1.c[0][1] * position.x +
            viewMatrix1.c[1][1] * position.y + viewMatrix1.c[2][1] * (position.z - 120.0) +
            viewMatrix1.c[3][1]) * reciprocalW * screenHeight2 / 2.0;
        return true;
    }
};

// SDK: Struct.cpp, FVector. X/Y/Z are doubles at +0x00/+0x08/+0x10.
struct FVector
{
    double x{}, y{}, z{};

    FVector() = default;
    FVector(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    double Dot(const FVector& value) const { return x * value.x + y * value.y + z * value.z; }

    double Distance(const FVector& value) const
    {
        const double dx = x - value.x;
        const double dy = y - value.y;
        const double dz = z - value.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz) * 0.03048;
    }

    FVector operator+(const FVector& value) const { return {x + value.x, y + value.y, z + value.z}; }
    FVector operator-(const FVector& value) const { return {x - value.x, y - value.y, z - value.z}; }
    FVector operator*(double value) const { return {x * value, y * value, z * value}; }

    double Magnitude() const { return std::sqrt(x * x + y * y + z * z); }
    double Length() const { return Magnitude(); }

    FVector Normalize() const
    {
        const double length = Magnitude();
        if (length == 0.0)
            return {0.0, 0.0, 1.0};
        return {x / length, y / length, z / length};
    }

    FVector& operator+=(const FVector& value)
    {
        x += value.x;
        y += value.y;
        z += value.z;
        return *this;
    }
};

// SDK: Struct.cpp, FQuat. X/Y/Z/W are doubles; sizeof(FQuat) == 0x20.
struct FQuat
{
    double x{}, y{}, z{}, w{};
};

// SDK: Struct.cpp, FRotator. Pitch/Yaw/Roll are doubles at +0x00/+0x08/+0x10.
struct FRotator
{
    double pitch{}, Yaw{}, Roll{};
};

// SDK: Struct.cpp, FTransform. Explicit padding preserves the 0x20 and 0x40
// member offsets and the total native size of 0x60.
struct FTransform
{
    FQuat rot{};                         // 0x00
    FVector translation{};               // 0x20
    std::uint8_t pad[0x08]{};             // 0x38
    FVector scale{};                     // 0x40
    std::uint8_t pad1[0x08]{};            // 0x58

    D3DMATRIX ToMatrixWithScale() const
    {
        D3DMATRIX matrix{};
        matrix._41 = static_cast<float>(translation.x);
        matrix._42 = static_cast<float>(translation.y);
        matrix._43 = static_cast<float>(translation.z);

        const double x2 = rot.x + rot.x;
        const double y2 = rot.y + rot.y;
        const double z2 = rot.z + rot.z;
        const double xx2 = rot.x * x2;
        const double yy2 = rot.y * y2;
        const double zz2 = rot.z * z2;
        matrix._11 = static_cast<float>((1.0 - (yy2 + zz2)) * scale.x);
        matrix._22 = static_cast<float>((1.0 - (xx2 + zz2)) * scale.y);
        matrix._33 = static_cast<float>((1.0 - (xx2 + yy2)) * scale.z);

        const double yz2 = rot.y * z2;
        const double wx2 = rot.w * x2;
        matrix._32 = static_cast<float>((yz2 - wx2) * scale.z);
        matrix._23 = static_cast<float>((yz2 + wx2) * scale.y);

        const double xy2 = rot.x * y2;
        const double wz2 = rot.w * z2;
        matrix._21 = static_cast<float>((xy2 - wz2) * scale.y);
        matrix._12 = static_cast<float>((xy2 + wz2) * scale.x);

        const double xz2 = rot.x * z2;
        const double wy2 = rot.w * y2;
        matrix._31 = static_cast<float>((xz2 + wy2) * scale.z);
        matrix._13 = static_cast<float>((xz2 - wy2) * scale.x);
        matrix._14 = 0.0f;
        matrix._24 = 0.0f;
        matrix._34 = 0.0f;
        matrix._44 = 1.0f;
        return matrix;
    }
};

static_assert(sizeof(FVector) == 0x18);
static_assert(sizeof(FQuat) == 0x20);
static_assert(sizeof(FRotator) == 0x18);
static_assert(sizeof(FTransform) == 0x60);
static_assert(offsetof(FVector, x) == 0x00);
static_assert(offsetof(FVector, y) == 0x08);
static_assert(offsetof(FVector, z) == 0x10);
static_assert(offsetof(FQuat, x) == 0x00);
static_assert(offsetof(FQuat, y) == 0x08);
static_assert(offsetof(FQuat, z) == 0x10);
static_assert(offsetof(FQuat, w) == 0x18);
static_assert(offsetof(FRotator, pitch) == 0x00);
static_assert(offsetof(FRotator, Yaw) == 0x08);
static_assert(offsetof(FRotator, Roll) == 0x10);
static_assert(offsetof(FTransform, translation) == 0x20);
static_assert(offsetof(FTransform, scale) == 0x40);

// SDK: Struct.cpp, FVector2D. X/Y are doubles at +0x00/+0x08.
struct FVector2D
{
    double x{}, y{};
};

static_assert(sizeof(FVector2D) == 0x10);
static_assert(offsetof(FVector2D, x) == 0x00);
static_assert(offsetof(FVector2D, y) == 0x08);

inline D3DMATRIX MatrixMultiplication(const D3DMATRIX& left, const D3DMATRIX& right)
{
    D3DMATRIX out{};
    out._11 = left._11 * right._11 + left._12 * right._21 + left._13 * right._31 + left._14 * right._41;
    out._12 = left._11 * right._12 + left._12 * right._22 + left._13 * right._32 + left._14 * right._42;
    out._13 = left._11 * right._13 + left._12 * right._23 + left._13 * right._33 + left._14 * right._43;
    out._14 = left._11 * right._14 + left._12 * right._24 + left._13 * right._34 + left._14 * right._44;
    out._21 = left._21 * right._11 + left._22 * right._21 + left._23 * right._31 + left._24 * right._41;
    out._22 = left._21 * right._12 + left._22 * right._22 + left._23 * right._32 + left._24 * right._42;
    out._23 = left._21 * right._13 + left._22 * right._23 + left._23 * right._33 + left._24 * right._43;
    out._24 = left._21 * right._14 + left._22 * right._24 + left._23 * right._34 + left._24 * right._44;
    out._31 = left._31 * right._11 + left._32 * right._21 + left._33 * right._31 + left._34 * right._41;
    out._32 = left._31 * right._12 + left._32 * right._22 + left._33 * right._32 + left._34 * right._42;
    out._33 = left._31 * right._13 + left._32 * right._23 + left._33 * right._33 + left._34 * right._43;
    out._34 = left._31 * right._14 + left._32 * right._24 + left._33 * right._34 + left._34 * right._44;
    out._41 = left._41 * right._11 + left._42 * right._21 + left._43 * right._31 + left._44 * right._41;
    out._42 = left._41 * right._12 + left._42 * right._22 + left._43 * right._32 + left._44 * right._42;
    out._43 = left._41 * right._13 + left._42 * right._23 + left._43 * right._33 + left._44 * right._43;
    out._44 = left._41 * right._14 + left._42 * right._24 + left._43 * right._34 + left._44 * right._44;
    return out;
}

inline MAT4X4 MultiplyMatrices(const MAT4X4& left, const MAT4X4& right)
{
    MAT4X4 result{};
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            for (int inner = 0; inner < 4; ++inner)
                result.c[row][column] += left.c[row][inner] * right.c[inner][column];
    return result;
}

inline MAT4X4 InverseRotationMatrix(const MAT4X4& matrix)
{
    MAT4X4 inverse{};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            inverse.c[row][column] = matrix.c[column][row];
    inverse.c[3][3] = 1.0;
    return inverse;
}

inline MAT4X4 Matrix2(FVector rotation, FVector origin)
{
    const double pitch = rotation.x * M_PI / 180.0;
    const double yaw = rotation.y * M_PI / 180.0;
    const double roll = rotation.z * M_PI / 180.0;
    const double SP = std::sin(pitch), CP = std::cos(pitch);
    const double SY = std::sin(yaw), CY = std::cos(yaw);
    const double SR = std::sin(roll), CR = std::cos(roll);

    MAT4X4 yawMatrix{};
    yawMatrix.c[0][0] = CY; yawMatrix.c[0][1] = SY;
    yawMatrix.c[1][0] = -SY; yawMatrix.c[1][1] = CY;
    yawMatrix.c[2][2] = 1.0; yawMatrix.c[3][3] = 1.0;

    MAT4X4 pitchMatrix{};
    pitchMatrix.c[0][0] = CP; pitchMatrix.c[0][2] = -SP;
    pitchMatrix.c[1][1] = 1.0;
    pitchMatrix.c[2][0] = SP; pitchMatrix.c[2][2] = CP;
    pitchMatrix.c[3][3] = 1.0;

    MAT4X4 rollMatrix{};
    rollMatrix.c[0][0] = 1.0;
    rollMatrix.c[1][1] = CR; rollMatrix.c[1][2] = SR;
    rollMatrix.c[2][1] = -SR; rollMatrix.c[2][2] = CR;
    rollMatrix.c[3][3] = 1.0;

    MAT4X4 translationMatrix{};
    translationMatrix.c[0][0] = 1.0;
    translationMatrix.c[1][1] = 1.0;
    translationMatrix.c[2][2] = 1.0;
    translationMatrix.c[3][0] = origin.x;
    translationMatrix.c[3][1] = origin.y;
    translationMatrix.c[3][2] = origin.z;
    translationMatrix.c[3][3] = 1.0;

    return MultiplyMatrices(MultiplyMatrices(MultiplyMatrices(yawMatrix, pitchMatrix), rollMatrix), translationMatrix);
}

inline D3DMATRIX Matrix(FVector rotation, FVector origin)
{
    D3DMATRIX matrix{};
    const float pitch = static_cast<float>(rotation.x * M_PI / 180.0);
    const float yaw = static_cast<float>(rotation.y * M_PI / 180.0);
    const float roll = static_cast<float>(rotation.z * M_PI / 180.0);
    const float SP = static_cast<float>(std::sin(pitch));
    const float CP = static_cast<float>(std::cos(pitch));
    const float SY = static_cast<float>(std::sin(yaw));
    const float CY = static_cast<float>(std::cos(yaw));
    const float SR = static_cast<float>(std::sin(roll));
    const float CR = static_cast<float>(std::cos(roll));

    matrix.m[0][0] = CP * CY; matrix.m[0][1] = CP * SY; matrix.m[0][2] = SP;
    matrix.m[1][0] = SR * SP * CY - CR * SY;
    matrix.m[1][1] = SR * SP * SY + CR * CY;
    matrix.m[1][2] = -SR * CP;
    matrix.m[2][0] = -(CR * SP * CY + SR * SY);
    matrix.m[2][1] = CY * SR - CR * SP * SY;
    matrix.m[2][2] = CR * CP;
    matrix.m[3][0] = static_cast<float>(origin.x);
    matrix.m[3][1] = static_cast<float>(origin.y);
    matrix.m[3][2] = static_cast<float>(origin.z);
    matrix.m[3][3] = 1.0f;
    return matrix;
}

struct BoneConnection
{
    int fromId{};
    int toId{};
};

// These are only drawing IDs.  The native bone-array layout is unresolved;
// the IDs must not be used until runtime validation establishes that layout.
inline constexpr BoneConnection boneConnections[] = {
    {7, 8}, {8, 9}, {9, 10}, {10, 11}, {8, 32}, {32, 33}, {33, 34},
    {8, 4}, {4, 1}, {1, 70}, {70, 71}, {1, 66}, {66, 67}
};

// SDK: Struct.cpp, FMinimalViewInfo.  Only the named fields below are used;
// the remainder is opaque padding to preserve the native size 0x930.
struct FMinimalViewInfo
{
    std::uint8_t Pad_0000[0x10]{};
    FVector Location{};                  // 0x10
    std::uint8_t Pad_0028[0x08]{};
    FRotator Rotation{};                 // 0x30
    std::uint8_t Pad_0048[0x10]{};
    float FOV{};                         // 0x58
    std::uint8_t Pad_005C[0x8D4]{};
};

// SDK: Struct.cpp, FTViewTarget.  APlayerCameraManager::ViewTarget embeds it.
struct FTViewTarget
{
    std::uint64_t Target{};              // 0x00
    std::uint8_t Pad_0008[0x08]{};
    FMinimalViewInfo POV{};              // 0x10
    std::uint64_t PlayerState{};         // 0x940
    std::uint8_t Pad_0948[0x08]{};
};

// SDK: Struct.cpp, FCameraCacheEntry.
struct FCameraCacheEntry
{
    float Timestamp{};                   // 0x00
    std::uint8_t Pad_0004[0x0C]{};
    FMinimalViewInfo POV{};              // 0x10
};

static_assert(sizeof(FMinimalViewInfo) == 0x930);
static_assert(sizeof(FTViewTarget) == 0x950);
static_assert(sizeof(FCameraCacheEntry) == 0x940);
static_assert(offsetof(FMinimalViewInfo, Location) == 0x10);
static_assert(offsetof(FMinimalViewInfo, Rotation) == 0x30);
static_assert(offsetof(FMinimalViewInfo, FOV) == 0x58);
static_assert(offsetof(FTViewTarget, POV) == 0x10);
static_assert(offsetof(FCameraCacheEntry, POV) == 0x10);
