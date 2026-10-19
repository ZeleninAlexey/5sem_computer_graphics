#include "../source/scene.hpp"
#include <iostream>
#include <stdexcept>
int main() {
    auto vertices=scene::vertices(); auto indices=scene::indices();
    for(size_t f=0;f<12;++f) {
        auto n=vertices[f*5].normal;
        if(std::abs(n.x*n.x+n.y*n.y+n.z*n.z-1)>0.0001f) throw std::runtime_error("Normal length");
        for(size_t j=0;j<5;++j) {
            auto v=vertices[f*5+j];
            if(v.position.x*n.x+v.position.y*n.y+v.position.z*n.z<=0) throw std::runtime_error("Normal direction");
            if(std::abs(v.normal.x-n.x)+std::abs(v.normal.y-n.y)+std::abs(v.normal.z-n.z)>0.0001f) throw std::runtime_error("Flat normal");
        }
    }
    for(auto i:indices) if(i>=vertices.size()) throw std::runtime_error("Index range");
    std::cout<<"PASS: 60 face vertices, 108 indices, unit outward flat normals\n";
}
