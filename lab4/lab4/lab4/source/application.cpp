#include "application.hpp"
#include "scene.hpp"
#include "resources.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <stdexcept>

namespace application {
namespace {
struct Buffer { VkBuffer handle{}; VmaAllocation allocation{}; void* memory{}; };
struct SceneUniforms { scene::Mat4 vp; float camera[4], ambient[4], direction[4], directional[4], counts[4]; scene::Mat4 lightVP; };
struct ModelUniforms { scene::Mat4 model, normal; float albedo[4], specular[4]; };
struct Light { float position[4]{3,3,3,1}; float color[4]{1,1,1,20}; float direction[4]{-1,-1,-1,0}; float angles[4]{15,25,0,0}; };
static_assert(sizeof(SceneUniforms)==208 && sizeof(ModelUniforms)==160 && sizeof(Light)==64);
std::vector<Light> points, spots;
Buffer modelBuffer, pointBuffer, spotBuffer;
size_t pointCapacity=0, spotCapacity=0;
float cameraPosition[3]{0,3,11}, cameraAngles[3]{-12,0,0};
float ambient[3]{0.08f,0.08f,0.08f}, lightDirection[3]{0.6f,-1,0.6f};
float directionalColor[3]{1,1,1}, directionalIntensity=1;
float specularColor[3]{1,1,1}, shininess=32;
Buffer vertexBuffer, indexBuffer, uniformBuffer;
VkDescriptorSetLayout setLayout{}, modelSetLayout{};
VkDescriptorPool descriptorPool{};
VkDescriptorSet descriptorSet{}, modelSet{};
VkDescriptorSet materials[3]{};
resources::Image textures[3],specularMaps[3],emissiveMaps[3];
VkDeviceSize modelStride;
int textureChoice[2]{0,1};
bool effect=true;
float elapsed=0;
struct Push { float time; int effect; };
VkPipelineLayout pipelineLayout{};
VkPipeline pipeline{},shadowPipeline{};
resources::Image shadow;
float shadowArea=20,depthBias=0.002f;
bool shadows=true,shadowInitialized=false;
scene::Mat4 lightVP;
scene::Vec3 position{0,0,0}, angles{20,25,0}, scale{1,1,1};
float tint[3]{1,1,1};
bool perspectiveProjection = true, playing = false;
float speed = 0.7f, radius = 2, height = 1, frequency = 2;
float fov = 55, orthoHeight = 8, cameraDistance = 11, phase = 0;
double lastTime = -1;

bool createBuffer(Buffer& buffer, VkDeviceSize size, VkBufferUsageFlags usage, const void* data) {
    auto& c = graphics::internal::context;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    VmaAllocationCreateInfo allocation{};
    allocation.usage = VMA_MEMORY_USAGE_AUTO;
    allocation.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo result{};
    if (vmaCreateBuffer(c.allocator, &info, &allocation, &buffer.handle, &buffer.allocation, &result) != VK_SUCCESS) return false;
    buffer.memory = result.pMappedData;
    if (data) {
        std::memcpy(buffer.memory, data, static_cast<size_t>(size));
        vmaFlushAllocation(c.allocator, buffer.allocation, 0, size);
    }
    return true;
}

bool deviceBuffer(Buffer& buffer,VkDeviceSize size,VkBufferUsageFlags usage,const void* data) {
    auto& c=graphics::internal::context;Buffer staging;
    if(!createBuffer(staging,size,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,data))return false;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};info.size=size;info.usage=usage|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo allocation{};allocation.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    allocation.requiredFlags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    resources::check(vmaCreateBuffer(c.allocator,&info,&allocation,&buffer.handle,&buffer.allocation,nullptr));
    auto cmd=resources::begin();VkBufferCopy copy{0,0,size};vkCmdCopyBuffer(cmd,staging.handle,buffer.handle,1,&copy);
    VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.buffer=buffer.handle;barrier.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,0,nullptr,1,&barrier,0,nullptr);
    resources::end(cmd);vmaDestroyBuffer(c.allocator,staging.handle,staging.allocation);return true;
}
void loadTexture(resources::Image& result,const char* path) {
    auto& c=graphics::internal::context;
    int width,height,channels;auto pixels=stbi_load(path,&width,&height,&channels,4);
    if(!pixels)throw std::runtime_error(std::string("Cannot load texture: ")+path);
    Buffer staging;bool ok=createBuffer(staging,VkDeviceSize(width)*height*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,pixels);
    stbi_image_free(pixels);if(!ok)throw std::runtime_error("Texture staging failed");
    result=resources::image(width,height,VK_FORMAT_R8G8B8A8_SRGB,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    auto cmd=resources::begin();
    resources::barrier(cmd,result.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={uint32_t(width),uint32_t(height),1};
    vkCmdCopyBufferToImage(cmd,staging.handle,result.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
    resources::barrier(cmd,result.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    resources::end(cmd);vmaDestroyBuffer(c.allocator,staging.handle,staging.allocation);
}
VkShaderModule shader(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return VK_NULL_HANDLE;
    auto length = file.tellg();
    if (length <= 0 || static_cast<size_t>(length) % 4) return VK_NULL_HANDLE;
    std::vector<uint32_t> code(static_cast<size_t>(length) / 4);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(code.data()), length)) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size() * 4;
    info.pCode = code.data();
    VkShaderModule result{};
    vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &result);
    return result;
}

bool createPipeline(bool depthOnly=false) {
    auto& c = graphics::internal::context;
    VkShaderModule vertex = shader(depthOnly?"shaders/shadow.vert.spv":"shaders/model.vert.spv"), fragment = depthOnly?VK_NULL_HANDLE:shader("shaders/model.frag.spv");
    if (!vertex || (!depthOnly && !fragment)) {
        if (vertex) vkDestroyShaderModule(c.device, vertex, nullptr);
        if (fragment) vkDestroyShaderModule(c.device, fragment, nullptr);
        std::cerr << "Cannot load shaders; run from lab1 directory\n";
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (auto& stage : stages) { stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stage.pName = "main"; }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vertex;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fragment;
    VkVertexInputBindingDescription binding{0, sizeof(scene::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[]{
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(scene::Vertex,position)},
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(scene::Vertex,normal)},
        {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(scene::Vertex,uv)}
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1; input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 3; input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.depthBiasEnable=depthOnly;
    raster.polygonMode = VK_POLYGON_MODE_FILL; raster.cullMode = VK_CULL_MODE_BACK_BIT;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE; depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState color{}; color.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1; blend.pAttachments = &color;
    VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = depthOnly?3:2; dynamic.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = depthOnly?1:2; info.pStages = stages; info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly; info.pViewportState = &viewport;
    info.pRasterizationState = &raster; info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth; info.pColorBlendState = &blend; info.pDynamicState = &dynamic;
    info.layout = pipelineLayout; info.renderPass = depthOnly?VK_NULL_HANDLE:c.render_pass;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};rendering.depthAttachmentFormat=VK_FORMAT_D32_SFLOAT;
    if(depthOnly) {info.pNext=&rendering;blend.attachmentCount=0;input.vertexAttributeDescriptionCount=1;}
    VkResult result = vkCreateGraphicsPipelines(c.device,VK_NULL_HANDLE,1,&info,nullptr,depthOnly?&shadowPipeline:&pipeline);
    vkDestroyShaderModule(c.device,vertex,nullptr); vkDestroyShaderModule(c.device,fragment,nullptr);
    return result == VK_SUCCESS;
}
}

bool initialize() {
    auto& c = graphics::internal::context;
    auto baseVertices=scene::vertices();auto baseIndices=scene::indices();
    std::vector<scene::Vertex> vertices(baseVertices.begin(),baseVertices.end());
    std::vector<uint32_t> indices(baseIndices.begin(),baseIndices.end());
    vertices.insert(vertices.end(),{{{-8,-2,-8},{0,1,0},{0,0}},{{-8,-2,8},{0,1,0},{0,8}},{{8,-2,8},{0,1,0},{8,8}},{{8,-2,-8},{0,1,0},{8,0}}});
    indices.insert(indices.end(),{60,61,62,60,62,63});
    if (!deviceBuffer(vertexBuffer,vertices.size()*sizeof(scene::Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,vertices.data()) ||
        !deviceBuffer(indexBuffer,indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,indices.data()) ||
        !createBuffer(uniformBuffer,sizeof(SceneUniforms),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,nullptr)) { shutdown(); return false; }
    VkDescriptorSetLayoutBinding bindings[4]{};
    for(uint32_t i=0;i<4;++i) {
        bindings[i].binding=i; bindings[i].descriptorCount=1;
        bindings[i].descriptorType=i==3?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:i==0?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].stageFlags=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount=4; layout.pBindings=bindings;
    if(vkCreateDescriptorSetLayout(c.device,&layout,nullptr,&setLayout)!=VK_SUCCESS) {shutdown();return false;}
    VkDescriptorSetLayoutBinding modelBindings[4]{};
    modelBindings[0]={0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    modelBindings[1]={1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    modelBindings[2]=modelBindings[1];modelBindings[2].binding=2;
    modelBindings[3]=modelBindings[1];modelBindings[3].binding=3;
    layout.bindingCount=4;layout.pBindings=modelBindings;
    if(vkCreateDescriptorSetLayout(c.device,&layout,nullptr,&modelSetLayout)!=VK_SUCCESS) {shutdown();return false;}
    VkDescriptorSetLayout layouts[]{setLayout,modelSetLayout};
    VkPushConstantRange pushRange{VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(Push)};
    VkPipelineLayoutCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipelineInfo.pushConstantRangeCount=1;pipelineInfo.pPushConstantRanges=&pushRange;
    pipelineInfo.setLayoutCount=2; pipelineInfo.pSetLayouts=layouts;
    if(vkCreatePipelineLayout(c.device,&pipelineInfo,nullptr,&pipelineLayout)!=VK_SUCCESS) {shutdown();return false;}
    VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,3},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,10}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=4;pool.poolSizeCount=4;pool.pPoolSizes=sizes;
    if(vkCreateDescriptorPool(c.device,&pool,nullptr,&descriptorPool)!=VK_SUCCESS) {shutdown();return false;}
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool=descriptorPool;VkDescriptorSetLayout allLayouts[]{setLayout,modelSetLayout,modelSetLayout,modelSetLayout};
    allocate.descriptorSetCount=4;allocate.pSetLayouts=allLayouts;
    VkDescriptorSet sets[4]{};
    if(vkAllocateDescriptorSets(c.device,&allocate,sets)!=VK_SUCCESS) {shutdown();return false;}
    descriptorSet=sets[0];modelSet=sets[1];
    for(int i=0;i<3;++i)materials[i]=sets[i+1];
    VkPhysicalDeviceProperties properties{};vkGetPhysicalDeviceProperties(c.physical_device,&properties);
    auto alignment=properties.limits.minUniformBufferOffsetAlignment;
    modelStride=(sizeof(ModelUniforms)+alignment-1)/alignment*alignment;
    loadTexture(textures[0],"textures/checker.png");loadTexture(textures[1],"textures/bricks.png");loadTexture(textures[2],"textures/wood.png");
    for(int i=0;i<3;++i) {
        loadTexture(specularMaps[i],i==0?"textures/checker_specular.png":"textures/black.png");
        loadTexture(emissiveMaps[i],i==0?"textures/checker_emissive.png":"textures/black.png");
    }
    if(!createBuffer(modelBuffer,modelStride*2,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,nullptr)) {shutdown();return false;}
    shadow=resources::image(1024,1024,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,true);
    VkDescriptorImageInfo shadowInfo{shadow.sampler,shadow.view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet shadowWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};shadowWrite.dstSet=descriptorSet;shadowWrite.dstBinding=3;
    shadowWrite.descriptorCount=1;shadowWrite.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;shadowWrite.pImageInfo=&shadowInfo;
    vkUpdateDescriptorSets(c.device,1,&shadowWrite,0,nullptr);
    if(!createPipeline(true)) {shutdown();return false;}
    if (!createPipeline()) { shutdown(); return false; }
    return true;
}

void shutdown() {
    auto& c = graphics::internal::context;
    vkDeviceWaitIdle(c.device);
    resources::destroy(shadow);
    vkDestroyPipeline(c.device,shadowPipeline,nullptr);
    for(auto& texture:textures)resources::destroy(texture);
    for(auto& texture:specularMaps)resources::destroy(texture);
    for(auto& texture:emissiveMaps)resources::destroy(texture);
    vkDestroyCommandPool(c.device,resources::pool,nullptr);
    vkDestroyPipeline(c.device,pipeline,nullptr);
    vkDestroyPipelineLayout(c.device,pipelineLayout,nullptr);
    vkDestroyDescriptorPool(c.device,descriptorPool,nullptr);
    vkDestroyDescriptorSetLayout(c.device,setLayout,nullptr);
    vkDestroyDescriptorSetLayout(c.device,modelSetLayout,nullptr);
    for (Buffer* buffer : {&vertexBuffer,&indexBuffer,&uniformBuffer,&modelBuffer,&pointBuffer,&spotBuffer})
        if (buffer->handle) vmaDestroyBuffer(c.allocator,buffer->handle,buffer->allocation);
}

void update(double time) {
    elapsed=static_cast<float>(time);
    double dt = lastTime < 0 ? 0 : time - lastTime; lastTime = time;
    if (playing) phase += static_cast<float>(std::min(dt, 0.1)) * speed;
    ImGui::SetNextWindowPos(ImVec2(15,15),ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460,650),ImGuiCond_FirstUseEver);
    ImGui::Begin("Lab 4 - Shadow mapping");
    ImGui::TextUnformatted("Dodecahedron: 20 vertices, 12 faces");
    ImGui::Checkbox("Perspective projection",&perspectiveProjection);
    if (perspectiveProjection) ImGui::SliderFloat("Field of view",&fov,25,100);
    else ImGui::SliderFloat("View height",&orthoHeight,3,20);
    
    ImGui::Checkbox("Shadows",&shadows);
    ImGui::SliderFloat("Shadow area",&shadowArea,6,40);
    ImGui::SliderFloat("Depth bias",&depthBias,0,0.02f,"%.5f");
    const char* names[]{"Checker","Bricks","Wood"};
    ImGui::Combo("Object texture",&textureChoice[0],names,3);
    ImGui::Combo("Floor texture",&textureChoice[1],names,3);
    ImGui::Checkbox("Animated sampling",&effect);
    ImGui::SeparatorText("Transform");
    ImGui::SliderFloat3("Position",&position.x,-4,4);
    ImGui::SliderFloat3("Rotation",&angles.x,-180,180);
    ImGui::SliderFloat3("Scale",&scale.x,0.1f,2);
    ImGui::ColorEdit3("Albedo",tint);
    ImGui::ColorEdit3("Specular color",specularColor);
    ImGui::SliderFloat("Shininess",&shininess,1,256);
    ImGui::SeparatorText("Camera");
    ImGui::SliderFloat3("Camera position",cameraPosition,-20,20);
    ImGui::SliderFloat3("Camera rotation",cameraAngles,-180,180);
    ImGui::ColorEdit3("Ambient",ambient);
    ImGui::SliderFloat3("Light direction",lightDirection,-1,1);
    ImGui::ColorEdit3("Directional color",directionalColor);
    ImGui::SliderFloat("Directional intensity",&directionalIntensity,0,5);
    for(int type=0;type<2;++type) {
        auto& lights=type==0?points:spots;
        ImGui::PushID(type);
        ImGui::SeparatorText(type==0?"Point lights":"Spot lights");
        if(ImGui::Button("Add light")) lights.push_back(Light{});
        for(size_t i=0;i<lights.size();++i) {
            ImGui::PushID(static_cast<int>(i));
            auto& light=lights[i];
            ImGui::Text("Light %d",static_cast<int>(i+1));
            ImGui::SliderFloat3("Position",light.position,-10,10);
            ImGui::ColorEdit3("Color",light.color);
            ImGui::SliderFloat("Intensity",&light.color[3],0,100);
            if(type==1) {
                ImGui::SliderFloat3("Direction",light.direction,-1,1);
                ImGui::SliderFloat("Inner angle",&light.angles[0],0,89);
                ImGui::SliderFloat("Outer angle",&light.angles[1],light.angles[0],89);
                light.angles[1]=std::max(light.angles[0],light.angles[1]);
            }
            bool remove=ImGui::Button("Remove"); ImGui::PopID();
            if(remove) {lights.erase(lights.begin()+i);break;}
        }
        ImGui::PopID();
    }
    ImGui::SeparatorText("Animation");
    if (ImGui::Button(playing ? "Pause" : "Play")) playing = !playing;
    ImGui::SameLine(); if (ImGui::Button("Restart")) phase = 0;
    ImGui::SliderFloat("Speed",&speed,0,3);
    ImGui::SliderFloat("Radius",&radius,0,4);
    ImGui::SliderFloat("Height",&height,0,3);
    ImGui::SliderFloat("Vertical frequency",&frequency,1,5);
    if (ImGui::Button("Reset all")) {
        position={0,0,0}; angles={20,25,0}; scale={1,1,1}; tint[0]=tint[1]=tint[2]=1;
        phase=0; playing=false; speed=0.7f; radius=2; height=1; frequency=2;
        perspectiveProjection=true; fov=55; orthoHeight=8; cameraDistance=11;
        cameraPosition[0]=0;cameraPosition[1]=3;cameraPosition[2]=11;
        cameraAngles[0]=-12;cameraAngles[1]=cameraAngles[2]=0;
    }
    ImGui::Text("%.1f FPS",ImGui::GetIO().Framerate);
    ImGui::End();
}

void render(const graphics::internal::FrameData& fd) {
    auto& c = graphics::internal::context;
    float aspect = static_cast<float>(c.swapchain_extent.width) / c.swapchain_extent.height;
    auto projection = perspectiveProjection ? scene::perspective(fov*scene::pi/180,aspect,0.1f,100)
                                           : scene::orthographic(orthoHeight,aspect,0.1f,100);
    auto offset = scene::trajectory(phase,radius,height,frequency); offset.x -= radius;
    auto model = scene::translation({position.x+offset.x,position.y+offset.y,position.z+offset.z})
        * scene::rotation(2,angles.z*scene::pi/180+phase*0.3f)
        * scene::rotation(1,angles.y*scene::pi/180+phase)
        * scene::rotation(0,angles.x*scene::pi/180+phase*0.5f) * scene::scaling(scale);
    auto view=scene::rotation(0,-cameraAngles[0]*scene::pi/180)
        *scene::rotation(1,-cameraAngles[1]*scene::pi/180)
        *scene::rotation(2,-cameraAngles[2]*scene::pi/180)
        *scene::translation({-cameraPosition[0],-cameraPosition[1],-cameraPosition[2]});
    SceneUniforms uniforms{projection*view,
        {cameraPosition[0],cameraPosition[1],cameraPosition[2],1},
        {ambient[0],ambient[1],ambient[2],1},
        {lightDirection[0],lightDirection[1],lightDirection[2],0},
        {directionalColor[0],directionalColor[1],directionalColor[2],directionalIntensity},
        {static_cast<float>(points.size()),static_cast<float>(spots.size()),0,0}};
    float length=std::sqrt(lightDirection[0]*lightDirection[0]+lightDirection[1]*lightDirection[1]+lightDirection[2]*lightDirection[2]);
    scene::Vec3 sun=length>0.001f?scene::Vec3{-lightDirection[0]/length*15,-lightDirection[1]/length*15,-lightDirection[2]/length*15}:scene::Vec3{8,8,8};
    lightVP=scene::orthographic(shadowArea,1,0.1f,50)*scene::lookAt(sun,{0,0,0});
    uniforms.lightVP=lightVP;uniforms.counts[2]=shadows?1.0f:0.0f;
    auto normal=model;
    for(int j=0;j<3;++j) for(int i=0;i<3;++i) {
        float component=j==0?scale.x:j==1?scale.y:scale.z;
        normal.at(i,j)/=component*component;
    }
    ModelUniforms material{model,normal,{tint[0],tint[1],tint[2],1},
        {specularColor[0],specularColor[1],specularColor[2],shininess}};
    std::memcpy(uniformBuffer.memory,&uniforms,sizeof(uniforms));
    std::memcpy(modelBuffer.memory,&material,sizeof(material));
    ModelUniforms floor{scene::identity(),scene::identity(),{1,1,1,1},{0.2f,0.2f,0.2f,16}};
    std::memcpy(static_cast<char*>(modelBuffer.memory)+modelStride,&floor,sizeof(floor));
    vmaFlushAllocation(c.allocator,uniformBuffer.allocation,0,sizeof(uniforms));
    vmaFlushAllocation(c.allocator,modelBuffer.allocation,0,modelStride*2);
    for(int type=0;type<2;++type) {
        auto& lights=type==0?points:spots;
        auto& buffer=type==0?pointBuffer:spotBuffer;
        auto& capacity=type==0?pointCapacity:spotCapacity;
        size_t required=std::max(size_t(1),lights.size());
        if(capacity!=required) {
            if(buffer.handle) vmaDestroyBuffer(c.allocator,buffer.handle,buffer.allocation);
            buffer={};capacity=0;
            if(!createBuffer(buffer,required*sizeof(Light),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,nullptr))
                throw std::runtime_error("Cannot allocate light storage buffer");
            capacity=required;
        }
        if(!lights.empty()) std::memcpy(buffer.memory,lights.data(),lights.size()*sizeof(Light));
        vmaFlushAllocation(c.allocator,buffer.allocation,0,required*sizeof(Light));
    }
    VkDescriptorBufferInfo infos[]{{uniformBuffer.handle,0,sizeof(SceneUniforms)},
        {pointBuffer.handle,0,VK_WHOLE_SIZE},{spotBuffer.handle,0,VK_WHOLE_SIZE},
        {modelBuffer.handle,0,sizeof(ModelUniforms)}};
    VkWriteDescriptorSet writes[4]{};
    for(uint32_t i=0;i<4;++i) {
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet=i==3?modelSet:descriptorSet;writes[i].dstBinding=i==3?0:i;
        writes[i].descriptorCount=1;writes[i].pBufferInfo=&infos[i];
        writes[i].descriptorType=i==3?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC:i==0?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    vkUpdateDescriptorSets(c.device,3,writes,0,nullptr);
    for(int i=0;i<3;++i) {
        writes[3].dstSet=materials[i];
        VkDescriptorImageInfo image{textures[i].sampler,textures[i].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet textureWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        textureWrite.dstSet=materials[i];textureWrite.dstBinding=1;textureWrite.descriptorCount=1;
        textureWrite.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;textureWrite.pImageInfo=&image;
        vkUpdateDescriptorSets(c.device,1,&writes[3],0,nullptr);vkUpdateDescriptorSets(c.device,1,&textureWrite,0,nullptr);
        VkDescriptorImageInfo specular{specularMaps[i].sampler,specularMaps[i].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo emissive{emissiveMaps[i].sampler,emissiveMaps[i].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        textureWrite.dstBinding=2;textureWrite.pImageInfo=&specular;vkUpdateDescriptorSets(c.device,1,&textureWrite,0,nullptr);
        textureWrite.dstBinding=3;textureWrite.pImageInfo=&emissive;vkUpdateDescriptorSets(c.device,1,&textureWrite,0,nullptr);
    }
    VkCommandBuffer cmd = fd.command_buffer;
    vkResetCommandBuffer(cmd,0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cmd,&begin);
    resources::barrier(cmd,shadow.image,shadowInitialized?VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,shadowInitialized?VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,shadowInitialized?VK_ACCESS_SHADER_READ_BIT:0,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};attachment.imageView=shadow.view;
    attachment.imageLayout=VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;attachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;attachment.clearValue.depthStencil={1,0};
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};rendering.renderArea.extent={1024,1024};rendering.layerCount=1;rendering.pDepthAttachment=&attachment;
    vkCmdBeginRendering(cmd,&rendering);
    VkViewport shadowViewport{0,0,1024,1024,0,1};VkRect2D shadowScissor{{0,0},{1024,1024}};
    vkCmdSetViewport(cmd,0,1,&shadowViewport);vkCmdSetScissor(cmd,0,1,&shadowScissor);vkCmdSetDepthBias(cmd,depthBias*1000,0,1.5f);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowPipeline);
    VkDeviceSize shadowOffset=0;vkCmdBindVertexBuffers(cmd,0,1,&vertexBuffer.handle,&shadowOffset);vkCmdBindIndexBuffer(cmd,indexBuffer.handle,0,VK_INDEX_TYPE_UINT32);
    for(uint32_t i=0;i<2;++i) {
        VkDescriptorSet sets[]{descriptorSet,materials[textureChoice[i]]};uint32_t offset=uint32_t(modelStride*i);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,0,2,sets,1,&offset);
        vkCmdDrawIndexed(cmd,i==0?108:6,1,i==0?0:108,0,0);
    }
    vkCmdEndRendering(cmd);
    resources::barrier(cmd,shadow.image,VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowInitialized=true;
    VkClearValue clear[2]{}; clear[0].color={{0.035f,0.05f,0.08f,1}}; clear[1].depthStencil={1,0};
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass=c.render_pass; pass.framebuffer=fd.framebuffer; pass.renderArea.extent=c.swapchain_extent;
    pass.clearValueCount=2; pass.pClearValues=clear;
    vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport{0,0,static_cast<float>(c.swapchain_extent.width),static_cast<float>(c.swapchain_extent.height),0,1};
    VkRect2D scissor{{0,0},c.swapchain_extent};
    vkCmdSetViewport(cmd,0,1,&viewport); vkCmdSetScissor(cmd,0,1,&scissor);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    VkDeviceSize offsetBytes=0;
    vkCmdBindVertexBuffers(cmd,0,1,&vertexBuffer.handle,&offsetBytes);
    vkCmdBindIndexBuffer(cmd,indexBuffer.handle,0,VK_INDEX_TYPE_UINT32);
    for(uint32_t i=0;i<2;++i) {
        VkDescriptorSet sets[]{descriptorSet,materials[textureChoice[i]]};uint32_t dynamicOffset=uint32_t(modelStride*i);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,0,2,sets,1,&dynamicOffset);
        Push push{elapsed,i==0&&effect?1:0};vkCmdPushConstants(cmd,pipelineLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),&push);
        vkCmdDrawIndexed(cmd,i==0?108:6,1,i==0?0:108,0,0);
    }
    vkCmdEndRenderPass(cmd);vkEndCommandBuffer(cmd);
}
}
