#ifndef FORCEFIELDDEMO_EDITORPAGE_HPP
#define FORCEFIELDDEMO_EDITORPAGE_HPP

namespace ffd
{

// Editor 창에서 보고 바꾸는 값 모음. GameObject 는 editor().page() 로 매 프레임 읽는다.
// 값을 추가할 때: 여기에 필드(기본값 포함) 추가 → EditorPage.cpp 의 draw() 에 위젯 추가.
struct EditorPage
{
    // ---- Camera ----
    float cameraMoveSpeed  = 2.5f;      // unit/s
    float mouseSensitivity = 0.0025f;   // rad/pixel

    // ---- Test cube ----
    float cubeSpinSpeed    = 0.8f;      // rad/s

    // ImGui 위젯 그리기. ImGui::Begin ~ End 사이에서 호출된다.
    void draw();
};

} // namespace ffd

#endif //FORCEFIELDDEMO_EDITORPAGE_HPP
