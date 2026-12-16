//
// Created by 유범익 on 26. 11. 6..
//

#include "Renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>


namespace ffd
{

namespace
{

std::vector<uint32_t> loadSpirv(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error(std::format("Failed to open shader: {}", path.string()));

    const auto size = static_cast<size_t>(file.tellg());
    if (size == 0 || size % sizeof(uint32_t) != 0)
        throw std::runtime_error(std::format("Invalid SPIR-V size ({} bytes): {}", size, path.string()));

    std::vector<uint32_t> code(size / sizeof(uint32_t));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(size));
    return code;
}

std::filesystem::path shaderPath(std::string_view name)
{
    return std::filesystem::path(FFD_SHADER_DIR) / name;
}

// mesh.slang 의 PushConstants 와 레이아웃 일치 (offset 0/64)
struct MeshPushConstants
{
    glm::mat4         viewProj;
    vk::DeviceAddress object;   // ModelUniform*
};
static_assert(offsetof(MeshPushConstants, object) == 64);

constexpr std::array kClearColor{ 0.02f, 0.02f, 0.05f, 1.0f };

// ---- 3DGS pass ----

// splat_common.slangh 의 SplatFrame 과 레이아웃 일치
struct SplatFrameUniform
{
    glm::mat4  localToCamera;   // flip(y, z) * view * model : x 오른쪽, y 아래, z 앞
    glm::mat4  localToClip;     // proj * view * model
    glm::vec4  cameraLocal;     // local 공간의 카메라 위치
    glm::vec4  viewport;        // width, height, fx, fy (pixel)
    glm::vec4  frustum;         // tan(fovX/2), tan(fovY/2), near, far
    glm::uvec4 info;            // splat count, SH degree, SH stride (uint), 0

    glm::mat4  localToWorld;
    glm::mat4  worldToLocal;
    glm::vec4  gridOrigin;
    glm::vec4  gridCellSize;
    glm::uvec4 gridResolution;  // xyz, w: 1 = 격자 있음
    glm::vec4  response;        // k, c0, α, β
    glm::vec4  simulation;      // substep dt (0 = 적분 안 함), substep 수, |d| 상한, 1 = V 로 색칠
};
static_assert(sizeof(SplatFrameUniform) == 400);

// splat_common.slangh 의 ProjectedSplat 과 크기 일치 (C++ 에서는 버퍼 크기 계산에만 쓴다)
struct ProjectedSplat
{
    glm::vec4 center;
    glm::vec4 axes;
    glm::vec4 color;
};

// splat_common.slangh 의 PushConstants 와 레이아웃 일치
struct SplatPushConstants
{
    vk::DeviceAddress frame;       // SplatFrameUniform*
    vk::DeviceAddress gaussians;   // GaussianData*
    vk::DeviceAddress sh;          // uint*
    vk::DeviceAddress projected;   // ProjectedSplat*
    vk::DeviceAddress keys;        // uint*
    vk::DeviceAddress values;      // uint*
    vk::DeviceAddress drawArgs;    // VkDrawIndirectCommand*
    vk::DeviceAddress grid;        // glm::vec4* (ForceGrid::cells), 0 = 없음
    vk::DeviceAddress state;       // SplatState*
};

// radix_sort.slang 의 PushConstants 와 레이아웃 일치
struct RadixSortPushConstants
{
    vk::DeviceAddress keysIn;
    vk::DeviceAddress valuesIn;
    vk::DeviceAddress keysOut;
    vk::DeviceAddress valuesOut;
    vk::DeviceAddress histogram;
    vk::DeviceAddress offsets;
    vk::DeviceAddress count;       // uint* (drawArgs.instanceCount)
    uint32_t          shift;
};
static_assert(offsetof(RadixSortPushConstants, shift) == 56);

constexpr float    kSplatSubstep         = 1.0f / 120.0f;   // splat 적분 간격 상한
constexpr uint32_t kMaxSplatSubsteps     = 4;
constexpr uint32_t kPreprocessGroupSize  = 256;    // splat_common.slangh kPreprocessGroupSize
constexpr uint32_t kRadixBlockSize       = 4096;   // radix_sort.slang kBlockSize
constexpr uint32_t kRadixBins            = 256;    // radix_sort.slang kRadix
constexpr uint32_t kScanGroupSize        = 512;    // radix_sort.slang kScanGroupSize
constexpr uint32_t kMinSortSubgroupSize  = 32;     // radix_sort.slang kMinWaveSize
constexpr uint32_t kMaxSortSubgroupSize  = 128;    // ballot 이 uint4

constexpr uint32_t divCeil(uint32_t a, uint32_t b) { return (a + b - 1) / b; }

vk::raii::Pipeline createComputePipeline(const gfx::VulkanAPI& vk, vk::ShaderModule module, const char* entry,
                                         std::string_view debugName)
{
    vk::raii::Pipeline pipeline(vk.device(), nullptr, vk::ComputePipelineCreateInfo{
        .stage  = { .stage = vk::ShaderStageFlagBits::eCompute, .module = module, .pName = entry },
        .layout = *vk.pipelineLayout(),
    });
    vk.setDebugName(*pipeline, debugName);
    return pipeline;
}

} // namespace


