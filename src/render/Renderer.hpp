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
#include "model/GaussianBuffers.hpp"
#include "model/Mesh.hpp"
#include "physics/ForceGrid.hpp"
#include "Window.hpp"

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

    struct SplatDraw
    {
        const GaussianBuffers* splats;
        glm::mat4              model;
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
    // preprocess(compute) → radix sort(compute) 는 mesh pass 앞에, draw 는 mesh pass 뒤에 기록된다.
    // 작업 버퍼는 프레임 사이에 공유한다 (프레임 시작의 barrier 가 이전 프레임의 사용을 기다림).
    vk::raii::Pipeline splatPreprocessPipeline_ = nullptr;
    vk::raii::Pipeline sortHistogramPipeline_   = nullptr;
    vk::raii::Pipeline sortScanPipeline_        = nullptr;
    vk::raii::Pipeline sortScatterPipeline_     = nullptr;
    vk::raii::Pipeline splatDrawPipeline_       = nullptr;

    std::array<gfx::Buffer, kFramesInFlight> splatFrameUniforms_;   // frame 별 SplatFrameUniform (host-visible)
    gfx::Buffer                              splatDrawArgs_;        // VkDrawIndirectCommand (instanceCount = 보이는 개수)
    gfx::Buffer                              splatProjected_;       // ProjectedSplat[capacity]
    std::array<gfx::Buffer, 2>               sortKeys_;             // ping-pong, 최종 결과는 [0]
    std::array<gfx::Buffer, 2>               sortValues_;
    gfx::Buffer                              sortHistogram_;      // block 별 digit 개수
    gfx::Buffer                              sortOffsets_;        // histogram 의 exclusive scan
    uint32_t                                 splatCapacity_ = 0;

    std::optional<SplatDraw> splatDraw_;   // render(GaussianBuffers) 로 등록, drawFrame() 에서 소비

    // ---- 힘 격자 (splat 물리) ----
    struct ForceFieldInput
    {
        const ForceGrid* grid;
        SplatPhysics     physics;
        float            dt;
    };
    std::optional<ForceFieldInput>           forceField_;   // setForceField() 로 등록, drawFrame() 에서 소비
    std::array<gfx::Buffer, kFramesInFlight> forceGrids_;   // frame 별 격자 cell (host-visible)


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
    // 다음 drawFrame() 에 그릴 splat 집합을 등록한다 (프레임당 하나, 그 drawFrame() 이 끝날 때까지 살아 있어야 한다).
    void render(const GaussianBuffers& splats, const glm::mat4& model);

    // 다음 drawFrame() 에서 splat 이 반응할 힘 격자. grid 는 그 drawFrame() 이 끝날 때까지 살아 있어야 한다.
    // 등록하지 않은 프레임은 splat 이 현재 변위에 멈춰 있는다. dt 는 이번 프레임 간격 (초).
    void setForceField(const ForceGrid& grid, const SplatPhysics& physics, float dt);

    void setView(const glm::mat4& view) { view_ = view; }


private:
    [[nodiscard]] vk::Extent2D framebufferExtent() const;
    void createSizeDependentResources();
    bool handleResize();
    [[nodiscard]] std::optional<gfx::VulkanAPI::Frame> acquireFrame();

    void initMeshPass();
    void recordMeshPass(const gfx::VulkanAPI::Frame& frame, const glm::mat4& proj);

    void initSplatPass();
    void ensureSplatCapacity(uint32_t count);
    void recordSplatCompute(const gfx::VulkanAPI::Frame& frame, const glm::mat4& proj);
    void recordSplatDraw(const gfx::VulkanAPI::Frame& frame);
    void recordOverlay(const gfx::VulkanAPI::Frame& frame, const OverlayRecorder& overlay);


}; // class Renderer

} // namespace ffd

#endif //FORCEFIELDDEMO_RENDERER_HPP
