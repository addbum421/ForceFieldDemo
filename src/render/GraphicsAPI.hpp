#ifndef FORCEFIELDDEMO_GRAPHICSAPI_HPP
#define FORCEFIELDDEMO_GRAPHICSAPI_HPP

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <type_traits>

#include <vulkan/vulkan_raii.hpp>

// ---------------------------------------------------------------------------
// Rendering basic layer — Vulkan 1.3 를 직접 사용하는 공용 타입/헬퍼.
//
//   * 추상화 계층 없이 vk:: 타입을 그대로 쓴다. 리소스는 vk::raii 객체로 소유한다.
//   * 컨텍스트(instance/device/swapchain/frame/bindless/upload)는 vulkan/VulkanAPI.hpp.
//
// 바인딩 모델 (bindless):
//   * 모든 파이프라인이 VulkanAPI::pipelineLayout() 하나를 공유한다.
//       - set 0, binding 0 : Texture2D    gTextures[]        (registerTexture)
//       - set 0, binding 1 : RWTexture2D  gStorageImages[]   (registerStorageImage)
//       - set 0, binding 2 : SamplerState gSamplers[]        (registerSampler)
//       - push constant    : kMaxPushConstantSize 바이트, vk::ShaderStageFlagBits::eAll
//   * 버퍼는 Buffer::address(BDA)를 push constant 로 넘겨 셰이더에서 포인터로 접근한다.
//
// 동기화 / 수명:
//   * barrier 는 vk::ImageMemoryBarrier2 / vk::BufferMemoryBarrier2 (sync2) 로 직접 기록한다.
//     아래 imageBarrier()/bufferBarrier() 는 단일 barrier 기록을 줄여 쓰는 헬퍼일 뿐이다.
//   * GPU 가 아직 쓰고 있을 수 있는 객체는 VulkanAPI::retire(std::move(obj)) 로 넘기면
//     in-flight 프레임이 모두 끝난 뒤 파괴된다.
// ---------------------------------------------------------------------------

namespace ffd::gfx
{

inline constexpr uint32_t kMaxPushConstantSize  = 128;   // Vulkan 이 보장하는 최소값
inline constexpr uint32_t kInvalidBindlessIndex = std::numeric_limits<uint32_t>::max();

inline constexpr uint32_t kBindlessSet           = 0;
inline constexpr uint32_t kBindingSampledImages  = 0;
inline constexpr uint32_t kBindingStorageImages  = 1;
inline constexpr uint32_t kBindingSamplers       = 2;

// 전용 메모리에 바인딩된 버퍼. host-visible 이면 영구 매핑된다.
struct Buffer
{
    vk::raii::DeviceMemory memory  = nullptr;
    vk::raii::Buffer       buffer  = nullptr;
    vk::DeviceSize         size    = 0;
    vk::DeviceAddress      address = 0;         // eShaderDeviceAddress 로 항상 생성
    std::byte*             mapped  = nullptr;   // device-local 전용이면 nullptr

    [[nodiscard]] vk::Buffer           operator*() const noexcept { return *buffer; }
    [[nodiscard]] explicit             operator bool() const noexcept { return *buffer != vk::Buffer{}; }
    [[nodiscard]] std::span<std::byte> mappedSpan() const noexcept
    {
        return mapped ? std::span<std::byte>(mapped, static_cast<size_t>(size)) : std::span<std::byte>{};
    }
};

// 전용 메모리 + 기본 뷰(전체 mip/layer)를 가진 이미지.
struct Image
{
    vk::raii::DeviceMemory memory = nullptr;
    vk::raii::Image        image  = nullptr;
    vk::raii::ImageView    view   = nullptr;
    vk::Format             format = vk::Format::eUndefined;
    vk::Extent3D           extent{};
    vk::ImageAspectFlags   aspect{};
    uint32_t               mipLevels   = 1;
    uint32_t               arrayLayers = 1;