Renderer::Renderer(Window& window)
    : window_(&window)
    , vk_(window.handle())
    , view_(glm::lookAt(glm::vec3(2.0f, 1.6f, 2.8f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)))
{
    vk_.createSwapchain(framebufferExtent(), vk::PresentModeKHR::eFifo, kFramesInFlight);
    createSizeDependentResources();
    initMeshPass();
    initSplatPass();

    std::cout << std::format("[renderer] swapchain {}x{} ({}), bindless images {}, samplers {}\n",
                             vk_.swapchainExtent().width, vk_.swapchainExtent().height,
                             vk::to_string(vk_.swapchainFormat()),
                             vk_.maxBindlessImages(), vk_.maxBindlessSamplers());
}

Renderer::~Renderer()
{
    vk_.waitIdle();
    // 멤버(depth_, mesh pass 리소스)가 vk_ 보다 나중에 선언되어 먼저 파괴된다.
}

vk::Extent2D Renderer::framebufferExtent() const
{
    const auto fb = window_->framebufferSize();
    return { fb.width, fb.height };
}

void Renderer::createSizeDependentResources()
{
    if (depth_) vk_.retire(std::move(depth_));

    const vk::Extent2D extent = vk_.swapchainExtent();
    depth_ = vk_.createImage(vk::ImageCreateInfo{
        .imageType   = vk::ImageType::e2D,
        .format      = kDepthFormat,
        .extent      = { extent.width, extent.height, 1 },
        .mipLevels   = 1,
        .arrayLayers = 1,
        .samples     = vk::SampleCountFlagBits::e1,
        .tiling      = vk::ImageTiling::eOptimal,
        .usage       = vk::ImageUsageFlagBits::eDepthStencilAttachment,
    }, "depth");
}

bool Renderer::handleResize()
{
    const vk::Extent2D fb = framebufferExtent();
    if (fb.width == 0 || fb.height == 0)
    {
        Window::waitEvents();   // 최소화: 복원될 때까지 대기
        return false;
    }
    vk_.recreateSwapchain(fb);
    createSizeDependentResources();
    needsResize_ = false;
    return true;
}

std::optional<gfx::VulkanAPI::Frame> Renderer::acquireFrame()
{
    if (window_->consumeResized()) needsResize_ = true;
    if (needsResize_ && !handleResize()) return std::nullopt;

    std::optional<gfx::VulkanAPI::Frame> frame = vk_.beginFrame();
    if (!frame) needsResize_ = true;   // out-of-date / suboptimal: 다음 호출에서 재생성
    return frame;
}

void Renderer::drawFrame(const OverlayRecorder& overlay)
{
    if (const std::optional<gfx::VulkanAPI::Frame> frame = acquireFrame())
    {
        const float aspect = static_cast<float>(frame->extent.width) / static_cast<float>(frame->extent.height);
        glm::mat4 proj = glm::perspective(glm::radians(kFovYDegrees), aspect, kNearPlane, kFarPlane);
        proj[1][1] *= -1.0f;   // Vulkan clip space 는 y 가 아래 방향

        recordSplatCompute(*frame, proj);   // 렌더링 구간 밖에서 compute 먼저
        recordMeshPass(*frame, proj);
        recordSplatDraw(*frame);
        if (overlay) recordOverlay(*frame, overlay);

        gfx::imageBarrier(frame->cmd, frame->image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
                          gfx::scope::ColorAttachment, gfx::scope::Present);
        vk_.endFrame();
    }

    // 그리지 못한 프레임의 등록분도 버린다 (호출자가 매 프레임 다시 등록)
    meshDraws_.clear();
    splatDraw_.reset();
    forceField_.reset();
}

