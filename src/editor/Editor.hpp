//
// Created by 유범익 on 26. 11. 17..
//

#ifndef FORCEFIELDDEMO_EDITOR_HPP
#define FORCEFIELDDEMO_EDITOR_HPP

#include <stdexcept>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"

#include "render/Renderer.hpp"

namespace ffd
{

class Editor
{

public:
    Editor(Window& window,  Renderer& renderer)
        :  window_(window), renderer_(renderer)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

        ImGuiStyle& style = ImGui::GetStyle();
        ImGui::StyleColorsDark();
        style.FrameRounding = 3.0f;
        style.GrabRounding = 3.0f;

        initImguiVulkan();
    }

    ~Editor()
    {
        renderer_.waitIdle();
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;
    Editor(Editor&&) = delete;
    Editor& operator=(Editor&&) = delete;

private:
    void beginFrame()
    {
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
    }

public:
    // Renderer::drawFrame 의 overlay 로 호출된다. 실제로 그리는 프레임에서만 불리므로
    // NewFrame ~ Render 를 여기서 한 쌍으로 묶는다 (건너뛴 프레임에 NewFrame 만 남으면 ImGui assert).
    void draw(vk::CommandBuffer cmd)
    {
        beginFrame();

        ImGui::Begin("My First Tool", &showMenuBar_, ImGuiWindowFlags_MenuBar);

        // Plot some values
        const float my_values[] = { 0.2f, 0.1f, 1.0f, 0.5f, 0.9f, 2.2f };
        ImGui::PlotLines("Frame Times", my_values, IM_ARRAYSIZE(my_values));

        // Display contents in a scrolling region
        ImGui::TextColored(ImVec4(1,1,0,1), "Important Stuff");
        ImGui::BeginChild("Scrolling");
        for (int n = 0; n < 50; n++)
            ImGui::Text("%04d: Some text", n);
        ImGui::EndChild();
        ImGui::End();

        ImGui::Render();

        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
    }

private:
    Window& window_;
    Renderer& renderer_;

    bool showMenuBar_ = true;

    void initImguiVulkan();
};

} // namespace ffd

#endif //FORCEFIELDDEMO_EDITOR_HPP
