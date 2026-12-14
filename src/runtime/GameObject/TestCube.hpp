#ifndef FORCEFIELDDEMO_TESTCUBE_HPP
#define FORCEFIELDDEMO_TESTCUBE_HPP

#include "GameObject.hpp"
#include "scene/Scene.hpp"

namespace ffd
{

// 렌더링 확인용 회전 cube (원점).
class TestCube final : public GameObject
{
public:
    using GameObject::GameObject;

    void init() override;
    void tick(const FrameContext& frame) override;

private:
    static constexpr float kSpinSpeed = 0.8f;   // rad/s

    Scene::Handle<Mesh>      mesh_;
    Scene::Handle<Transform> transform_;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_TESTCUBE_HPP