void Renderer::recordOverlay(const gfx::VulkanAPI::Frame& frame, const OverlayRecorder& overlay)
{
    const vk::CommandBuffer cmd = frame.cmd;

    // 앞 pass 의 color 쓰기가 끝난 뒤 덧그린다 (렌더링 구간 사이 WAW)
    gfx::imageBarrier(cmd, frame.image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
                      gfx::scope::ColorAttachment, gfx::scope::ColorAttachment);

    const vk::RenderingAttachmentInfo colorAttachment{
        .imageView   = frame.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eLoad,
        .storeOp     = vk::AttachmentStoreOp::eStore };

    // depth 없음: ImGui 파이프라인은 color format 만 지정해 만들어졌다
    cmd.beginRendering(vk::RenderingInfo{
        .renderArea           = gfx::fullRect(frame.extent),
        .layerCount           = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments    = &colorAttachment });
    overlay(cmd);
    cmd.endRendering();
}

void Renderer::render(const Mesh& mesh, const glm::mat4& model)
{
    if (meshDraws_.size() >= kMaxMeshDraws)
    {
        static bool warned = false;
        if (!warned) std::cerr << std::format("[renderer] more than {} meshes in a frame, extra draws dropped\n", kMaxMeshDraws);
        warned = true;
        return;
    }
    meshDraws_.push_back({ &mesh, model });
}

void Renderer::setForceField(const ForceGrid& grid, const SplatPhysics& physics, float dt)
{
    forceField_ = ForceFieldInput{ &grid, physics, dt };
}

void Renderer::render(const GaussianBuffers& splats, const glm::mat4& model)
{
    if (splatDraw_)
    {
        static bool warned = false;
        if (!warned) std::cerr << "[renderer] only one splat set per frame is supported, extra draws dropped\n";
        warned = true;
        return;
    }
    splatDraw_ = SplatDraw{ &splats, model };
}

// ===========================================================================
// Mesh pass
// ===========================================================================
void Renderer::initMeshPass()
{
    const vk::raii::Device& device = vk_.device();

    const std::vector<uint32_t> spirv = loadSpirv(shaderPath("mesh.spv"));
    const vk::raii::ShaderModule module = vk_.createShaderModule(spirv, "mesh");

    const std::array stages{
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eVertex,   .module = *module, .pName = "vertMain" },
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eFragment, .module = *module, .pName = "fragMain" },
    };
    const vk::VertexInputBindingDescription vertexBinding{
        .binding = 0, .stride = sizeof(Vertex), .inputRate = vk::VertexInputRate::eVertex };
    const std::array vertexAttributes{
        vk::VertexInputAttributeDescription{ .location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat,
                                             .offset = offsetof(Vertex, position) },
        vk::VertexInputAttributeDescription{ .location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat,
                                             .offset = offsetof(Vertex, normal) },
        vk::VertexInputAttributeDescription{ .location = 2, .binding = 0, .format = vk::Format::eR32G32B32Sfloat,
                                             .offset = offsetof(Vertex, color) },
    };
    const vk::PipelineVertexInputStateCreateInfo vertexInput{
        .vertexBindingDescriptionCount   = 1, .pVertexBindingDescriptions = &vertexBinding,
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexAttributes.size()),
        .pVertexAttributeDescriptions    = vertexAttributes.data() };
    const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{ .topology = vk::PrimitiveTopology::eTriangleList };
    const vk::PipelineViewportStateCreateInfo      viewportState{ .viewportCount = 1, .scissorCount = 1 };
    // projection 에서 y 를 뒤집으므로 바깥에서 반시계인 면이 화면에서도 반시계
    const vk::PipelineRasterizationStateCreateInfo raster{
        .polygonMode = vk::PolygonMode::eFill, .cullMode = vk::CullModeFlagBits::eBack,
        .frontFace = vk::FrontFace::eCounterClockwise, .lineWidth = 1.0f };
    const vk::PipelineMultisampleStateCreateInfo   multisample{ .rasterizationSamples = vk::SampleCountFlagBits::e1 };
    const vk::PipelineDepthStencilStateCreateInfo  depthStencil{
        .depthTestEnable = vk::True, .depthWriteEnable = vk::True, .depthCompareOp = vk::CompareOp::eLess };
    const vk::PipelineColorBlendAttachmentState blendAttachment{
        .blendEnable = vk::False,
        .colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG
                        | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA };
    const vk::PipelineColorBlendStateCreateInfo colorBlend{ .attachmentCount = 1, .pAttachments = &blendAttachment };
    const std::array dynamicStates{ vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    const vk::PipelineDynamicStateCreateInfo dynamicState{
        .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()), .pDynamicStates = dynamicStates.data() };

    const vk::Format colorFormat = vk_.swapchainFormat();
    const vk::PipelineRenderingCreateInfo renderingInfo{
        .colorAttachmentCount = 1, .pColorAttachmentFormats = &colorFormat, .depthAttachmentFormat = kDepthFormat };

    meshPipeline_ = vk::raii::Pipeline(device, nullptr, vk::GraphicsPipelineCreateInfo{
        .pNext               = &renderingInfo,
        .stageCount          = static_cast<uint32_t>(stages.size()),
        .pStages             = stages.data(),
        .pVertexInputState   = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState      = &viewportState,
        .pRasterizationState = &raster,
        .pMultisampleState   = &multisample,
        .pDepthStencilState  = &depthStencil,
        .pColorBlendState    = &colorBlend,
        .pDynamicState       = &dynamicState,
        .layout              = *vk_.pipelineLayout(),
    });
    vk_.setDebugName(*meshPipeline_, "mesh.pipeline");
    // module 은 파이프라인 생성 후 필요 없으므로 스코프 종료 시 파괴

    // frame 별 ModelUniform 배열. beginFrame() 이 해당 frame 의 fence 를 기다린 뒤 CPU 가 덮어쓴다.
    for (uint32_t i = 0; i < kFramesInFlight; ++i)
    {
        modelUniforms_[i] = vk_.createBuffer(sizeof(ModelUniform) * kMaxMeshDraws, vk::BufferUsageFlagBits::eStorageBuffer,
                                             vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
                                             vk::MemoryPropertyFlagBits::eDeviceLocal,
                                             std::format("mesh.modelUniforms[{}]", i));
    }
}

