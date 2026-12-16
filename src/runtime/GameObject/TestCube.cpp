#include "TestCube.hpp"

#include <glm/gtc/quaternion.hpp>

#include "imgui.h"

#include "editor/Editor.hpp"
#include "editor/TransformEditor.hpp"
#include "render/Renderer.hpp"
#include "render/model/TestMesh.hpp"

namespace ffd
{

void TestCube::init()
{
    mesh_      = scene().storage().emplace<Mesh>(test_mesh::createCube(renderer().vulkan()));
    transform_ = scene().storage().emplace<Transform>();
}

void TestCube::tick(const FrameContext& /*frame*/)
{
    const auto mesh      = scene().storage().try_resolve(mesh_);
    const auto transform = scene().storage().try_resolve(transform_);
    if (!mesh || !transform) return;

    renderer().render(*mesh, transform->to_matrix());

    if (forceEnabled_)
    {
        // 빨간 면 = local +X 면 (중심 local (0.5, 0, 0))
        ForceSource force = force_;
        force.direction = glm::normalize(transform->rot * glm::vec3(1.0f, 0.0f, 0.0f));
        force.position  = glm::vec3(transform->to_matrix() * glm::vec4(0.5f, 0.0f, 0.0f, 1.0f));
        physics().addForce(force);
    }

    if (editor().page().cubeSphereForce)
    {
        ForceSource sphere = sphere_;
        sphere.position = transform->pos;
        sphere.radius   = sphere_.radius * glm::max(transform->scale.x, glm::max(transform->scale.y, transform->scale.z));
        physics().addForce(sphere);
    }
}

void TestCube::drawInspector()
{
    if (const auto transform = scene().storage().try_resolve(transform_))
        editTransform(*transform);

    ImGui::SeparatorText("Wind (red face)");
    ImGui::PushID("Wind");
    ImGui::Checkbox("Enabled", &forceEnabled_);
    ImGui::SliderFloat("Strength", &force_.strength, 0.0f, 20.0f, "%.1f");
    ImGui::SliderFloat("Cone", &force_.coneDegrees, 1.0f, 89.0f, "%.0f°");
    ImGui::SliderFloat("Gust", &force_.gust, 0.0f, 1.0f, "%.2f");
    ImGui::PopID();

    ImGui::SeparatorText("Sphere (push out)");
    ImGui::PushID("Sphere");
    ImGui::SliderFloat("Strength", &sphere_.strength, 0.0f, 30.0f, "%.1f");
    ImGui::SliderFloat("Radius", &sphere_.radius, 0.1f, 3.0f, "%.2f");
    ImGui::PopID();
}

} // namespace ffd