    [[nodiscard]] vk::Image operator*() const noexcept { return *image; }
    [[nodiscard]] explicit  operator bool() const noexcept { return *image != vk::Image{}; }
    [[nodiscard]] vk::ImageSubresourceRange fullRange() const noexcept
    {
        return { aspect, 0, mipLevels, 0, arrayLayers };
    }
};

[[nodiscard]] constexpr vk::ImageAspectFlags aspectOf(vk::Format format) noexcept
{
    switch (format)
    {
    case vk::Format::eD16Unorm:
    case vk::Format::eX8D24UnormPack32:
    case vk::Format::eD32Sfloat:         return vk::ImageAspectFlagBits::eDepth;
    case vk::Format::eS8Uint:            return vk::ImageAspectFlagBits::eStencil;
    case vk::Format::eD16UnormS8Uint:
    case vk::Format::eD24UnormS8Uint:
    case vk::Format::eD32SfloatS8Uint:   return vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil;
    default:                             return vk::ImageAspectFlagBits::eColor;
    }
}

[[nodiscard]] constexpr vk::Viewport fullViewport(vk::Extent2D e) noexcept
{
    return { 0.0f, 0.0f, static_cast<float>(e.width), static_cast<float>(e.height), 0.0f, 1.0f };
}
[[nodiscard]] constexpr vk::Rect2D fullRect(vk::Extent2D e) noexcept { return { { 0, 0 }, e }; }

// ---------------------------------------------------------------------------
// Barrier helpers (synchronization2)
// ---------------------------------------------------------------------------
struct BarrierScope
{
    vk::PipelineStageFlags2 stage  = vk::PipelineStageFlagBits2::eNone;
    vk::AccessFlags2        access = vk::AccessFlagBits2::eNone;
    vk::ImageLayout         layout = vk::ImageLayout::eUndefined;   // 버퍼 barrier 에서는 무시
};

inline void imageBarrier(vk::CommandBuffer cmd, vk::Image image, const vk::ImageSubresourceRange& range,
                         const BarrierScope& src, const BarrierScope& dst)
{
    const vk::ImageMemoryBarrier2 barrier{
        .srcStageMask = src.stage, .srcAccessMask = src.access,
        .dstStageMask = dst.stage, .dstAccessMask = dst.access,
        .oldLayout = src.layout, .newLayout = dst.layout,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored, .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = image, .subresourceRange = range };
    cmd.pipelineBarrier2(vk::DependencyInfo{ .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier });
}

inline void bufferBarrier(vk::CommandBuffer cmd, vk::Buffer buffer, const BarrierScope& src, const BarrierScope& dst,
                          vk::DeviceSize offset = 0, vk::DeviceSize size = vk::WholeSize)
{
    const vk::BufferMemoryBarrier2 barrier{
        .srcStageMask = src.stage, .srcAccessMask = src.access,
        .dstStageMask = dst.stage, .dstAccessMask = dst.access,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored, .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .buffer = buffer, .offset = offset, .size = size };
    cmd.pipelineBarrier2(vk::DependencyInfo{ .bufferMemoryBarrierCount = 1, .pBufferMemoryBarriers = &barrier });
}

// 리소스를 지정하지 않는 전역 memory barrier (layout 은 무시)
inline void memoryBarrier(vk::CommandBuffer cmd, const BarrierScope& src, const BarrierScope& dst)
{
    const vk::MemoryBarrier2 barrier{
        .srcStageMask = src.stage, .srcAccessMask = src.access,
        .dstStageMask = dst.stage, .dstAccessMask = dst.access };
    cmd.pipelineBarrier2(vk::DependencyInfo{ .memoryBarrierCount = 1, .pMemoryBarriers = &barrier });
}

// 자주 쓰는 scope 프리셋
namespace scope
{
using S = vk::PipelineStageFlagBits2;
using A = vk::AccessFlagBits2;
using L = vk::ImageLayout;

inline constexpr vk::PipelineStageFlags2 kAllShaders = S::eVertexShader | S::eFragmentShader | S::eComputeShader;

// 이전 내용을 버리는 source. layout transition 도 쓰기이므로 이전 쓰기를 기다린다
// (AllCommands 라서 swapchain acquire 세마포어 대기와도 dependency chain 을 이룬다).
inline constexpr BarrierScope Discard         { S::eAllCommands, A::eMemoryWrite, L::eUndefined };
inline constexpr BarrierScope ColorAttachment { S::eColorAttachmentOutput, A::eColorAttachmentRead | A::eColorAttachmentWrite, L::eAttachmentOptimal };
inline constexpr BarrierScope DepthAttachment { S::eEarlyFragmentTests | S::eLateFragmentTests,
                                                A::eDepthStencilAttachmentRead | A::eDepthStencilAttachmentWrite, L::eAttachmentOptimal };
inline constexpr BarrierScope Present         { S::eNone, A::eNone, L::ePresentSrcKHR };
inline constexpr BarrierScope ShaderRead      { kAllShaders, A::eShaderRead, L::eShaderReadOnlyOptimal };
inline constexpr BarrierScope ShaderReadWrite { kAllShaders, A::eShaderRead | A::eShaderWrite, L::eGeneral };
inline constexpr BarrierScope TransferSrc     { S::eAllTransfer, A::eTransferRead,  L::eTransferSrcOptimal };
inline constexpr BarrierScope TransferDst     { S::eAllTransfer, A::eTransferWrite, L::eTransferDstOptimal };
// 버퍼용 (memoryBarrier / bufferBarrier)
inline constexpr BarrierScope ComputeReadWrite { S::eComputeShader, A::eShaderStorageRead | A::eShaderStorageWrite };
inline constexpr BarrierScope IndirectAndVertexRead { S::eDrawIndirect | S::eVertexShader,
                                                      A::eIndirectCommandRead | A::eShaderStorageRead };
} // namespace scope

// ---------------------------------------------------------------------------
// Byte helpers (push constant / upload)
// ---------------------------------------------------------------------------
template <typename T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] std::span<const std::byte> bytesOf(const T& value) noexcept
{
    return std::as_bytes(std::span<const T, 1>(&value, 1));
}

template <typename T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] std::span<const std::byte> bytesOf(std::span<const T> values) noexcept
{
    return std::as_bytes(values);
}

} // namespace ffd::gfx

#endif //FORCEFIELDDEMO_GRAPHICSAPI_HPP
