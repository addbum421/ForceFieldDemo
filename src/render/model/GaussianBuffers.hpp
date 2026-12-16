#ifndef FORCEFIELDDEMO_GAUSSIANBUFFERS_HPP
#define FORCEFIELDDEMO_GAUSSIANBUFFERS_HPP

#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include <glm/glm.hpp>

#include "render/GraphicsAPI.hpp"

namespace ffd
{

namespace gfx { class VulkanAPI; }
class Gaussian;

// splat 하나의 GPU 데이터. splat_common.slangh 의 GaussianData 와 레이아웃 일치.
struct GaussianData
{
    glm::vec4 positionOpacity;   // xyz = position (local), w = opacity (sigmoid 적용됨)
    glm::vec4 scale;             // xyz = scale (exp 적용됨), w = volume factor V (physics/VolumeFactor.hpp)
    glm::vec4 rotation;          // 정규화된 quaternion (w, x, y, z)
};
static_assert(std::is_trivially_copyable_v<GaussianData>);
static_assert(sizeof(GaussianData) == 48);

// splat 하나의 시뮬레이션 상태 (정지 위치 기준, local 공간). splat_common.slangh 의 SplatState 와 레이아웃 일치.
struct SplatState
{
    glm::vec4 displacement;   // xyz
    glm::vec4 velocity;       // xyz
};
static_assert(sizeof(SplatState) == 32);

// GPU 에 올라간 Gaussian (정적, device-local storage buffer, BDA 로 접근).
//   splats : GaussianData[count]
//   sh     : splat 마다 shStride() 개의 uint. 계수 k 의 채널 c 는 half 인덱스 k * 3 + c
//            (uint 하나에 half 2 개, 낮은 16 bit 가 먼저)
//   state  : SplatState[count], 0 으로 시작. splat preprocess 가 매 프레임 적분해 덮어쓴다
// GPU 가 사용 중일 수 있으므로 파괴 전에 device idle 을 보장할 것.
class GaussianBuffers
{
public:
    // volumeFactors 는 splat 별 V (비어 있으면 0)
    [[nodiscard]] static GaussianBuffers create(gfx::VulkanAPI& vk, const Gaussian& gaussian,
                                                std::span<const float> volumeFactors = {},
                                                std::string_view debugName = {});

    [[nodiscard]] uint32_t          count()     const noexcept { return count_; }
    [[nodiscard]] uint32_t          shDegree()  const noexcept { return shDegree_; }
    [[nodiscard]] uint32_t          shStride()  const noexcept { return shStride_; }
    [[nodiscard]] vk::DeviceAddress splatsAddress() const noexcept { return splats_.address; }
    [[nodiscard]] vk::DeviceAddress shAddress()     const noexcept { return sh_.address; }
    [[nodiscard]] vk::DeviceAddress stateAddress()  const noexcept { return state_.address; }

private:
    GaussianBuffers() = default;

    gfx::Buffer splats_;
    gfx::Buffer sh_;
    gfx::Buffer state_;
    uint32_t    count_    = 0;
    uint32_t    shDegree_ = 0;
    uint32_t    shStride_ = 0;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_GAUSSIANBUFFERS_HPP
