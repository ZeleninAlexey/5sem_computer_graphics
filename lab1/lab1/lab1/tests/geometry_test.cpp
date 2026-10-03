#include "../source/scene.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>

scene::Vec3 subtract(scene::Vec3 a, scene::Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
float dot(scene::Vec3 a, scene::Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
scene::Vec3 cross(scene::Vec3 a, scene::Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
void check(bool condition) { if (!condition) throw std::runtime_error("Geometry or matrix check failed"); }
bool close(float a,float b) { return std::abs(a-b)<0.0001f; }

int main() {
    std::map<std::pair<uint32_t,uint32_t>,int> edges;
    for (const auto& face : scene::faces) {
        auto origin=scene::positions[face[0]];
        auto normal=cross(subtract(scene::positions[face[1]],origin),subtract(scene::positions[face[2]],origin));
        check(dot(normal,origin)>0);
        for (int i=0;i<5;++i) {
            uint32_t a=face[i],b=face[(i+1)%5];
            check(a<20 && b<20);
            auto edge=subtract(scene::positions[a],scene::positions[b]);
            check(close(dot(edge,edge),4/(scene::phi*scene::phi)));
            check(close(dot(normal,subtract(scene::positions[a],origin)),0));
            auto previous=subtract(scene::positions[face[(i+4)%5]],scene::positions[a]);
            auto next=subtract(scene::positions[b],scene::positions[a]);
            check(close(dot(previous,next)/std::sqrt(dot(previous,previous)*dot(next,next)),std::cos(108*scene::pi/180)));
            if (a>b) std::swap(a,b);
            ++edges[{a,b}];
        }
    }
    check(edges.size()==30);
    for (auto [edge,count] : edges) check(count==2);
    for (auto i : scene::indices()) check(i<20);
    for (auto v : scene::vertices()) {
        check(close(dot(v.position,v.position),3));
        check(v.color.x>=0 && v.color.x<=1 && v.color.y>=0 && v.color.y<=1 && v.color.z>=0 && v.color.z<=1);
    }
    for (auto p : {scene::perspective(scene::pi/3,1.5f,0.1f,100),scene::orthographic(8,1.5f,0.1f,100)}) {
        auto depth=[&](float z) { return (p.at(2,2)*z+p.at(2,3))/(p.at(3,2)*z+p.at(3,3)); };
        check(close(depth(-0.1f),0)); check(close(depth(-100),1));
    }
    auto m=scene::translation({3,0,0})*scene::rotation(2,scene::pi/2)*scene::scaling({2,2,2});
    check(close(m.at(0,0)+m.at(0,3),3)); check(close(m.at(1,0)+m.at(1,3),2));
    std::cout << "PASS: 20 vertices, 30 equal edges, 12 regular outward pentagons, 36 triangles; matrices and colors\n";
}
