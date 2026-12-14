//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_WINDOW_HPP
#define FORCEFIELDDEMO_WINDOW_HPP

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

#include "render/vulkan/vulkan_requirement.hpp"

namespace ffd
{

class Window
{
public:
    static constexpr uint32_t DEFAULT_WIDTH  = 800;
    static constexpr uint32_t DEFAULT_HEIGHT = 600;
    static constexpr std::string_view  DEFAULT_WINDOW_NAME = "Window_No_Name_Passed";

    Window()
    {
        initWindow();
    }
    Window(uint32_t width, uint32_t height, const std::string& window_name)
    : width_(width), height_(height), window_name_(window_name)
    {
        initWindow();
    }

    ~Window()
    {
        if (handle_) glfwDestroyWindow(handle_);
        glfwTerminate();
    }

    Window(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(const Window&) = delete;
    Window& operator=(Window&&) = delete;

    [[nodiscard]] GLFWwindow* handle() const { return handle_; }

    [[nodiscard]] bool shouldClose() const { return glfwWindowShouldClose(handle_); }
    void requestClose() { glfwSetWindowShouldClose(handle_, GLFW_TRUE); }
    static void pollEvents() { glfwPollEvents(); }
    static void waitEvents() { glfwWaitEvents(); }

    // 픽셀 단위 framebuffer 크기 (Retina 에서는 창 크기와 다름) — swapchain extent 로 사용
    struct FramebufferSize { uint32_t width = 0, height = 0; };
    [[nodiscard]] FramebufferSize framebufferSize() const
    {
        int w = 0, h = 0;
        glfwGetFramebufferSize(handle_, &w, &h);
        return { static_cast<uint32_t>(w), static_cast<uint32_t>(h) };
    }

    // 마지막 호출 이후 framebuffer 크기가 바뀌었는지 (읽으면 플래그 해제)
    [[nodiscard]] bool consumeResized()
    {
        const bool r = resized_;
        resized_ = false;
        return r;
    }

private:
    GLFWwindow* handle_ = nullptr;

    uint32_t width_          = DEFAULT_WIDTH;
    uint32_t height_         = DEFAULT_HEIGHT;
    std::string window_name_ {DEFAULT_WINDOW_NAME};
    bool resized_ = false;

    void initWindow()
    {
        if (!glfwInit()) throw std::runtime_error("glfwInit failed");

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

        handle_ = glfwCreateWindow(static_cast<int>(width_), static_cast<int>(height_), window_name_.c_str(), nullptr, nullptr);
        if (!handle_)
        {
            glfwTerminate();
            throw std::runtime_error("glfwCreateWindow failed");
        }

        glfwSetWindowUserPointer(handle_, this);
        glfwSetFramebufferSizeCallback(handle_, [](GLFWwindow* w, int, int) {
            static_cast<Window*>(glfwGetWindowUserPointer(w))->resized_ = true;
        });
    }


};

} // namespace ffd

#endif //FORCEFIELDDEMO_WINDOW_HPP
