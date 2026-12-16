#ifndef FORCEFIELDDEMO_TESTCUBE_HPP
#define FORCEFIELDDEMO_TESTCUBE_HPP

#include "GameObject.hpp"
#include "physics/PhysicsManager.hpp"
#include "scene/Scene.hpp"

namespace ffd
{

// 렌더링 확인용 cube (원점). 힘 두 개를 낸다:
//   - 빨간 면 (local +X) 의 중심에서 그 면 바깥 방향으로 부는 힘 (inspector 에서 켜고 설정)
//   - cube 중심에서 모든 방향 밖으로 미는 구 힘: 주변 풀이 밀려 눕는다 (EditorPage::cubeSphereForce 로 켬, 반경은 scale 을 따름)
// 위치 / 회전 (= 힘의 방향) 과 힘 설정은 Editor inspector 에서 편집한다.
class TestCube final : public GameObject
{
public:
    using GameObject::GameObject;

    void init() override;
    void tick(const FrameContext& frame) override;

    [[nodiscard]] std::string_view name() const override { return "Test cube"; }
    void drawInspector() override;

private:
    Scene::Handle<Mesh>      mesh_;
    Scene::Handle<Transform> transform_;

    bool        forceEnabled_ = true;
    ForceSource force_{ .type = ForceType::Fan };
    // radius 는 local 단위. 일정한 세기 구간 (0.7 R) 이 cube 모서리 (0.71) 밖까지 닿도록 1.5
    ForceSource sphere_{ .type = ForceType::Sphere, .strength = 8.0f, .radius = 1.5f };
};

} // namespace ffd

#endif //FORCEFIELDDEMO_TESTCUBE_HPP
