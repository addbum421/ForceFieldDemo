#ifndef FORCEFIELDDEMO_TRANSFORMEDITOR_HPP
#define FORCEFIELDDEMO_TRANSFORMEDITOR_HPP

#include "scene/Transform.hpp"

namespace ffd
{

// Transform 의 position / rotation 을 ImGui 위젯으로 편집한다. 값이 바뀌면 true.
//   position : DragFloat3
//   rotation : Euler 각 (degree, glm::eulerAngles 순서 = pitch(x), yaw(y), roll(z)) DragFloat3
// quaternion ↔ Euler 왕복으로 각이 튀지 않도록, 편집 중인 Euler 값은 ImGui state storage 에 보관하고
// rotation 이 밖에서 바뀌었을 때만 quaternion 에서 다시 계산한다.
// Reset 버튼은 defaults 의 값으로 되돌린다. 같은 창에서 여러 번 쓸 때는 ImGui::PushID 로 구분할 것.
bool editTransform(Transform& transform, const Transform& defaults = {});

} // namespace ffd

#endif //FORCEFIELDDEMO_TRANSFORMEDITOR_HPP
