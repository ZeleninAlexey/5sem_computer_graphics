#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace scene {

constexpr float pi = 3.14159265358979323846f;

struct Vec3 { float x, y, z; };

struct Mat4 {
    std::array<float, 16> data{};
    float& at(int row, int column) { return data[column * 4 + row]; }
    float at(int row, int column) const { return data[column * 4 + row]; }
};

inline Mat4 identity() {
    Mat4 result;
    for (int i = 0; i < 4; ++i) result.at(i, i) = 1.0f;
    return result;
}

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 result;
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            for (int k = 0; k < 4; ++k)
                result.at(row, column) += a.at(row, k) * b.at(k, column);
    return result;
}

inline Mat4 translation(Vec3 p) {
    Mat4 result = identity();
    result.at(0, 3) = p.x;
    result.at(1, 3) = p.y;
    result.at(2, 3) = p.z;
    return result;
}

inline Mat4 scaling(Vec3 s) {
    Mat4 result = identity();
    result.at(0, 0) = s.x;
    result.at(1, 1) = s.y;
    result.at(2, 2) = s.z;
    return result;
}

inline Mat4 rotation(int axis, float angle) {
    Mat4 result = identity();
    int a = (axis + 1) % 3;
    int b = (axis + 2) % 3;
    result.at(a, a) = result.at(b, b) = std::cos(angle);
    result.at(a, b) = -std::sin(angle);
    result.at(b, a) = std::sin(angle);
    return result;
}

inline Mat4 perspective(float fov, float aspect, float nearPlane, float farPlane) {
    Mat4 result;
    float s = 1.0f / std::tan(fov * 0.5f);
    result.at(0, 0) = s / aspect;
    result.at(1, 1) = -s;
    result.at(2, 2) = farPlane / (nearPlane - farPlane);
    result.at(2, 3) = farPlane * nearPlane / (nearPlane - farPlane);
    result.at(3, 2) = -1.0f;
    return result;
}

inline Mat4 orthographic(float height, float aspect, float nearPlane, float farPlane) {
    Mat4 result = identity();
    result.at(0, 0) = 2.0f / (height * aspect);
    result.at(1, 1) = -2.0f / height;
    result.at(2, 2) = 1.0f / (nearPlane - farPlane);
    result.at(2, 3) = nearPlane / (nearPlane - farPlane);
    return result;
}

struct Vertex { Vec3 position; Vec3 color; };

constexpr float phi = 1.6180339887498948482f;
constexpr float invPhi = 1.0f / phi;
constexpr std::array<Vec3, 20> positions{{
    {-1,-1,-1}, {-1,-1,1}, {-1,1,-1}, {-1,1,1},
    {1,-1,-1}, {1,-1,1}, {1,1,-1}, {1,1,1},
    {0,-invPhi,-phi}, {0,-invPhi,phi}, {0,invPhi,-phi}, {0,invPhi,phi},
    {-invPhi,-phi,0}, {-invPhi,phi,0}, {invPhi,-phi,0}, {invPhi,phi,0},
    {-phi,0,-invPhi}, {-phi,0,invPhi}, {phi,0,-invPhi}, {phi,0,invPhi}
}};

constexpr std::array<std::array<uint32_t, 5>, 12> faces{{
    {17,16,0,12,1}, {10,8,0,16,2}, {14,12,0,8,4},
    {3,17,1,9,11}, {5,9,1,12,14}, {3,13,2,16,17},
    {6,10,2,13,15}, {15,13,3,11,7}, {5,14,4,18,19},
    {6,18,4,8,10}, {11,9,5,19,7}, {19,18,6,15,7}
}};

inline std::array<Vertex, 20> vertices() {
    std::array<Vertex, 20> result{};
    for (size_t i = 0; i < positions.size(); ++i) {
        Vec3 p = positions[i];
        result[i] = {p, {(p.x / phi + 1) * 0.5f,
                         (p.y / phi + 1) * 0.5f,
                         (p.z / phi + 1) * 0.5f}};
    }
    return result;
}

inline std::array<uint32_t, 108> indices() {
    std::array<uint32_t, 108> result{};
    size_t index = 0;
    for (const auto& face : faces)
        for (int i = 1; i < 4; ++i) {
            result[index++] = face[0];
            result[index++] = face[i];
            result[index++] = face[i + 1];
        }
    return result;
}

inline Vec3 trajectory(float t, float radius, float height, float frequency) {
    return {radius * std::cos(t), height * std::sin(frequency * t),
            radius * 0.5f * std::sin(2.0f * t)};
}

}
