#include "TestCube.hpp"

#include <glm/gtc/quaternion.hpp>

#include "editor/Editor.hpp"
#include "render/Renderer.hpp"
#include "render/model/TestMesh.hpp"

namespace ffd
{

void TestCube::init()
{
    mesh_      = scene().storage().emplace<Mesh>(test_mesh::createCube(renderer().vulkan()));
    transform_ = scene().storage().emplace<Transform>();
}

void TestCube::tick(const FrameContext& frame)
{
    const auto mesh      = scene().storage().try_resolve(mesh_);
    const auto transform = scene().storage().try_resolve(transform_);
    if (!mesh || !transform) return;

    angle_ += editor().page().cubeSpinSpeed * static_cast<float>(frame.delta_time);
    transform->rot = glm::angleAxis(angle_, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));

    renderer().render(*mesh, transform->to_matrix());
}

} // namespace ffd
