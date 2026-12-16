//
// Created by 유범익 on 26. 11. 17..
//

#include "Editor.hpp"

#include <string>

#include "physics/PhysicsManager.hpp"
#include "scene/Scene.hpp"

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

// 힘 격자 + splat 반응 파라미터
void Editor::drawPhysics(PhysicsManager& physics)
{
    if (!ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen)) return;

    PhysicsManager::Settings& s = physics.settings();
    SplatPhysics&             p = s.splat;
    ImGui::Checkbox("Forces", &s.enabled);
    ImGui::SameLine();
    ImGui::Checkbox("Show volume factor", &p.showVolumeFactor);
    ImGui::SliderFloat("Stiffness", &p.stiffness, 1.0f, 50.0f, "%.1f");
    ImGui::SliderFloat("Damping", &p.damping, 0.0f, 20.0f, "%.1f");
    ImGui::SliderFloat("Max move", &p.maxDisplacement, 0.0f, 2.0f, "%.2f");

    if (ImGui::TreeNode("Advanced"))
    {
        ImGui::SliderFloat("Grid damping", &s.damping, 0.0f, 0.999f, "%.3f");
        ImGui::SliderFloat("V force cut", &p.forceReduction, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("V damping", &p.extraDamping, 0.0f, 30.0f, "%.1f");
        ImGui::DragFloat3("Grid center", &s.gridCenter.x, 0.05f, 0.0f, 0.0f, "%.2f");
        ImGui::DragFloat3("Grid size", &s.gridSize.x, 0.05f, 0.1f, 100.0f, "%.2f");
        if (ImGui::Button("Clear grid")) physics.clearGrid();
        ImGui::TreePop();
    }
}

// 이름 있는 GameObject 목록 + 선택된 오브젝트의 inspector
void Editor::drawScene(Scene& scene)
{
    if (!ImGui::CollapsingHeader("Scene", ImGuiTreeNodeFlags_DefaultOpen)) return;

    for (const auto& object : scene.objects())
    {
        const std::string name(object->name());
        if (name.empty()) continue;

        ImGui::PushID(object.get());
        if (ImGui::Selectable(name.c_str(), selected_ == object.get()))
            selected_ = selected_ == object.get() ? nullptr : object.get();   // 다시 누르면 선택 해제
        ImGui::PopID();
    }

    if (!selected_) return;

    ImGui::SeparatorText(std::string(selected_->name()).c_str());
    ImGui::PushID(selected_);
    selected_->drawInspector();
    ImGui::PopID();
}

}
