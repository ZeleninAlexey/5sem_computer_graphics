#include "application.hpp"
#include "scene.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

namespace application {
namespace {
struct Buffer { VkBuffer handle{}; VmaAllocation allocation{}; void* memory{}; };
struct Uniforms { scene::Mat4 mvp; float tint[4]; };
Buffer vertexBuffer, indexBuffer, uniformBuffer;
VkDescriptorSetLayout setLayout{};
VkDescriptorPool descriptorPool{};
VkDescriptorSet descriptorSet{};
VkPipelineLayout pipelineLayout{};
VkPipeline pipeline{};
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

bool createPipeline() {
    auto& c = graphics::internal::context;
    VkShaderModule vertex = shader("shaders/model.vert.spv"), fragment = shader("shaders/model.frag.spv");
    if (!vertex || !fragment) {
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
        {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(scene::Vertex,color)}
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1; input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 2; input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL; raster.cullMode = VK_CULL_MODE_BACK_BIT;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE; depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState color{}; color.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1; blend.pAttachments = &color;
    VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2; dynamic.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2; info.pStages = stages; info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly; info.pViewportState = &viewport;
    info.pRasterizationState = &raster; info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth; info.pColorBlendState = &blend; info.pDynamicState = &dynamic;
    info.layout = pipelineLayout; info.renderPass = c.render_pass;
    VkResult result = vkCreateGraphicsPipelines(c.device,VK_NULL_HANDLE,1,&info,nullptr,&pipeline);
    vkDestroyShaderModule(c.device,vertex,nullptr); vkDestroyShaderModule(c.device,fragment,nullptr);
    return result == VK_SUCCESS;
}
}

bool initialize() {
    auto& c = graphics::internal::context;
    auto vertices = scene::vertices(); auto indices = scene::indices();
    if (!createBuffer(vertexBuffer,sizeof(vertices),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,vertices.data()) ||
        !createBuffer(indexBuffer,sizeof(indices),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,indices.data()) ||
        !createBuffer(uniformBuffer,sizeof(Uniforms),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,nullptr)) { shutdown(); return false; }
    VkDescriptorSetLayoutBinding binding{};
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 1; layout.pBindings = &binding;
    if (vkCreateDescriptorSetLayout(c.device,&layout,nullptr,&setLayout) != VK_SUCCESS) { shutdown(); return false; }
    VkPipelineLayoutCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipelineInfo.setLayoutCount = 1; pipelineInfo.pSetLayouts = &setLayout;
    if (vkCreatePipelineLayout(c.device,&pipelineInfo,nullptr,&pipelineLayout) != VK_SUCCESS) { shutdown(); return false; }
    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1; pool.poolSizeCount = 1; pool.pPoolSizes = &size;
    if (vkCreateDescriptorPool(c.device,&pool,nullptr,&descriptorPool) != VK_SUCCESS) { shutdown(); return false; }
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = descriptorPool; allocate.descriptorSetCount = 1; allocate.pSetLayouts = &setLayout;
    if (vkAllocateDescriptorSets(c.device,&allocate,&descriptorSet) != VK_SUCCESS) { shutdown(); return false; }
    VkDescriptorBufferInfo buffer{uniformBuffer.handle,0,sizeof(Uniforms)};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = descriptorSet; write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; write.pBufferInfo = &buffer;
    vkUpdateDescriptorSets(c.device,1,&write,0,nullptr);
    if (!createPipeline()) { shutdown(); return false; }
    return true;
}

void shutdown() {
    auto& c = graphics::internal::context;
    vkDeviceWaitIdle(c.device);
    vkDestroyPipeline(c.device,pipeline,nullptr);
    vkDestroyPipelineLayout(c.device,pipelineLayout,nullptr);
    vkDestroyDescriptorPool(c.device,descriptorPool,nullptr);
    vkDestroyDescriptorSetLayout(c.device,setLayout,nullptr);
    for (Buffer* buffer : {&vertexBuffer,&indexBuffer,&uniformBuffer})
        if (buffer->handle) vmaDestroyBuffer(c.allocator,buffer->handle,buffer->allocation);
}

void update(double time) {
    double dt = lastTime < 0 ? 0 : time - lastTime; lastTime = time;
    if (playing) phase += static_cast<float>(std::min(dt, 0.1)) * speed;
    ImGui::SetNextWindowPos(ImVec2(15,15),ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330,570),ImGuiCond_FirstUseEver);
    ImGui::Begin("Lab 1 - Variant 10");
    ImGui::TextUnformatted("Dodecahedron: 20 vertices, 12 faces");
    ImGui::Checkbox("Perspective projection",&perspectiveProjection);
    if (perspectiveProjection) ImGui::SliderFloat("Field of view",&fov,25,100);
    else ImGui::SliderFloat("View height",&orthoHeight,3,20);
    ImGui::SliderFloat("Camera distance",&cameraDistance,5,25);
    ImGui::SeparatorText("Transform");
    ImGui::SliderFloat3("Position",&position.x,-4,4);
    ImGui::SliderFloat3("Rotation",&angles.x,-180,180);
    ImGui::SliderFloat3("Scale",&scale.x,0.1f,2);
    ImGui::ColorEdit3("Color multiplier",tint);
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
    Uniforms uniforms{projection * scene::translation({0,0,-cameraDistance}) * model,{tint[0],tint[1],tint[2],1}};
    std::memcpy(uniformBuffer.memory,&uniforms,sizeof(uniforms));
    vmaFlushAllocation(c.allocator,uniformBuffer.allocation,0,sizeof(uniforms));
    VkCommandBuffer cmd = fd.command_buffer;
    vkResetCommandBuffer(cmd,0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cmd,&begin);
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
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,0,1,&descriptorSet,0,nullptr);
    vkCmdDrawIndexed(cmd,108,1,0,0,0); vkCmdEndRenderPass(cmd); vkEndCommandBuffer(cmd);
}
}
