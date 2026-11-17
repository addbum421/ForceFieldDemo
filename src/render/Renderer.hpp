#ifndef FORCEFIELDDEMO_RENDERER_HPP
#define FORCEFIELDDEMO_RENDERER_HPP

#include <cstdint>
#include <functional>

#include <vulkan/vulkan_raii.hpp>

#include "GraphicsAPI.hpp"
#include "vulkan/VulkanAPI.hpp"
#include "model/Mesh.hpp"
#include "Window.hpp"
#include "model/Gaussian.hpp"

namespace ffd
{


class Renderer
{
public:
    static constexpr uint32_t   kFramesInFlight = 2;
    static constexpr vk::Format kDepthFormat    = vk::Format::eD32Sfloat;

private:
    Window*        window_;
    gfx::VulkanAPI vk_;

    gfx::Image depth_;
    bool       needsResize_ = false;

    // Mesh Pass & 3DGS Pass
    // (TODO) render(Mesh) / render(Gaussian) 구현 시 여기에 pass 별 리소스 추가

    // ---- basic layer smoke test (compute → instanced textured quads) ----
    struct Demo
    {
        static constexpr uint32_t kInstanceCount = 96;

        vk::raii::Pipeline graphics = nullptr;
        vk::raii::Pipeline compute  = nullptr;
        gfx::Buffer        vertices;
        gfx::Buffer        indices;
        gfx::Buffer        offsets;    // compute 가 쓰고 vertex 가 BDA 로 읽음
        gfx::Image         texture;
        vk::raii::Sampler  sampler  = nullptr;
        uint32_t           textureIndex = gfx::kInvalidBindlessIndex;
        uint32_t           samplerIndex = gfx::kInvalidBindlessIndex;
    } demo_;


public:

    explicit Renderer(Window& window);
    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&)                 = delete;
    Renderer& operator=(Renderer&&)      = delete;

    // 화면 위에 덧그리는 기록 함수 (ImGui 등). swapchain 이미지에 color 만 LOAD 로 연 렌더링 구간 안에서 호출된다.
    using OverlayRecorder = std::function<void(vk::CommandBuffer)>;

    // 한 프레임을 그린다. 창이 최소화 상태거나 swapchain 재생성 중이면 아무것도 하지 않고 overlay 도 호출하지 않는다.
    void drawFrame(float timeSeconds, const OverlayRecorder& overlay = {});
    void waitIdle() { vk_.waitIdle(); }

    [[nodiscard]] gfx::VulkanAPI&       vulkan()       { return vk_; }
    [[nodiscard]] const gfx::VulkanAPI& vulkan() const { return vk_; }

    void render(Mesh mesh);
    void render(Gaussian gaussian);



private:
    [[nodiscard]] vk::Extent2D framebufferExtent() const;
    void createSizeDependentResources();
    bool handleResize();

    void initDemo();
    void recordDemo(const gfx::VulkanAPI::Frame& frame, float timeSeconds);
    void recordOverlay(const gfx::VulkanAPI::Frame& frame, const OverlayRecorder& overlay);


}; // class Renderer

} // namespace ffd

#endif //FORCEFIELDDEMO_RENDERER_HPP
