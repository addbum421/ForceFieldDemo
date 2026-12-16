//
// Created by 유범익 on 26. 11. 17..
//

#ifndef FORCEFIELDDEMO_EDITOR_HPP
#define FORCEFIELDDEMO_EDITOR_HPP

#include <stdexcept>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"

#include "editor/EditorPage.hpp"
#include "render/Renderer.hpp"

namespace ffd
{

class GameObject;
class PhysicsManager;
class Scene;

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
    // GameObject 가 읽고 Editor 창에서 바꾸는 값들
    [[nodiscard]] EditorPage&       page()       { return page_; }
    [[nodiscard]] const EditorPage& page() const { return page_; }

    // Renderer::drawFrame 의 overlay 로 호출된다. 실제로 그리는 프레임에서만 불리므로
    // NewFrame ~ Render 를 여기서 한 쌍으로 묶는다 (건너뛴 프레임에 NewFrame 만 남으면 ImGui assert).
    void draw(vk::CommandBuffer cmd, Scene& scene, PhysicsManager& physics)
    {
        beginFrame();

        ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(320.0f, 0.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Editor"))
        {
            page_.draw();
            drawPhysics(physics);
            drawScene(scene);
        }
        ImGui::End();

        ImGui::Render();

        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
    }

private:
    Window& window_;
    Renderer& renderer_;

    EditorPage page_;

    // Scene 목록에서 선택된 오브젝트. GameObject 는 아직 제거되지 않으므로 포인터가 유효하다.
    GameObject* selected_ = nullptr;

    void initImguiVulkan();
    void drawPhysics(PhysicsManager& physics);
    void drawScene(Scene& scene);
};

} // namespace ffd

#endif //FORCEFIELDDEMO_EDITOR_HPP
