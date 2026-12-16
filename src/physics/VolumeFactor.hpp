#ifndef FORCEFIELDDEMO_VOLUMEFACTOR_HPP
#define FORCEFIELDDEMO_VOLUMEFACTOR_HPP

#include <vector>

#include <glm/glm.hpp>

#include "physics/ForceGrid.hpp"

namespace ffd
{

class Gaussian;

// splat 별 volume factor V (0..1): 주변이 얼마나 꽉 차 있는가. 로드 시 한 번 계산한다.
//   1. layout 격자의 cell 마다 점유 부피 φ = Σ α · 4/3 π s1 s2 s3 / cell 부피   (중심이 cell 안인 splat, α > 0.05)
//   2. V_cell = min(1, φ / φ95)   (φ95 = 점유된 cell 들의 95 분위)
//   3. splat 의 V = V_cell 를 정지 위치에서 trilinear 샘플 (격자 밖은 0)
// 위치는 localToWorld 로 변환해서 layout (world) 격자에 넣는다.
struct VolumeFactors
{
    std::vector<float> perSplat;
    float              occupiedRatio = 0.0f;   // 점유 cell 비율
    float              phi95         = 0.0f;
};

[[nodiscard]] VolumeFactors computeVolumeFactors(const Gaussian& gaussian, const glm::mat4& localToWorld,
                                                 const ForceGrid& layout);

} // namespace ffd

#endif //FORCEFIELDDEMO_VOLUMEFACTOR_HPP
