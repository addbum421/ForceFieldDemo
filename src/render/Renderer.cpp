//
// Created by 유범익 on 26. 11. 6..
//

#include "Renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <stdexcept>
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

} // namespace


Renderer::Renderer(Window& window)
    : window_(&window)
    , vk_(window.handle())
    , view_(glm::lookAt(glm::vec3(2.0f, 1.6f, 2.8f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)))
{
    vk_.createSwapchain(framebufferExtent(), vk::PresentModeKHR::eFifo, kFramesInFlight);
    createSizeDependentResources();
    initMeshPass();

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
        recordMeshPass(*frame);
        if (overlay) recordOverlay(*frame, overlay);

        gfx::imageBarrier(frame->cmd, frame->image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
                          gfx::scope::ColorAttachment, gfx::scope::Present);
        vk_.endFrame();
    }

    // 그리지 못한 프레임의 등록분도 버린다 (호출자가 매 프레임 다시 등록)
    meshDraws_.clear();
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

void Renderer::render(Gaussian /*gaussian*/)
{
    // TODO: 3DGS pass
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

void Renderer::recordMeshPass(const gfx::VulkanAPI::Frame& frame)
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
        .storeOp     = vk::AttachmentStoreOp::eDontCare,
        .clearValue  = { .depthStencil = { 1.0f, 0 } } };

    cmd.beginRendering(vk::RenderingInfo{
        .renderArea           = gfx::fullRect(frame.extent),
        .layerCount           = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments    = &colorAttachment,
        .pDepthAttachment     = &depthAttachment });

    if (!meshDraws_.empty())
    {
        const float aspect = static_cast<float>(frame.extent.width) / static_cast<float>(frame.extent.height);
        glm::mat4 proj = glm::perspective(glm::radians(kFovYDegrees), aspect, kNearPlane, kFarPlane);
        proj[1][1] *= -1.0f;   // Vulkan clip space 는 y 가 아래 방향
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


} // namespace ffd
