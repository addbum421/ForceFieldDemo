//
// Created by 유범익 on 26. 11. 6..
//

#include "ForceFieldApp.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iostream>

#include "FrameContext.hpp"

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
} // namespace

void ForceFieldApp::run()
{
    const uint64_t maxFrames = maxFramesFromEnv();
    const double   start     = glfwGetTime();
    uint64_t       frames    = 0;
    FrameContext   ctx       {};

    while (!window_.shouldClose())
    {
        Window::pollEvents();
        renderer_.drawFrame(static_cast<float>(glfwGetTime() - start),
                            [this](vk::CommandBuffer cmd) { editor_.draw(cmd); });


        if (maxFrames && ++frames >= maxFrames) break;
    }
    renderer_.waitIdle();

    if (maxFrames)
    {
        const double elapsed = glfwGetTime() - start;
        std::cout << std::format("[app] {} frames in {:.2f}s ({:.1f} fps)\n", frames, elapsed, frames / elapsed);
    }
}

} // ffd
