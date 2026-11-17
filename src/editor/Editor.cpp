//
// Created by 유범익 on 26. 11. 17..
//

#include "Editor.hpp"

namespace ffd
{

void Editor::initImguiVulkan()
{
    ImGui_ImplGlfw_InitForVulkan(window_.handle(), true);

    auto& api = renderer_.vulkan();
    const VkFormat colorFormat = static_cast<VkFormat>(api.swapchainFormat());


    ImGui_ImplVulkan_InitInfo info {
        .ApiVersion = api.apiVersion(),
        .Instance   = *api.instance(),
        .PhysicalDevice = *api.physicalDevice(),
        .Device = *api.device(),
        .QueueFamily = api.queueFamily(),
        .Queue = *api.queue(),
        .DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE,
        .MinImageCount = api.swapchainMinImageCount(),
        .ImageCount = api.swapchainImageCount(),
        .PipelineInfoMain = {
            .PipelineRenderingCreateInfo = {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR,
                .colorAttachmentCount = 1,
                .pColorAttachmentFormats = &colorFormat
            }
        },
        .UseDynamicRendering = true
    };

    if (!ImGui_ImplVulkan_Init(&info))
        throw std::runtime_error("Fail Editor initialize imgui!");

}

}
