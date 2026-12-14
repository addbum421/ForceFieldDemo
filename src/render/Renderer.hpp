#ifndef FORCEFIELDDEMO_RENDERER_HPP
#define FORCEFIELDDEMO_RENDERER_HPP

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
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
    static constexpr uint32_t   kMaxMeshDraws   = 1024;   // 프레임당 render(Mesh) 최대 횟수

    // 고정 카메라 projection
    static constexpr float kFovYDegrees = 45.0f;
    static constexpr float kNearPlane   = 0.05f;
    static constexpr float kFarPlane    = 100.0f;

private:
    struct MeshDraw
    {
        const Mesh* mesh;
        glm::mat4   model;
    };

    Window*        window_;
    gfx::VulkanAPI vk_;

    gfx::Image depth_;
    bool       needsResize_ = false;

    // ---- Mesh pass ----
    vk::raii::Pipeline                       meshPipeline_ = nullptr;
    std::array<gfx::Buffer, kFramesInFlight> modelUniforms_;   // frame 별 ModelUniform[kMaxMeshDraws] (host-visible)
    std::vector<MeshDraw>                    meshDraws_;       // render() 로 쌓고 drawFrame() 에서 소비

    glm::mat4 view_;

    // ---- 3DGS pass ----
    // (TODO) render(Gaussian) 구현 시 여기에 리소스 추가


public:

    explicit Renderer(Window& window);
    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&)                 = delete;
    Renderer& operator=(Renderer&&)      = delete;

    // 화면 위에 덧그리는 기록 함수 (ImGui 등). swapchain 이미지에 color 만 LOAD 로 연 렌더링 구간 안에서 호출된다.
    using OverlayRecorder = std::function<void(vk::CommandBuffer)>;

    // 이번 프레임에 render() 로 등록된 것들을 그린다. 등록 목록은 매 호출 후 비워진다.
    // 창이 최소화 상태거나 swapchain 재생성 중이면 아무것도 그리지 않고 overlay 도 호출하지 않는다.
    void drawFrame(const OverlayRecorder& overlay = {});
    void waitIdle() { vk_.waitIdle(); }

    [[nodiscard]] gfx::VulkanAPI&       vulkan()       { return vk_; }
    [[nodiscard]] const gfx::VulkanAPI& vulkan() const { return vk_; }

    // 다음 drawFrame() 에 그릴 mesh 를 등록한다. mesh 는 그 drawFrame() 이 끝날 때까지 살아 있어야 한다.
    void render(const Mesh& mesh, const glm::mat4& model);
    void render(Gaussian gaussian);

    void setView(const glm::mat4& view) { view_ = view; }


private:
    [[nodiscard]] vk::Extent2D framebufferExtent() const;
    void createSizeDependentResources();
    bool handleResize();
    [[nodiscard]] std::optional<gfx::VulkanAPI::Frame> acquireFrame();

    void initMeshPass();
    void recordMeshPass(const gfx::VulkanAPI::Frame& frame);
    void recordOverlay(const gfx::VulkanAPI::Frame& frame, const OverlayRecorder& overlay);


}; // class Renderer

} // namespace ffd

#endif //FORCEFIELDDEMO_RENDERER_HPP
