#version 450
layout(location=0) in vec3 worldPosition;
layout(location=1) in vec3 worldNormal;
layout(location=0) out vec4 outputColor;
layout(std140,set=0,binding=0) uniform Scene { mat4 vp; vec4 camera; vec4 ambient; vec4 direction; vec4 directional; vec4 counts; } scene;
layout(std140,set=1,binding=0) uniform Model { mat4 model; mat4 normalMatrix; vec4 albedo; vec4 specular; } object;
struct Light { vec4 position; vec4 color; vec4 direction; vec4 angles; };
layout(std430,set=0,binding=1) readonly buffer Points { Light lights[]; } points;
layout(std430,set=0,binding=2) readonly buffer Spots { Light lights[]; } spots;
vec3 unitVector(vec3 v) { return v*inversesqrt(max(dot(v,v),0.000001)); }
vec3 illuminate(vec3 L,vec3 radiance,vec3 N,vec3 V) {
    float diffuse=max(dot(N,L),0);
    vec3 H=unitVector(L+V);
    float specular=diffuse>0?pow(max(dot(N,H),0),object.specular.a):0;
    return radiance*(object.albedo.rgb*diffuse+object.specular.rgb*specular);
}
void main() {
    vec3 N=unitVector(worldNormal);
    vec3 V=unitVector(scene.camera.xyz-worldPosition);
    vec3 color=scene.ambient.rgb*object.albedo.rgb;
    color+=illuminate(unitVector(-scene.direction.xyz),scene.directional.rgb*scene.directional.a,N,V);
    for(int i=0;i<int(scene.counts.x);++i) {
        Light light=points.lights[i];
        vec3 delta=light.position.xyz-worldPosition;
        color+=illuminate(unitVector(delta),light.color.rgb*light.color.a/max(dot(delta,delta),0.01),N,V);
    }
    for(int i=0;i<int(scene.counts.y);++i) {
        Light light=spots.lights[i];
        vec3 delta=light.position.xyz-worldPosition;
        vec3 L=unitVector(delta);
        float inner=cos(radians(light.angles.x));
        float outer=cos(radians(light.angles.y));
        float theta=dot(-L,unitVector(light.direction.xyz));
        float cone=inner>outer?smoothstep(outer,inner,theta):step(outer,theta);
        color+=illuminate(L,light.color.rgb*light.color.a*cone/max(dot(delta,delta),0.01),N,V);
    }
    outputColor=vec4(color,1);
}
