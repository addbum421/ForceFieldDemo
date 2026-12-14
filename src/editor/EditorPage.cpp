#include "EditorPage.hpp"

#include "imgui.h"

namespace ffd
{

void EditorPage::draw()
{
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::Text("%.1f fps (%.2f ms)", io.Framerate, 1000.0f / io.Framerate);

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::SliderFloat("Move speed", &cameraMoveSpeed, 0.1f, 20.0f, "%.2f");
        ImGui::SliderFloat("Mouse sensitivity", &mouseSensitivity, 0.0005f, 0.01f, "%.4f");
    }

    if (ImGui::CollapsingHeader("Test cube", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::SliderFloat("Spin speed", &cubeSpinSpeed, -5.0f, 5.0f, "%.2f");
    }

    if (ImGui::Button("Reset to defaults")) *this = EditorPage{};
}

} // namespace ffd
