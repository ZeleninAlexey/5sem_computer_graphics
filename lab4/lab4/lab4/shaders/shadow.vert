#version 450
layout(location=0) in vec3 position;
layout(std140,set=0,binding=0) uniform Scene { mat4 vp; vec4 camera; vec4 ambient; vec4 direction; vec4 directional; vec4 counts; mat4 lightVP; } scene;
layout(std140,set=1,binding=0) uniform Model { mat4 model; mat4 normalMatrix; vec4 albedo; vec4 specular; } object;
void main() { gl_Position=scene.lightVP*object.model*vec4(position,1); }
