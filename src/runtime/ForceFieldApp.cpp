//
// Created by 유범익 on 26. 11. 6..
//

#include "ForceFieldApp.hpp"

#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>

#include "FrameContext.hpp"
#include "GameObject/CameraController.hpp"
#include "GameObject/SplatCloud.hpp"
#include "GameObject/TestCube.hpp"

namespace ffd
{

namespace
{
// CMakeLists.txt 의 target_compile_definitions
constexpr uint64_t kMaxFrames = FFD_MAX_FRAMES;   // 0 = 창을 닫을 때까지
} // namespace

ForceFieldApp::ForceFieldApp()
    : window_   (Window::DEFAULT_WIDTH, Window::DEFAULT_HEIGHT, "ForceFieldDemo")
    , renderer_ (window_)
    , input_    (window_)
    , editor_   (window_, renderer_)
    , context_  { window_, renderer_, input_, editor_, physics_, scene_ }
{
    input_.bindPressed(GLFW_KEY_ESCAPE, [this] { window_.requestClose(); });

    scene_.spawn<CameraController>(context_, glm::vec3(2.0f, 1.6f, 2.8f), glm::vec3(0.0f));
    scene_.spawn<TestCube>(context_);
    scene_.spawn<SplatCloud>(context_, std::filesystem::path(FFD_ASSETS_PATH) / FFD_PLY_FILE_NAME);
}

void ForceFieldApp::run()
{
    const double   start     = glfwGetTime();
    double         prev      = start;
    FrameContext   ctx       {};

    scene_.init();

    while (!window_.shouldClose())
    {
        Window::pollEvents();

        // ImGui 텍스트 입력 중에는 키 바인딩을 건너뛰고, 마우스가 ImGui 위에 있으면 카메라 회전을 시작하지 않는다.
        // (WantCaptureKeyboard 는 NavEnableKeyboard 때문에 ImGui 창이 포커스만 가져도 true 가 되어 쓰지 않음)
        ImGuiIO& io = ImGui::GetIO();
        input_.update(io.WantTextInput, io.WantCaptureMouse);

        const double now = glfwGetTime();
        ctx.delta_time = now - prev;
        ctx.time       = now - start;
        prev           = now;

        scene_.tick(ctx);   // GameObject 가 힘 / draw 를 등록
        physics_.update(ctx);
        renderer_.setForceField(physics_.grid(), physics_.settings().splat, static_cast<float>(ctx.delta_time));

        // 커서가 잠긴 동안(카메라 회전) ImGui 가 숨은 커서로 hover/클릭하지 않도록 마우스 입력을 끈다
        if (input_.cursorLocked()) io.ConfigFlags |=  ImGuiConfigFlags_NoMouse;
        else                       io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;

        renderer_.drawFrame([this](vk::CommandBuffer cmd) { editor_.draw(cmd, scene_, physics_); });

        ++ctx.frame_count;
        if (kMaxFrames && ctx.frame_count >= kMaxFrames) break;
    }
    renderer_.waitIdle();

    if constexpr (kMaxFrames != 0)
    {
        const double elapsed = glfwGetTime() - start;
        std::cout << std::format("[app] {} frames in {:.2f}s ({:.1f} fps)\n", ctx.frame_count, elapsed,
                                 static_cast<double>(ctx.frame_count) / elapsed);
    }
}

} // ffd
