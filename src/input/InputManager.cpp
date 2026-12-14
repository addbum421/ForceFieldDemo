//
// Created by 유범익 on 26. 11. 6..
//

#include "InputManager.hpp"

#include <vector>

namespace ffd
{

void InputManager::setCursorLocked(bool locked)
{
    if (locked == cursorLocked_) return;
    cursorLocked_ = locked;

    GLFWwindow* w = window_->handle();
    glfwSetInputMode(w, GLFW_CURSOR, locked ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (glfwRawMouseMotionSupported())
        glfwSetInputMode(w, GLFW_RAW_MOUSE_MOTION, locked ? GLFW_TRUE : GLFW_FALSE);
    resetCursor_ = true;   // 모드 전환 시 커서 좌표가 튈 수 있다
}

void InputManager::update(bool uiWantsKeyboard, bool uiWantsMouse)
{
    uiWantsKeyboard_ = uiWantsKeyboard;
    uiWantsMouse_    = uiWantsMouse;

    // --- mouse ---
    glm::dvec2 cursor{};
    glfwGetCursorPos(window_->handle(), &cursor.x, &cursor.y);
    mouseDelta_  = resetCursor_ ? glm::vec2(0.0f) : glm::vec2(cursor - lastCursor_);
    lastCursor_  = cursor;
    resetCursor_ = false;

    // --- keyboard ---
    if (uiWantsKeyboard_) return;

    // 동작 안에서 bind/unbind 해도 안전하도록 먼저 모은 뒤 호출한다
    std::vector<Action> toRun;

    for (const auto& [key, action] : pressed_)
    {
        const bool down = isDown(key);
        bool& was = wasDown_[key];
        if (down && !was) toRun.push_back(action);
        was = down;
    }
    for (const auto& [key, action] : held_)
        if (isDown(key)) toRun.push_back(action);

    for (const Action& action : toRun)
        if (action) action();
}

} // namespace ffd
