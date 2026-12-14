#ifndef FORCEFIELDDEMO_CAMERACONTROLLER_HPP
#define FORCEFIELDDEMO_CAMERACONTROLLER_HPP

#include <glm/glm.hpp>

#include "GameObject.hpp"

namespace ffd
{

// 자유 비행 카메라. 매 tick 에 Renderer 의 view 행렬을 갱신한다.
//   W/A/S/D              : 바라보는 방향 기준 앞/왼쪽/뒤/오른쪽 이동
//   마우스 오른쪽 버튼 드래그 : 회전 (누르는 동안 커서 숨김)
class CameraController final : public GameObject
{
public:
    CameraController(const AppContext& ctx, const glm::vec3& position, const glm::vec3& target);

    void init() override;
    void tick(const FrameContext& frame) override;

private:
    static constexpr float kMoveSpeed   = 2.5f;     // unit/s
    static constexpr float kSensitivity = 0.0025f;  // rad/pixel
    static constexpr float kMaxPitch    = glm::radians(89.0f);  // 수직을 넘지 않도록

    [[nodiscard]] glm::vec3 forward() const;

    glm::vec3 position_;
    float     yaw_   = 0.0f;   // +X 에서 +Z 쪽으로 (rad)
    float     pitch_ = 0.0f;   // 위가 + (rad)

    glm::vec2 moveInput_{ 0.0f };   // held 입력이 이번 프레임에 쌓는 (right, forward)
    bool      rotating_ = false;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_CAMERACONTROLLER_HPP
