#include "GaussianBuffers.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "Gaussian.hpp"
#include "render/vulkan/VulkanAPI.hpp"

namespace ffd
{

namespace
{

// float → IEEE half (round to nearest even). inf/NaN 유지, 범위를 넘으면 inf, 너무 작으면 0.
uint16_t floatToHalf(float value)
{
    const uint32_t x    = std::bit_cast<uint32_t>(value);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const uint32_t bits = (x >> 23) & 0xffu;
    uint32_t       mant = x & 0x7fffffu;

    if (bits == 0xffu) return static_cast<uint16_t>(sign | 0x7c00u | (mant ? 0x200u : 0u));

    const int32_t exp = static_cast<int32_t>(bits) - 127 + 15;
    if (exp >= 31) return static_cast<uint16_t>(sign | 0x7c00u);

    if (exp <= 0)   // half denormal
    {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant |= 0x800000u;
        const uint32_t shift = static_cast<uint32_t>(14 - exp);
        uint32_t       h     = mant >> shift;
        const uint32_t rem   = mant & ((1u << shift) - 1u);
        const uint32_t half  = 1u << (shift - 1u);
        if (rem > half || (rem == half && (h & 1u))) ++h;
        return static_cast<uint16_t>(sign | h);
    }

    uint32_t       h   = (static_cast<uint32_t>(exp) << 10) | (mant >> 13);
    const uint32_t rem = mant & 0x1fffu;
    if (rem > 0x1000u || (rem == 0x1000u && (h & 1u))) ++h;   // 올림이 exponent 로 넘어가도 올바른 결과
    return static_cast<uint16_t>(sign | h);
}

constexpr std::size_t kUploadChunk = std::size_t{ 1 } << 18;   // 한 번에 올리는 splat 수 (staging 크기 제한)

} // namespace

GaussianBuffers GaussianBuffers::create(gfx::VulkanAPI& vk, const Gaussian& gaussian, std::span<const float> volumeFactors,
                                        std::string_view debugName)
{
    if (gaussian.empty())
        throw std::invalid_argument("GaussianBuffers::create(): gaussian is empty");
    if (gaussian.size() > std::numeric_limits<uint32_t>::max())
        throw std::invalid_argument("GaussianBuffers::create(): too many splats");
    if (!volumeFactors.empty() && volumeFactors.size() != gaussian.size())
        throw std::invalid_argument("GaussianBuffers::create(): volumeFactors size does not match the splat count");

    const std::string name(debugName.empty() ? "gaussian" : debugName);
    const std::size_t count     = gaussian.size();
    const std::size_t halves    = gaussian.shCoeffCount() * 3;
    const std::size_t shStride  = (halves + 1) / 2;   // uint 단위

    GaussianBuffers buffers;
    buffers.count_    = static_cast<uint32_t>(count);
    buffers.shDegree_ = gaussian.shDegree();
    buffers.shStride_ = static_cast<uint32_t>(shStride);

    constexpr auto kUsage       = vk::BufferUsageFlagBits::eStorageBuffer | vk::BufferUsageFlagBits::eTransferDst;
    constexpr auto kDeviceLocal = vk::MemoryPropertyFlagBits::eDeviceLocal;
    buffers.splats_ = vk.createBuffer(sizeof(GaussianData) * count, kUsage, kDeviceLocal, {}, name + ".splats");
    buffers.sh_     = vk.createBuffer(sizeof(uint32_t) * shStride * count, kUsage, kDeviceLocal, {}, name + ".sh");
    buffers.state_  = vk.createBuffer(sizeof(SplatState) * count, kUsage, kDeviceLocal, {}, name + ".state");
    vk.immediateSubmit([&](vk::CommandBuffer cmd) { cmd.fillBuffer(*buffers.state_, 0, vk::WholeSize, 0u); });

    const auto& positions = gaussian.positions();
    const auto& rotations = gaussian.rotations();
    const auto& scales    = gaussian.scales();
    const auto& opacities = gaussian.opacities();
    const auto& sh        = gaussian.sh();

    std::vector<GaussianData> splatChunk;
    std::vector<uint32_t>     shChunk;
    for (std::size_t base = 0; base < count; base += kUploadChunk)
    {
        const std::size_t n = std::min(kUploadChunk, count - base);
        splatChunk.resize(n);
        shChunk.assign(n * shStride, 0u);

        for (std::size_t j = 0; j < n; ++j)
        {
            const std::size_t i = base + j;
            const glm::quat&  q = rotations[i];
            splatChunk[j] = GaussianData{
                .positionOpacity = glm::vec4(positions[i], opacities[i]),
                .scale           = glm::vec4(scales[i], volumeFactors.empty() ? 0.0f : volumeFactors[i]),
                .rotation        = glm::vec4(q.w, q.x, q.y, q.z),
            };

            const float* src = sh.data() + i * halves;
            uint32_t*    dst = shChunk.data() + j * shStride;
            for (std::size_t h = 0; h < halves; ++h)
                dst[h / 2] |= static_cast<uint32_t>(floatToHalf(src[h])) << (16 * (h & 1));
        }

        vk.uploadBuffer(buffers.splats_, sizeof(GaussianData) * base, gfx::bytesOf(std::span<const GaussianData>(splatChunk)));
        vk.uploadBuffer(buffers.sh_, sizeof(uint32_t) * shStride * base, gfx::bytesOf(std::span<const uint32_t>(shChunk)));
    }
    return buffers;
}

} // namespace ffd
