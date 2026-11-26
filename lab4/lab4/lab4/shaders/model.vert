#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=2) out vec2 texcoord;
layout(location=0) out vec3 worldPosition;
layout(location=1) out vec3 worldNormal;
layout(std140,set=0,binding=0) uniform Scene { mat4 vp; vec4 camera; vec4 ambient; vec4 direction; vec4 directional; vec4 counts; mat4 lightVP; } scene;
layout(std140,set=1,binding=0) uniform Model { mat4 model; mat4 normalMatrix; vec4 albedo; vec4 specular; } object;
void main() {
    texcoord=uv;
    vec4 world=object.model*vec4(position,1);
    worldPosition=world.xyz;
    worldNormal=mat3(object.normalMatrix)*normal;
    gl_Position=scene.vp*world;
}
