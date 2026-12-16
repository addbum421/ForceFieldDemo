//
// Created by 유범익 on 26. 11. 6..
//

#include "ForceFieldApp.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
uint64_t maxFramesFromEnv()
{
    const char* v = std::getenv("FFD_MAX_FRAMES");
    uint64_t n = 0;
    if (v) std::from_chars(v, v + std::strlen(v), n);
    return n;   // 0 = 무제한
}

// FFD_SPLAT_PATH 로 덮어쓸 수 있다
std::filesystem::path splatPathFromEnv()
{
    if (const char* v = std::getenv("FFD_SPLAT_PATH"); v && *v) return v;
    return std::filesystem::path(FFD_SOURCE_DIR) / "assets" / "flower_point_cloud.ply";
}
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
    scene_.spawn<SplatCloud>(context_, splatPathFromEnv());
}

void ForceFieldApp::run()
{
    const uint64_t maxFrames = maxFramesFromEnv();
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
        if (maxFrames && ctx.frame_count >= maxFrames) break;
    }
    renderer_.waitIdle();

    if (maxFrames)
    {
        const double elapsed = glfwGetTime() - start;
        std::cout << std::format("[app] {} frames in {:.2f}s ({:.1f} fps)\n", ctx.frame_count, elapsed,
                                 static_cast<double>(ctx.frame_count) / elapsed);
    }
}

} // ffd