void Renderer::recordMeshPass(const gfx::VulkanAPI::Frame& frame, const glm::mat4& proj)
{
    namespace scope = gfx::scope;
    const vk::CommandBuffer cmd = frame.cmd;

    // 프레임의 첫 pass: color / depth 를 지우고 시작한다. 이후 pass 와 overlay 는 color 를 LOAD 로 연다.
    gfx::imageBarrier(cmd, frame.image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }, scope::Discard, scope::ColorAttachment);
    gfx::imageBarrier(cmd, *depth_, depth_.fullRange(), scope::Discard, scope::DepthAttachment);

    const vk::RenderingAttachmentInfo colorAttachment{
        .imageView   = frame.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eClear,
        .storeOp     = vk::AttachmentStoreOp::eStore,
        .clearValue  = { .color = { .float32 = kClearColor } } };
    const vk::RenderingAttachmentInfo depthAttachment{
        .imageView   = *depth_.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eClear,
        .storeOp     = vk::AttachmentStoreOp::eStore,   // splat pass 가 depth test 에 쓴다
        .clearValue  = { .depthStencil = { 1.0f, 0 } } };

    cmd.beginRendering(vk::RenderingInfo{
        .renderArea           = gfx::fullRect(frame.extent),
        .layerCount           = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments    = &colorAttachment,
        .pDepthAttachment     = &depthAttachment });

    if (!meshDraws_.empty())
    {
        const glm::mat4 viewProj = proj * view_;

        const gfx::Buffer& uniforms = modelUniforms_[frame.index];

        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *meshPipeline_);
        cmd.setViewport(0, gfx::fullViewport(frame.extent));
        cmd.setScissor(0, gfx::fullRect(frame.extent));

        for (size_t i = 0; i < meshDraws_.size(); ++i)
        {
            const MeshDraw& draw = meshDraws_[i];
            const ModelUniform object{
                .model  = draw.model,
                .normal = glm::transpose(glm::inverse(draw.model)),
            };
            const vk::DeviceSize offset = sizeof(ModelUniform) * i;
            std::memcpy(uniforms.mapped + offset, &object, sizeof(object));

            vk_.pushConstants(cmd, MeshPushConstants{ .viewProj = viewProj, .object = uniforms.address + offset });
            cmd.bindVertexBuffers(0, draw.mesh->vertexBuffer(), vk::DeviceSize{ 0 });
            cmd.bindIndexBuffer(draw.mesh->indexBuffer(), 0, vk::IndexType::eUint32);
            cmd.drawIndexed(draw.mesh->indexCount(), 1, 0, 0, 0);
        }
    }

    cmd.endRendering();
    // present 전환은 drawFrame 에서 (overlay 가 뒤에 덧그릴 수 있도록)
}

