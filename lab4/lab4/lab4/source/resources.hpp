#pragma once
#include "graphics_internal.hpp"
#include <stdexcept>
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/stb_image.h"
namespace resources {
inline void check(VkResult r) { if(r!=VK_SUCCESS) throw std::runtime_error("Vulkan resource operation failed"); }
inline VkCommandPool pool{};
inline VkCommandBuffer begin() {
    auto& c=graphics::internal::context;
    if(!pool) {
        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        info.queueFamilyIndex=c.graphics_queue_index;
        check(vkCreateCommandPool(c.device,&info,nullptr,&pool));
    }
    VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    info.commandPool=pool;info.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;info.commandBufferCount=1;
    VkCommandBuffer cmd{};check(vkAllocateCommandBuffers(c.device,&info,&cmd));
    VkCommandBufferBeginInfo start{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};start.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd,&start));return cmd;
}
inline void end(VkCommandBuffer cmd) {
    auto& c=graphics::internal::context;
    check(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
    check(vkQueueSubmit(c.graphics_queue,1,&submit,VK_NULL_HANDLE));check(vkQueueWaitIdle(c.graphics_queue));
    vkFreeCommandBuffers(c.device,pool,1,&cmd);
}
inline void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout oldLayout,VkImageLayout newLayout,
    VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags read,VkAccessFlags write,VkImageAspectFlags aspect) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout=oldLayout;b.newLayout=newLayout;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=image;b.srcAccessMask=read;b.dstAccessMask=write;b.subresourceRange={aspect,0,1,0,1};
    vkCmdPipelineBarrier(cmd,src,dst,0,0,nullptr,0,nullptr,1,&b);
}
struct Image { VkImage image{};VmaAllocation allocation{};VkImageView view{};VkSampler sampler{}; };
inline Image image(uint32_t width,uint32_t height,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect,bool shadow=false) {
    auto& c=graphics::internal::context;Image result;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType=VK_IMAGE_TYPE_2D;info.extent={width,height,1};info.mipLevels=info.arrayLayers=1;
    info.format=format;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=usage;info.samples=VK_SAMPLE_COUNT_1_BIT;
    VmaAllocationCreateInfo allocation{};allocation.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    check(vmaCreateImage(c.allocator,&info,&allocation,&result.image,&result.allocation,nullptr));
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=result.image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;
    view.format=format;view.subresourceRange={aspect,0,1,0,1};check(vkCreateImageView(c.device,&view,nullptr,&result.view));
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter=sampler.minFilter=shadow?VK_FILTER_NEAREST:VK_FILTER_LINEAR;
    sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=shadow?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER:VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;sampler.compareEnable=shadow;sampler.compareOp=VK_COMPARE_OP_LESS;
    check(vkCreateSampler(c.device,&sampler,nullptr,&result.sampler));return result;
}
inline void destroy(Image& image) {
    auto& c=graphics::internal::context;vkDestroySampler(c.device,image.sampler,nullptr);vkDestroyImageView(c.device,image.view,nullptr);
    if(image.image)vmaDestroyImage(c.allocator,image.image,image.allocation);image={};
}
}
