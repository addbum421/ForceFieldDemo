#ifndef FORCEFIELDDEMO_FORCEGRID_HPP
#define FORCEFIELDDEMO_FORCEGRID_HPP

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

namespace ffd
{

// 월드 공간의 균일 3D 격자. cell 마다 힘 (가속도, world unit/s²) 을 갖는다.
// cell (x, y, z) 의 중심 = origin + (x + 0.5, y + 0.5, z + 0.5) * cellSize, 인덱스 = x + res.x * (y + res.y * z).
// cells 는 vec4 (w 미사용) 라 그대로 GPU 에 올린다 (splat_common.slangh 의 grid 와 일치).
struct ForceGrid
{
    glm::uvec3             resolution{ 0 };
    glm::vec3              origin{ 0.0f };     // 최소 모서리
    glm::vec3              cellSize{ 1.0f };
    std::vector<glm::vec4> cells;

    [[nodiscard]] std::size_t cellCount() const noexcept
    {
        return static_cast<std::size_t>(resolution.x) * resolution.y * resolution.z;
    }
    [[nodiscard]] std::size_t index(glm::uvec3 c) const noexcept
    {
        return c.x + static_cast<std::size_t>(resolution.x) * (c.y + static_cast<std::size_t>(resolution.y) * c.z);
    }
    [[nodiscard]] glm::vec3 cellCenter(glm::uvec3 c) const noexcept
    {
        return origin + (glm::vec3(c) + 0.5f) * cellSize;
    }
};

// splat 이 격자 힘에 반응하는 방식. splat 마다 정지 위치 x0 기준 변위 d 와 속도 v 를 GPU 에서 적분한다
// (splat_preprocess.slang, semi-implicit Euler, kSubstep 단위):
//   a = F(x) (1 - α V) - k d - (c0 + β V) v
// V (volume factor, 0..1) 는 로드 시 splat 마다 계산한 밀집도: 조밀한 곳 (화분, 땅) 은 힘을 덜 받고 더 감쇠된다.
// 일정한 힘에서 정지 변위 = F (1 - α V) / k.
struct SplatPhysics
{
    float stiffness       = 14.0f;   // k : 정지 위치로 되돌리는 spring (질량 1)
    float damping         = 3.0f;    // c0: 기본 속도 감쇠
    float forceReduction  = 0.9f;    // α : V 에 비례해 힘을 줄임 (0 = 끔)
    float extraDamping    = 8.0f;    // β : V 에 비례한 추가 속도 감쇠
    float maxDisplacement = 0.5f;    // |d| 상한 (world unit)
    bool  showVolumeFactor = false;  // 디버그: splat 색을 V 로 칠함 (파랑 0 → 빨강 1)
};

} // namespace ffd

#endif //FORCEFIELDDEMO_FORCEGRID_HPP