// ===========================================================================
// 3DGS pass
// ===========================================================================
void Renderer::initSplatPass()
{
    // radix sort 의 scatter 는 compute subgroup ballot 과 512 크기 scan group 에 의존한다
    const auto props = vk_.physicalDevice().getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceSubgroupProperties>();
    const auto& subgroup = props.get<vk::PhysicalDeviceSubgroupProperties>();
    constexpr vk::SubgroupFeatureFlags kNeededOps = vk::SubgroupFeatureFlagBits::eBasic | vk::SubgroupFeatureFlagBits::eBallot;
    if (!(subgroup.supportedStages & vk::ShaderStageFlagBits::eCompute) || (subgroup.supportedOperations & kNeededOps) != kNeededOps)
        throw std::runtime_error("3DGS pass needs subgroup basic + ballot operations in compute shaders");
    if (subgroup.subgroupSize < kMinSortSubgroupSize || subgroup.subgroupSize > kMaxSortSubgroupSize)
        throw std::runtime_error(std::format("3DGS radix sort needs a subgroup size in [{}, {}] (device: {})",
                                             kMinSortSubgroupSize, kMaxSortSubgroupSize, subgroup.subgroupSize));
    const vk::PhysicalDeviceLimits& limits = vk_.properties().limits;
    if (limits.maxComputeWorkGroupInvocations < kScanGroupSize || limits.maxComputeWorkGroupSize[0] < kScanGroupSize)
        throw std::runtime_error(std::format("3DGS radix sort needs compute work groups of {} invocations", kScanGroupSize));

    // ---- compute pipelines ----
    {
        const std::vector<uint32_t>  spirv  = loadSpirv(shaderPath("radix_sort.spv"));
        const vk::raii::ShaderModule module = vk_.createShaderModule(spirv, "radix_sort");
        sortHistogramPipeline_ = createComputePipeline(vk_, *module, "histogramMain", "sort.histogram");
        sortScanPipeline_      = createComputePipeline(vk_, *module, "scanMain",      "sort.scan");
        sortScatterPipeline_   = createComputePipeline(vk_, *module, "scatterMain",   "sort.scatter");
    }

    {
        const std::vector<uint32_t>  spirv  = loadSpirv(shaderPath("splat_preprocess.spv"));
        const vk::raii::ShaderModule module = vk_.createShaderModule(spirv, "splat_preprocess");
        splatPreprocessPipeline_ = createComputePipeline(vk_, *module, "preprocessMain", "splat.preprocess");
    }

    // vertex stage 가 있는 모듈에는 subgroup 연산을 두지 않는다 (MoltenVK 미지원)
    const std::vector<uint32_t>  spirv  = loadSpirv(shaderPath("splat.spv"));
    const vk::raii::ShaderModule module = vk_.createShaderModule(spirv, "splat");

    // ---- draw pipeline: 정렬된 instanced quad, vertex buffer 없음 ----
    const std::array stages{
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eVertex,   .module = *module, .pName = "vertMain" },
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eFragment, .module = *module, .pName = "fragMain" },
    };
    const vk::PipelineVertexInputStateCreateInfo   vertexInput{};
    const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{ .topology = vk::PrimitiveTopology::eTriangleList };
    const vk::PipelineViewportStateCreateInfo      viewportState{ .viewportCount = 1, .scissorCount = 1 };
    const vk::PipelineRasterizationStateCreateInfo raster{
        .polygonMode = vk::PolygonMode::eFill, .cullMode = vk::CullModeFlagBits::eNone,
        .frontFace = vk::FrontFace::eCounterClockwise, .lineWidth = 1.0f };
    const vk::PipelineMultisampleStateCreateInfo   multisample{ .rasterizationSamples = vk::SampleCountFlagBits::e1 };
    // mesh 가 가리는 splat 만 버리고, splat 끼리는 정렬 순서로 blend 하므로 depth 는 쓰지 않는다
    const vk::PipelineDepthStencilStateCreateInfo  depthStencil{
        .depthTestEnable = vk::True, .depthWriteEnable = vk::False, .depthCompareOp = vk::CompareOp::eLess };
    // premultiplied alpha "over" (뒤 → 앞)
    const vk::PipelineColorBlendAttachmentState blendAttachment{
        .blendEnable         = vk::True,
        .srcColorBlendFactor = vk::BlendFactor::eOne,
        .dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .colorBlendOp        = vk::BlendOp::eAdd,
        .srcAlphaBlendFactor = vk::BlendFactor::eOne,
        .dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .alphaBlendOp        = vk::BlendOp::eAdd,
        .colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG
                        | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA };
    const vk::PipelineColorBlendStateCreateInfo colorBlend{ .attachmentCount = 1, .pAttachments = &blendAttachment };
    const std::array dynamicStates{ vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    const vk::PipelineDynamicStateCreateInfo dynamicState{
        .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()), .pDynamicStates = dynamicStates.data() };

    const vk::Format colorFormat = vk_.swapchainFormat();
    const vk::PipelineRenderingCreateInfo renderingInfo{
        .colorAttachmentCount = 1, .pColorAttachmentFormats = &colorFormat, .depthAttachmentFormat = kDepthFormat };

    splatDrawPipeline_ = vk::raii::Pipeline(vk_.device(), nullptr, vk::GraphicsPipelineCreateInfo{
        .pNext               = &renderingInfo,
        .stageCount          = static_cast<uint32_t>(stages.size()),
        .pStages             = stages.data(),
        .pVertexInputState   = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState      = &viewportState,
        .pRasterizationState = &raster,
        .pMultisampleState   = &multisample,
        .pDepthStencilState  = &depthStencil,
        .pColorBlendState    = &colorBlend,
        .pDynamicState       = &dynamicState,
        .layout              = *vk_.pipelineLayout(),
    });
    vk_.setDebugName(*splatDrawPipeline_, "splat.draw");

    // ---- 크기가 고정된 버퍼 ----
    for (uint32_t i = 0; i < kFramesInFlight; ++i)
    {
        splatFrameUniforms_[i] = vk_.createBuffer(sizeof(SplatFrameUniform), vk::BufferUsageFlagBits::eStorageBuffer,
                                                  vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
                                                  vk::MemoryPropertyFlagBits::eDeviceLocal,
                                                  std::format("splat.frameUniforms[{}]", i));
    }
    splatDrawArgs_ = vk_.createBuffer(sizeof(vk::DrawIndirectCommand),
                                      vk::BufferUsageFlagBits::eIndirectBuffer | vk::BufferUsageFlagBits::eStorageBuffer
                                          | vk::BufferUsageFlagBits::eTransferDst,
                                      vk::MemoryPropertyFlagBits::eDeviceLocal, {}, "splat.drawArgs");
}

