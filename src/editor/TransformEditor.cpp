#include "TransformEditor.hpp"

#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "imgui.h"

namespace ffd
{

namespace
{

// 캐시된 Euler 각과 그 값을 만든 quaternion. ImGui state storage 의 float 7 개 + bool 1 개.
struct RotationCache
{
    float* euler[3];   // degree
    float* quat[4];    // w, x, y, z
    bool*  valid;

    RotationCache()
    {
        ImGuiStorage* storage = ImGui::GetStateStorage();
        for (int i = 0; i < 3; ++i) euler[i] = storage->GetFloatRef(ImGui::GetID(i));
        for (int i = 0; i < 4; ++i) quat[i]  = storage->GetFloatRef(ImGui::GetID(3 + i));
        valid = storage->GetBoolRef(ImGui::GetID(7), false);
    }

    [[nodiscard]] glm::quat cachedQuat() const { return { *quat[0], *quat[1], *quat[2], *quat[3] }; }

    void store(const glm::vec3& eulerDegrees, const glm::quat& q)
    {
        for (int i = 0; i < 3; ++i) *euler[i] = eulerDegrees[i];
        *quat[0] = q.w; *quat[1] = q.x; *quat[2] = q.y; *quat[3] = q.z;
        *valid = true;
    }
};

// q 와 -q 는 같은 회전
bool sameRotation(const glm::quat& a, const glm::quat& b)
{
    return std::abs(glm::dot(a, b)) > 1.0f - 1e-6f;
}

} // namespace

bool editTransform(Transform& transform, const Transform& defaults)
{
    bool changed = false;

    changed |= ImGui::DragFloat3("Position", &transform.pos.x, 0.01f, 0.0f, 0.0f, "%.3f");

    ImGui::PushID("RotationCache");
    RotationCache cache;
    ImGui::PopID();

    if (!*cache.valid || !sameRotation(cache.cachedQuat(), transform.rot))
        cache.store(glm::degrees(glm::eulerAngles(transform.rot)) + 0.0f, transform.rot);   // + 0 : -0.0 → 0.0 표시

    float euler[3] = { *cache.euler[0], *cache.euler[1], *cache.euler[2] };
    if (ImGui::DragFloat3("Rotation", euler, 0.5f, 0.0f, 0.0f, "%.1f°"))
    {
        const glm::vec3 degrees(euler[0], euler[1], euler[2]);
        transform.rot = glm::normalize(glm::quat(glm::radians(degrees)));
        cache.store(degrees, transform.rot);
        changed = true;
    }

    if (ImGui::Button("Reset position")) { transform.pos = defaults.pos; changed = true; }
    ImGui::SameLine();
    if (ImGui::Button("Reset rotation")) { transform.rot = defaults.rot; changed = true; }

    return changed;
}

} // namespace ffd
