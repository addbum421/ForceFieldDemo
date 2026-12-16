//
// Created by 유범익 on 26. 11. 11..
//

#ifndef FORCEFIELDDEMO_GAUSSIAN_HPP
#define FORCEFIELDDEMO_GAUSSIAN_HPP

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace ffd
{

// 3D Gaussian Splatting 의 splat 집합 (CPU 측, SoA).
// 원본 3DGS 학습 결과 PLY (x y z, f_dc_*, f_rest_*, opacity, scale_*, rot_*) 를 읽고
// 저장 시점의 raw 값에 activation 을 적용해 둔다:
//   scale    = exp(scale_i)
//   opacity  = sigmoid(opacity)
//   rotation = normalize(rot_0..3)   (rot_0 = w)
// SH 계수는 activation 없이 그대로 둔다 (색 = 0.5 + SH 평가값, 렌더 시 계산).
class Gaussian
{
public:
    static constexpr uint32_t kMaxShDegree = 3;

    // 3DGS PLY 로딩. binary_little_endian 만 지원. 실패 시 std::runtime_error.
    [[nodiscard]] static Gaussian loadPly(const std::filesystem::path& path);

    [[nodiscard]] std::size_t size()  const noexcept { return positions_.size(); }
    [[nodiscard]] bool        empty() const noexcept { return positions_.empty(); }

    // SH 차수 (0..3) 와 채널당 계수 개수 (DC 포함, (degree+1)^2)
    [[nodiscard]] uint32_t shDegree()     const noexcept { return shDegree_; }
    [[nodiscard]] uint32_t shCoeffCount() const noexcept { return (shDegree_ + 1) * (shDegree_ + 1); }

    [[nodiscard]] const std::vector<glm::vec3>& positions() const noexcept { return positions_; }
    [[nodiscard]] const std::vector<glm::quat>& rotations() const noexcept { return rotations_; }
    [[nodiscard]] const std::vector<glm::vec3>& scales()    const noexcept { return scales_; }
    [[nodiscard]] const std::vector<float>&     opacities() const noexcept { return opacities_; }

    // splat i 의 계수 k (0 = DC), 채널 c 는 sh()[(i * shCoeffCount() + k) * 3 + c]
    [[nodiscard]] const std::vector<float>&     sh()        const noexcept { return sh_; }

    // position 의 AABB
    [[nodiscard]] glm::vec3 boundsMin() const noexcept { return boundsMin_; }
    [[nodiscard]] glm::vec3 boundsMax() const noexcept { return boundsMax_; }

private:
    Gaussian() = default;

    std::vector<glm::vec3> positions_;
    std::vector<glm::quat> rotations_;
    std::vector<glm::vec3> scales_;
    std::vector<float>     opacities_;
    std::vector<float>     sh_;

    uint32_t  shDegree_  = 0;
    glm::vec3 boundsMin_ { 0.0f };
    glm::vec3 boundsMax_ { 0.0f };
};

} // namespace ffd


#endif //FORCEFIELDDEMO_GAUSSIAN_HPP