void Renderer::ensureSplatCapacity(uint32_t count)
{
    if (count <= splatCapacity_) return;

    // 이전 프레임이 아직 쓰고 있을 수 있다
    const auto retire = [this](gfx::Buffer& buffer) { if (buffer) vk_.retire(std::move(buffer)); };
    retire(splatProjected_);
    retire(sortHistogram_);
    retire(sortOffsets_);
    for (gfx::Buffer& b : sortKeys_)   retire(b);
    for (gfx::Buffer& b : sortValues_) retire(b);

    constexpr auto kUsage       = vk::BufferUsageFlagBits::eStorageBuffer;
    constexpr auto kDeviceLocal = vk::MemoryPropertyFlagBits::eDeviceLocal;
    const vk::DeviceSize n = count;

    splatProjected_ = vk_.createBuffer(sizeof(ProjectedSplat) * n, kUsage, kDeviceLocal, {}, "splat.projected");
    for (uint32_t i = 0; i < 2; ++i)
    {
        sortKeys_[i]   = vk_.createBuffer(sizeof(uint32_t) * n, kUsage, kDeviceLocal, {}, std::format("sort.keys[{}]", i));
        sortValues_[i] = vk_.createBuffer(sizeof(uint32_t) * n, kUsage, kDeviceLocal, {}, std::format("sort.values[{}]", i));
    }
    const vk::DeviceSize histogramSize = sizeof(uint32_t) * kRadixBins * divCeil(count, kRadixBlockSize);
    sortHistogram_ = vk_.createBuffer(histogramSize, kUsage, kDeviceLocal, {}, "sort.histogram");
    sortOffsets_   = vk_.createBuffer(histogramSize, kUsage, kDeviceLocal, {}, "sort.offsets");
    splatCapacity_ = count;
}

