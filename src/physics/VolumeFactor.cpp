#include "VolumeFactor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "render/model/Gaussian.hpp"

namespace ffd
{

namespace
{

constexpr float kMinOpacity = 0.05f;

} // namespace

VolumeFactors computeVolumeFactors(const Gaussian& gaussian, const glm::mat4& localToWorld, const ForceGrid& layout)
{
    VolumeFactors result;
    result.perSplat.assign(gaussian.size(), 0.0f);

    const glm::uvec3 res   = layout.resolution;
    const std::size_t cells = layout.cellCount();
    if (cells == 0) return result;

    const auto& positions = gaussian.positions();
    const auto& scales    = gaussian.scales();
    const auto& opacities = gaussian.opacities();

    // model 의 scale 만큼 부피가 바뀐다
    const float volumeScale = std::abs(glm::determinant(glm::mat3(localToWorld)));
    const float cellVolume  = layout.cellSize.x * layout.cellSize.y * layout.cellSize.z;

    // world 위치 → 격자 좌표 (cell 중심이 정수)
    const auto gridCoord = [&](const glm::vec3& local)
    {
        const glm::vec3 world = glm::vec3(localToWorld * glm::vec4(local, 1.0f));
        return (world - layout.origin) / layout.cellSize - 0.5f;
    };

    // ---- 1. cell 별 점유 부피 ----
    std::vector<float> phi(cells, 0.0f);
    constexpr float kEllipsoid = 4.0f / 3.0f * 3.14159265358979f;
    for (std::size_t i = 0; i < gaussian.size(); ++i)
    {
        if (opacities[i] <= kMinOpacity) continue;
        const glm::vec3 g = gridCoord(positions[i]) + 0.5f;   // cell 인덱스 = floor
        if (glm::any(glm::lessThan(g, glm::vec3(0.0f))) || glm::any(glm::greaterThanEqual(g, glm::vec3(res)))) continue;

        const glm::vec3& s = scales[i];
        phi[layout.index(glm::uvec3(g))] += opacities[i] * kEllipsoid * s.x * s.y * s.z * volumeScale / cellVolume;
    }

    // ---- 2. 95 분위 정규화 ----
    std::vector<float> occupied;
    for (const float v : phi) if (v > 0.0f) occupied.push_back(v);
    result.occupiedRatio = static_cast<float>(occupied.size()) / static_cast<float>(cells);
    if (occupied.empty()) return result;

    const auto p95 = occupied.begin() + static_cast<std::ptrdiff_t>(0.95 * static_cast<double>(occupied.size() - 1));
    std::nth_element(occupied.begin(), p95, occupied.end());
    result.phi95 = *p95;
    for (float& v : phi) v = std::min(1.0f, v / result.phi95);

    // ---- 3. splat 별 trilinear 샘플 ----
    const glm::vec3 maxCoord = glm::vec3(res) - 1.0f;
    for (std::size_t i = 0; i < gaussian.size(); ++i)
    {
        const glm::vec3 g = gridCoord(positions[i]);
        if (glm::any(glm::lessThan(g, glm::vec3(-0.5f))) || glm::any(glm::greaterThan(g, maxCoord + 0.5f))) continue;

        const glm::vec3  c  = glm::clamp(g, glm::vec3(0.0f), maxCoord);
        const glm::uvec3 i0 = glm::uvec3(glm::floor(c));
        const glm::uvec3 i1 = glm::min(i0 + 1u, res - 1u);
        const glm::vec3  f  = c - glm::vec3(i0);
        const auto at = [&](uint32_t x, uint32_t y, uint32_t z) { return phi[layout.index({ x, y, z })]; };

        const float x00 = glm::mix(at(i0.x, i0.y, i0.z), at(i1.x, i0.y, i0.z), f.x);
        const float x10 = glm::mix(at(i0.x, i1.y, i0.z), at(i1.x, i1.y, i0.z), f.x);
        const float x01 = glm::mix(at(i0.x, i0.y, i1.z), at(i1.x, i0.y, i1.z), f.x);
        const float x11 = glm::mix(at(i0.x, i1.y, i1.z), at(i1.x, i1.y, i1.z), f.x);
        result.perSplat[i] = glm::mix(glm::mix(x00, x10, f.y), glm::mix(x01, x11, f.y), f.z);
    }
    return result;
}

} // namespace ffd
