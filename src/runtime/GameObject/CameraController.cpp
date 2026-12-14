#include "CameraController.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "editor/Editor.hpp"
#include "input/InputManager.hpp"
#include "render/Renderer.hpp"

namespace ffd
{

namespace
{
constexpr glm::vec3 kWorldUp{ 0.0f, 1.0f, 0.0f };
}

CameraController::CameraController(const AppContext& ctx, const glm::vec3& position, const glm::vec3& target)
    : GameObject(ctx)
    , position_(position)
{
    const glm::vec3 dir = glm::normalize(target - position);
    yaw_   = std::atan2(dir.z, dir.x);
    pitch_ = std::clamp(std::asin(dir.y), -kMaxPitch, kMaxPitch);
}

glm::vec3 CameraController::forward() const
{
    return { std::cos(pitch_) * std::cos(yaw_), std::sin(pitch_), std::cos(pitch_) * std::sin(yaw_) };
}

void CameraController::init()
{
    input().bindHeld(GLFW_KEY_W, [this] { moveInput_.y += 1.0f; });
    input().bindHeld(GLFW_KEY_S, [this] { moveInput_.y -= 1.0f; });
    input().bindHeld(GLFW_KEY_D, [this] { moveInput_.x += 1.0f; });
    input().bindHeld(GLFW_KEY_A, [this] { moveInput_.x -= 1.0f; });
}

void CameraController::tick(const FrameContext& frame)
{
    InputManager&     in   = input();
    const EditorPage& page = editor().page();

    // --- 회전: 오른쪽 버튼을 UI 밖에서 누르면 시작, 떼면 끝 ---
    const bool rmb = in.isMouseDown(GLFW_MOUSE_BUTTON_RIGHT);
    if (!rotating_ && rmb && !in.uiWantsMouse()) rotating_ = true;
    if (rotating_ && !rmb)                       rotating_ = false;
    in.setCursorLocked(rotating_);

    if (rotating_)
    {
        const glm::vec2 d = in.mouseDelta();
        yaw_  += d.x * page.mouseSensitivity;
        pitch_ = std::clamp(pitch_ - d.y * page.mouseSensitivity, -kMaxPitch, kMaxPitch);
    }

    // --- 이동 ---
    const glm::vec3 f = forward();
    const glm::vec3 r = glm::normalize(glm::cross(f, kWorldUp));
    if (moveInput_ != glm::vec2(0.0f))
    {
        const glm::vec3 dir = glm::normalize(r * moveInput_.x + f * moveInput_.y);
        position_ += dir * page.cameraMoveSpeed * static_cast<float>(frame.delta_time);
    }
    moveInput_ = glm::vec2(0.0f);   // held 입력은 매 프레임 InputManager::update() 에서 다시 쌓인다

    renderer().setView(glm::lookAt(position_, position_ + f, kWorldUp));
}

} // namespace ffd