void Renderer::recordSplatCompute(const gfx::VulkanAPI::Frame& frame, const glm::mat4& proj)
{
    if (!splatDraw_) return;

    using S = vk::PipelineStageFlagBits2;
    using A = vk::AccessFlagBits2;
    namespace scope = gfx::scope;

    const GaussianBuffers& splats = *splatDraw_->splats;
    const uint32_t         count  = splats.count();
    ensureSplatCapacity(count);

    const vk::CommandBuffer cmd = frame.cmd;

    // ---- 프레임 uniform ----
    const float     width     = static_cast<float>(frame.extent.width);
    const float     height    = static_cast<float>(frame.extent.height);
    const float     tanY      = std::tan(glm::radians(kFovYDegrees) * 0.5f);
    const float     tanX      = tanY * width / height;
    const float     focal     = height / (2.0f * tanY);   // 정사각 pixel → fx == fy
    const glm::mat4 viewModel = view_ * splatDraw_->model;
    const glm::mat4 flipYZ    = glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, -1.0f));   // 카메라 -z 앞 → +z 앞, y 아래

    SplatFrameUniform uniform{
        .localToCamera = flipYZ * viewModel,
        .localToClip   = proj * viewModel,
        .cameraLocal   = glm::inverse(viewModel) * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f),
        .viewport      = { width, height, focal, focal },
        .frustum       = { tanX, tanY, kNearPlane, kFarPlane },
        .info          = { count, splats.shDegree(), splats.shStride(), 0u },
        .localToWorld  = splatDraw_->model,
        .worldToLocal  = glm::inverse(splatDraw_->model),
    };

    // ---- 힘 격자 업로드 + 적분 파라미터 ----
    vk::DeviceAddress gridAddress = 0;
    if (forceField_)
    {
        const ForceGrid&    grid    = *forceField_->grid;
        const SplatPhysics& physics = forceField_->physics;

        if (!grid.cells.empty())
        {
            gfx::Buffer& gridBuffer = forceGrids_[frame.index];
            const vk::DeviceSize bytes = sizeof(glm::vec4) * grid.cells.size();
            if (!gridBuffer || gridBuffer.size < bytes)
            {
                if (gridBuffer) vk_.retire(std::move(gridBuffer));
                gridBuffer = vk_.createBuffer(bytes, vk::BufferUsageFlagBits::eStorageBuffer,
                                              vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
                                              vk::MemoryPropertyFlagBits::eDeviceLocal, std::format("splat.forceGrid[{}]", frame.index));
            }
            std::memcpy(gridBuffer.mapped, grid.cells.data(), bytes);
            gridAddress = gridBuffer.address;

            uniform.gridOrigin     = glm::vec4(grid.origin, 0.0f);
            uniform.gridCellSize   = glm::vec4(grid.cellSize, 0.0f);
            uniform.gridResolution = glm::uvec4(grid.resolution, 1u);
        }

        // 프레임 간격을 kSplatSubstep 이하 조각으로 나눈다 (느린 프레임은 kMaxSplatSubsteps 까지만 따라잡음)
        const float    dt    = std::clamp(forceField_->dt, 0.0f, kSplatSubstep * kMaxSplatSubsteps);
        const uint32_t steps = std::clamp(static_cast<uint32_t>(std::ceil(dt / kSplatSubstep)), 1u, kMaxSplatSubsteps);
        uniform.response   = { physics.stiffness, physics.damping, physics.forceReduction, physics.extraDamping };
        uniform.simulation = { dt / static_cast<float>(steps), static_cast<float>(steps), physics.maxDisplacement,
                               physics.showVolumeFactor ? 1.0f : 0.0f };
    }

    const gfx::Buffer& uniformBuffer = splatFrameUniforms_[frame.index];
    std::memcpy(uniformBuffer.mapped, &uniform, sizeof(uniform));

    // ---- draw args 초기화 (instanceCount = 0) ----
    // 공유 작업 버퍼: 이전 프레임의 compute / indirect / vertex 사용이 끝난 뒤 다시 쓴다
    gfx::memoryBarrier(cmd,
        { S::eComputeShader | S::eDrawIndirect | S::eVertexShader,
          A::eShaderStorageRead | A::eShaderStorageWrite | A::eIndirectCommandRead },
        { S::eAllTransfer | S::eComputeShader, A::eTransferWrite | A::eShaderStorageRead | A::eShaderStorageWrite });

    const vk::DrawIndirectCommand initialArgs{ .vertexCount = 6, .instanceCount = 0, .firstVertex = 0, .firstInstance = 0 };
    cmd.updateBuffer<vk::DrawIndirectCommand>(*splatDrawArgs_, 0, initialArgs);
    gfx::memoryBarrier(cmd, { S::eAllTransfer, A::eTransferWrite }, scope::ComputeReadWrite);

    const vk::DeviceAddress countAddress = splatDrawArgs_.address + offsetof(VkDrawIndirectCommand, instanceCount);

    // ---- preprocess: 보이는 splat 을 압축해 projected / keys[0] / values[0] 에 기록 ----
    cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *splatPreprocessPipeline_);
    vk_.pushConstants(cmd, SplatPushConstants{
        .frame     = uniformBuffer.address,
        .gaussians = splats.splatsAddress(),
        .sh        = splats.shAddress(),
        .projected = splatProjected_.address,
        .keys      = sortKeys_[0].address,
        .values    = sortValues_[0].address,
        .drawArgs  = splatDrawArgs_.address,
        .grid      = gridAddress,
        .state     = splats.stateAddress(),
    });
    cmd.dispatch(divCeil(count, kPreprocessGroupSize), 1, 1);
    gfx::memoryBarrier(cmd, scope::ComputeReadWrite, scope::ComputeReadWrite);

    // ---- radix sort: 8 bit × 4 pass, 0 → 1 → 0 → 1 → 0 ----
    const uint32_t maxBlocks = divCeil(count, kRadixBlockSize);
    for (uint32_t pass = 0; pass < 4; ++pass)
    {
        const uint32_t src = pass & 1u;
        const uint32_t dst = src ^ 1u;
        vk_.pushConstants(cmd, RadixSortPushConstants{
            .keysIn    = sortKeys_[src].address,
            .valuesIn  = sortValues_[src].address,
            .keysOut   = sortKeys_[dst].address,
            .valuesOut = sortValues_[dst].address,
            .histogram = sortHistogram_.address,
            .offsets   = sortOffsets_.address,
            .count     = countAddress,
            .shift     = pass * 8,
        });

        cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *sortHistogramPipeline_);
        cmd.dispatch(maxBlocks, 1, 1);
        gfx::memoryBarrier(cmd, scope::ComputeReadWrite, scope::ComputeReadWrite);

        cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *sortScanPipeline_);
        cmd.dispatch(1, 1, 1);
        gfx::memoryBarrier(cmd, scope::ComputeReadWrite, scope::ComputeReadWrite);

        cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *sortScatterPipeline_);
        cmd.dispatch(maxBlocks, 1, 1);
        gfx::memoryBarrier(cmd, scope::ComputeReadWrite, scope::ComputeReadWrite);
    }

    // draw 가 drawArgs (indirect) 와 projected / values[0] (vertex) 를 읽는다
    gfx::memoryBarrier(cmd, scope::ComputeReadWrite, scope::IndirectAndVertexRead);
}

