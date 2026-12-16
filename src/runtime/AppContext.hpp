#ifndef FORCEFIELDDEMO_APPCONTEXT_HPP
#define FORCEFIELDDEMO_APPCONTEXT_HPP

namespace ffd
{

class Window;
class Renderer;
class InputManager;
class Editor;
class PhysicsManager;
class Scene;

// ForceFieldApp 의 주요 모듈 참조 묶음. 모두 ForceFieldApp 이 소유하며 GameObject 보다 오래 산다.
struct AppContext
{
    Window&         window;
    Renderer&       renderer;
    InputManager&   input;
    Editor&         editor;
    PhysicsManager& physics;
    Scene&          scene;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_APPCONTEXT_HPP
