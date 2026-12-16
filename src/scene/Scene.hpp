#ifndef FORCEFIELDDEMO_SCENE_HPP
#define FORCEFIELDDEMO_SCENE_HPP
#include <concepts>
#include <memory>
#include <utility>
#include <vector>

#include "Transform.hpp"
#include "general/handle_container_set.hpp"
#include "render/model/Gaussian.hpp"
#include "render/model/GaussianBuffers.hpp"
#include "render/model/Mesh.hpp"
#include "runtime/GameObject/GameObject.hpp"

namespace ffd
{

class Scene
{
public:
    // Scene 이 소유하는 데이터 타입 목록. 새 타입은 여기에만 추가한다.
    using Storage = lge::handle_container_set<Transform, Mesh, Gaussian, GaussianBuffers>;

    template<typename T>
    using Handle = Storage::handle_type<T>;

    Scene() = default;

    template<typename T>
    [[nodiscard]] auto& get() noexcept              { return storage_.get<T>(); }
    template<typename T>
    [[nodiscard]] const auto& get() const noexcept  { return storage_.get<T>(); }

    [[nodiscard]] Storage&       storage() noexcept       { return storage_; }
    [[nodiscard]] const Storage& storage() const noexcept { return storage_; }

    // GameObject 생성. 바로 실행되지 않고 다음 init() / tick() 끝에서 init() 이 호출된 뒤 실행 목록에 들어간다.
    // 반환 참조는 Scene 이 살아 있는 동안 유효하다.
    template<std::derived_from<GameObject> T, typename... Args>
    T& spawn(const AppContext& ctx, Args&&... args)
    {
        auto object = std::make_unique<T>(ctx, std::forward<Args>(args)...);
        T& ref = *object;
        pending_.push_back(std::move(object));
        return ref;
    }

    // init() 이 끝난 GameObject 들 (spawn 순서)
    [[nodiscard]] const std::vector<std::unique_ptr<GameObject>>& objects() const noexcept { return game_objects_; }

    // 루프 시작 전 한 번: 지금까지 spawn 된 GameObject 의 init()
    void init() { flushPending(); }
    // 매 프레임: 모든 GameObject 의 tick(), 그 동안 spawn 된 것은 끝에서 init()
    void tick(const FrameContext& frame);

private:
    void flushPending();

    Storage storage_;

    // storage_ 보다 나중에 선언 → 먼저 파괴 (GameObject 가 storage_ 의 핸들을 들고 있을 수 있음)
    std::vector<std::unique_ptr<GameObject>> game_objects_;
    std::vector<std::unique_ptr<GameObject>> pending_;   // spawn 됐지만 아직 init() 전

}; // class Scene

} // namespace ffd

#endif //FORCEFIELDDEMO_SCENE_HPP
