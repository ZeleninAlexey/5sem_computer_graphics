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

inline Mat4 lookAt(Vec3 eye, Vec3 target) {
    auto normalize=[](Vec3 v) { float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return Vec3{v.x/l,v.y/l,v.z/l}; };
    auto cross=[](Vec3 a,Vec3 b) {return Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    Vec3 f=normalize({target.x-eye.x,target.y-eye.y,target.z-eye.z});
    Vec3 up=std::abs(f.y)>0.99f?Vec3{0,0,1}:Vec3{0,1,0};
    Vec3 r=normalize(cross(f,up)),u=cross(r,f);Mat4 m=identity();
    m.at(0,0)=r.x;m.at(0,1)=r.y;m.at(0,2)=r.z;
    m.at(1,0)=u.x;m.at(1,1)=u.y;m.at(1,2)=u.z;
    m.at(2,0)=-f.x;m.at(2,1)=-f.y;m.at(2,2)=-f.z;
    return m*translation({-eye.x,-eye.y,-eye.z});
}

struct Vertex { Vec3 position; Vec3 normal; float uv[2]; };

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

inline std::array<Vertex, 60> vertices() {
    std::array<Vertex, 60> result{};
    for (size_t f = 0; f < faces.size(); ++f) {
        Vec3 a=positions[faces[f][0]], b=positions[faces[f][1]], c=positions[faces[f][2]];
        Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z}, v{c.x-a.x,c.y-a.y,c.z-a.z};
        Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        float length=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
        n={n.x/length,n.y/length,n.z/length};
        for (size_t j=0;j<5;++j) result[f*5+j]={positions[faces[f][j]],n,{0.5f+0.48f*std::cos(2*pi*j/5),0.5f+0.48f*std::sin(2*pi*j/5)}};
    }
    return result;
}

inline std::array<uint32_t, 108> indices() {
    std::array<uint32_t,108> result{};
    size_t index=0;
    for(uint32_t f=0;f<12;++f)
        for(uint32_t j=1;j<4;++j) {
            result[index++]=f*5; result[index++]=f*5+j; result[index++]=f*5+j+1;
        }
    return result;
}

inline Vec3 trajectory(float t, float radius, float height, float frequency) {
    return {radius * std::cos(t), height * std::sin(frequency * t),
            radius * 0.5f * std::sin(2.0f * t)};
}

}
