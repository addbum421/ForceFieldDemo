#ifndef FORCEFIELDDEMO_SPLATCLOUD_HPP
#define FORCEFIELDDEMO_SPLATCLOUD_HPP

#include <filesystem>

#include "GameObject.hpp"
#include "scene/Scene.hpp"

namespace ffd
{

// 3DGS PLY 를 읽어 Scene storage 에 Gaussian (CPU) 과 GaussianBuffers (GPU) 로 올리고 매 프레임 그린다.
// 로드 시 PhysicsManager 격자 영역으로 splat 별 volume factor 를 계산해 함께 올린다 (이후 영역을 바꿔도 다시 계산하지 않음).
// 로딩 실패 (파일 없음 등) 는 로그만 남기고 빈 오브젝트로 남는다.
class SplatCloud final : public GameObject
{
public:
    SplatCloud(const AppContext& ctx, std::filesystem::path path);

    void init() override;
    void tick(const FrameContext& frame) override;

    [[nodiscard]] std::string_view name() const override { return "Splat cloud"; }
    void drawInspector() override;

    // 3DGS 학습 결과는 COLMAP 좌표계 (y 아래, z 앞) → x 축 180° 회전으로 y 위로
    [[nodiscard]] static Transform defaultTransform();

private:
    std::filesystem::path path_;
    bool                  visible_ = true;

    Scene::Handle<Gaussian>        gaussian_;
    Scene::Handle<GaussianBuffers> buffers_;
    Scene::Handle<Transform> transform_;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_SPLATCLOUD_HPP
