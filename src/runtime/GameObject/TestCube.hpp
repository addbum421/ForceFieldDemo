#ifndef FORCEFIELDDEMO_TESTCUBE_HPP
#define FORCEFIELDDEMO_TESTCUBE_HPP

#include "GameObject.hpp"
#include "scene/Scene.hpp"

namespace ffd
{

// 렌더링 확인용 회전 cube (원점). 회전 속도는 EditorPage 에서 읽는다.
class TestCube final : public GameObject
{
public:
    using GameObject::GameObject;

    void init() override;
    void tick(const FrameContext& frame) override;

private:
    Scene::Handle<Mesh>      mesh_;
    Scene::Handle<Transform> transform_;

    float angle_ = 0.0f;   // 속도를 바꿔도 튀지 않도록 누적
};

} // namespace ffd

#endif //FORCEFIELDDEMO_TESTCUBE_HPP
