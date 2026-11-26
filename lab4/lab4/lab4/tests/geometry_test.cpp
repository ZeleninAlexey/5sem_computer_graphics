#include "../source/scene.hpp"
#include <stdexcept>
#include <iostream>
int main() {
    auto vertices=scene::vertices(); auto indices=scene::indices();
    for(auto v:vertices) {
        if(std::abs(v.normal.x*v.normal.x+v.normal.y*v.normal.y+v.normal.z*v.normal.z-1)>0.0001f)throw std::runtime_error("Normal");
        if(v.uv[0]<0||v.uv[0]>1||v.uv[1]<0||v.uv[1]>1)throw std::runtime_error("UV");
    }
    for(auto i:indices)if(i>=vertices.size())throw std::runtime_error("Index");
    std::cout<<"PASS: UV range, normals, indices\n";
}
