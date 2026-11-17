//
// Created by 유범익 on 26. 11. 6..
//

#include "Renderer.hpp"

#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>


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

// basic_demo.slang 의 PushConstants 와 레이아웃 일치 (offset 0/8/12/16/20/24)
struct DemoPushConstants
{
    vk::DeviceAddress offsets;
    float             time;
    uint32_t          count;
    uint32_t          textureIndex;
    uint32_t          samplerIndex;
    float             aspect;
};

struct DemoVertex
{
    float position[2];
    float uv[2];
};

} // namespace


Renderer::Renderer(Window& window)
    : window_(&window)
    , vk_(window.handle())
{
    vk_.createSwapchain(framebufferExtent(), vk::PresentModeKHR::eFifo, kFramesInFlight);
    createSizeDependentResources();
    initDemo();

    std::cout << std::format("[renderer] swapchain {}x{} ({}), bindless images {}, samplers {}\n",
                             vk_.swapchainExtent().width, vk_.swapchainExtent().height,
                             vk::to_string(vk_.swapchainFormat()),
                             vk_.maxBindlessImages(), vk_.maxBindlessSamplers());
}

Renderer::~Renderer()
{
    vk_.waitIdle();
    // 멤버(demo_, depth_)가 vk_ 보다 나중에 선언되어 먼저 파괴된다.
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

void Renderer::drawFrame(float timeSeconds, const OverlayRecorder& overlay)
{
    if (window_->consumeResized()) needsResize_ = true;
    if (needsResize_ && !handleResize()) return;

    const std::optional<gfx::VulkanAPI::Frame> frame = vk_.beginFrame();
    if (!frame)
    {
        needsResize_ = true;   // out-of-date / suboptimal: 다음 호출에서 재생성
        return;
    }

    recordDemo(*frame, timeSeconds);
    if (overlay) recordOverlay(*frame, overlay);

    gfx::imageBarrier(frame->cmd, frame->image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
                      gfx::scope::ColorAttachment, gfx::scope::Present);
    vk_.endFrame();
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

void Renderer::render(Mesh /*mesh*/)
{
    // TODO: Mesh pass
}

void Renderer::render(Gaussian /*gaussian*/)
{
    // TODO: 3DGS pass
}

// ===========================================================================
// Basic layer smoke test
// ===========================================================================
void Renderer::initDemo()
{
    const vk::raii::Device& device = vk_.device();

    // --- shaders / pipelines ---
    const std::vector<uint32_t> spirv = loadSpirv(shaderPath("basic_demo.spv"));
    const vk::raii::ShaderModule module = vk_.createShaderModule(spirv, "basic_demo");

    demo_.compute = vk::raii::Pipeline(device, nullptr, vk::ComputePipelineCreateInfo{
        .stage  = { .stage = vk::ShaderStageFlagBits::eCompute, .module = *module, .pName = "compMain" },
        .layout = *vk_.pipelineLayout(),
    });
    vk_.setDebugName(*demo_.compute, "demo.compute");

    const std::array stages{
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eVertex,   .module = *module, .pName = "vertMain" },
        vk::PipelineShaderStageCreateInfo{ .stage = vk::ShaderStageFlagBits::eFragment, .module = *module, .pName = "fragMain" },
    };
    const vk::VertexInputBindingDescription vertexBinding{
        .binding = 0, .stride = sizeof(DemoVertex), .inputRate = vk::VertexInputRate::eVertex };
    const std::array vertexAttributes{
        vk::VertexInputAttributeDescription{ .location = 0, .binding = 0, .format = vk::Format::eR32G32Sfloat,
                                             .offset = offsetof(DemoVertex, position) },
        vk::VertexInputAttributeDescription{ .location = 1, .binding = 0, .format = vk::Format::eR32G32Sfloat,
                                             .offset = offsetof(DemoVertex, uv) },
    };
    const vk::PipelineVertexInputStateCreateInfo vertexInput{
        .vertexBindingDescriptionCount   = 1, .pVertexBindingDescriptions = &vertexBinding,
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexAttributes.size()),
        .pVertexAttributeDescriptions    = vertexAttributes.data() };
    const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{ .topology = vk::PrimitiveTopology::eTriangleList };
    const vk::PipelineViewportStateCreateInfo      viewportState{ .viewportCount = 1, .scissorCount = 1 };
    const vk::PipelineRasterizationStateCreateInfo raster{
        .polygonMode = vk::PolygonMode::eFill, .cullMode = vk::CullModeFlagBits::eNone,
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

    demo_.graphics = vk::raii::Pipeline(device, nullptr, vk::GraphicsPipelineCreateInfo{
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
    vk_.setDebugName(*demo_.graphics, "demo.graphics");
    // module 은 파이프라인 생성 후 필요 없으므로 스코프 종료 시 파괴

    // --- geometry (device-local → staging upload) ---
    const std::array<DemoVertex, 4> vertices{ {
        { { -1.f, -1.f }, { 0.f, 0.f } },
        { {  1.f, -1.f }, { 1.f, 0.f } },
        { {  1.f,  1.f }, { 1.f, 1.f } },
        { { -1.f,  1.f }, { 0.f, 1.f } },
    } };
    const std::array<uint16_t, 6> indices{ 0, 1, 2, 2, 3, 0 };

    constexpr auto kDeviceLocal = vk::MemoryPropertyFlagBits::eDeviceLocal;
    demo_.vertices = vk_.createBuffer(sizeof(vertices),
                                      vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eTransferDst,
                                      kDeviceLocal, {}, "demo.vertices");
    demo_.indices  = vk_.createBuffer(sizeof(indices),
                                      vk::BufferUsageFlagBits::eIndexBuffer | vk::BufferUsageFlagBits::eTransferDst,
                                      kDeviceLocal, {}, "demo.indices");
    vk_.uploadBuffer(demo_.vertices, 0, gfx::bytesOf(std::span<const DemoVertex>(vertices)));
    vk_.uploadBuffer(demo_.indices,  0, gfx::bytesOf(std::span<const uint16_t>(indices)));

    demo_.offsets = vk_.createBuffer(sizeof(float) * 4 * Demo::kInstanceCount, vk::BufferUsageFlagBits::eStorageBuffer,
                                     kDeviceLocal, {}, "demo.offsets");

    // --- checker texture (bindless) ---
    constexpr uint32_t kTexSize = 64;
    std::vector<uint32_t> pixels(kTexSize * kTexSize);
    for (uint32_t y = 0; y < kTexSize; ++y)
        for (uint32_t x = 0; x < kTexSize; ++x)
            pixels[y * kTexSize + x] = (((x / 8) + (y / 8)) % 2) ? 0xFFFFFFFFu : 0xFF404040u;   // RGBA8 (little-endian ABGR)

    demo_.texture = vk_.createImage(vk::ImageCreateInfo{
        .imageType   = vk::ImageType::e2D,
        .format      = vk::Format::eR8G8B8A8Unorm,
        .extent      = { kTexSize, kTexSize, 1 },
        .mipLevels   = 1,
        .arrayLayers = 1,
        .samples     = vk::SampleCountFlagBits::e1,
        .tiling      = vk::ImageTiling::eOptimal,
        .usage       = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
    }, "demo.checker");
    vk_.uploadImage(demo_.texture, gfx::bytesOf(std::span<const uint32_t>(pixels)));   // → eShaderReadOnlyOptimal
    demo_.textureIndex = vk_.registerTexture(*demo_.texture.view);

    demo_.sampler = vk::raii::Sampler(device, vk::SamplerCreateInfo{
        .magFilter = vk::Filter::eNearest, .minFilter = vk::Filter::eNearest,
        .mipmapMode = vk::SamplerMipmapMode::eNearest,
        .addressModeU = vk::SamplerAddressMode::eRepeat, .addressModeV = vk::SamplerAddressMode::eRepeat,
        .addressModeW = vk::SamplerAddressMode::eRepeat, .maxLod = vk::LodClampNone });
    vk_.setDebugName(*demo_.sampler, "demo.sampler");
    demo_.samplerIndex = vk_.registerSampler(*demo_.sampler);
}

void Renderer::recordDemo(const gfx::VulkanAPI::Frame& frame, float timeSeconds)
{
    namespace scope = gfx::scope;
    const vk::CommandBuffer cmd = frame.cmd;

    const DemoPushConstants pc{
        .offsets      = demo_.offsets.address,
        .time         = timeSeconds,
        .count        = Demo::kInstanceCount,
        .textureIndex = demo_.textureIndex,
        .samplerIndex = demo_.samplerIndex,
        .aspect       = static_cast<float>(frame.extent.width) / static_cast<float>(frame.extent.height),
    };

    // 1) compute: 인스턴스 위치 갱신 (이전 프레임의 vertex 읽기가 끝난 뒤 쓰기)
    gfx::bufferBarrier(cmd, *demo_.offsets, scope::ShaderRead, scope::ShaderReadWrite);
    cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *demo_.compute);
    vk_.pushConstants(cmd, pc);
    cmd.dispatch((Demo::kInstanceCount + 63) / 64, 1, 1);
    gfx::bufferBarrier(cmd, *demo_.offsets, scope::ShaderReadWrite, scope::ShaderRead);

    // 2) graphics
    gfx::imageBarrier(cmd, frame.image, { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 }, scope::Discard, scope::ColorAttachment);
    gfx::imageBarrier(cmd, *depth_, depth_.fullRange(), scope::Discard, scope::DepthAttachment);

    const vk::RenderingAttachmentInfo colorAttachment{
        .imageView   = frame.view,
        .imageLayout = vk::ImageLayout::eAttachmentOptimal,
        .loadOp      = vk::AttachmentLoadOp::eClear,
        .storeOp     = vk::AttachmentStoreOp::eStore,
        .clearValue  = { .color = { .float32 = std::array{ 0.02f, 0.02f, 0.05f, 1.0f } } } };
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
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *demo_.graphics);
    cmd.setViewport(0, gfx::fullViewport(frame.extent));
    cmd.setScissor(0, gfx::fullRect(frame.extent));
    cmd.bindVertexBuffers(0, *demo_.vertices, vk::DeviceSize{ 0 });
    cmd.bindIndexBuffer(*demo_.indices, 0, vk::IndexType::eUint16);
    vk_.pushConstants(cmd, pc);
    cmd.drawIndexed(6, Demo::kInstanceCount, 0, 0, 0);
    cmd.endRendering();
    // present 전환은 drawFrame 에서 (overlay 가 뒤에 덧그릴 수 있도록)
}


} // namespace ffd