void Renderer::recordSplatDraw(const gfx::VulkanAPI::Frame& frame)
{
    if (!splatDraw_) return;

    namespace scope = gfx::scope;
    const vk::CommandBuffer cmd = frame.cmd;

    // mesh pass 의 color / depth 쓰기 뒤에 이어서 그린다
    gfx::imageBarrier(cmd, frame.image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
                      scope::ColorAttachment, scope::ColorAttachment);
    gfx::imageBarrier(cmd, *depth_, depth_.fullRange(), scope::DepthAttachment, scope::DepthAttachment);

    const vk::RenderingAttachmentInfo colorAttachment{
        .imageView   = frame.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eLoad,
        .storeOp     = vk::AttachmentStoreOp::eStore };
    const vk::RenderingAttachmentInfo depthAttachment{
        .imageView   = *depth_.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eLoad,
        .storeOp     = vk::AttachmentStoreOp::eDontCare };   // 이후 depth 를 쓰는 pass 없음

    cmd.beginRendering(vk::RenderingInfo{
        .renderArea           = gfx::fullRect(frame.extent),
        .layerCount           = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments    = &colorAttachment,
        .pDepthAttachment     = &depthAttachment });

    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *splatDrawPipeline_);
    cmd.setViewport(0, gfx::fullViewport(frame.extent));
    cmd.setScissor(0, gfx::fullRect(frame.extent));
    vk_.pushConstants(cmd, SplatPushConstants{
        .frame     = splatFrameUniforms_[frame.index].address,
        .gaussians = splatDraw_->splats->splatsAddress(),
        .sh        = splatDraw_->splats->shAddress(),
        .projected = splatProjected_.address,
        .keys      = sortKeys_[0].address,
        .values    = sortValues_[0].address,
        .drawArgs  = splatDrawArgs_.address,
        .state     = splatDraw_->splats->stateAddress(),
    });
    cmd.drawIndirect(*splatDrawArgs_, 0, 1, sizeof(vk::DrawIndirectCommand));

    cmd.endRendering();
}

} // namespace ffd
