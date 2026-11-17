#ifndef FORCEFIELDDEMO_SCENE_HPP
#define FORCEFIELDDEMO_SCENE_HPP
#include <memory>
#include <vector>

#include "Transform.hpp"
#include "general/handle_container_set.hpp"
#include "render/model/Gaussian.hpp"
#include "render/model/Mesh.hpp"
#include "runtime/GameObject/GameObject.hpp"

namespace ffd
{

class Scene
{
public:
    // Scene 이 소유하는 데이터 타입 목록. 새 타입은 여기에만 추가한다.
    using Storage = lge::handle_container_set<Transform, Mesh, Gaussian>;

    template<typename T>
    using Handle = Storage::handle_type<T>;

    Scene() = default;

    template<typename T>
    [[nodiscard]] auto& get() noexcept              { return storage_.get<T>(); }
    template<typename T>
    [[nodiscard]] const auto& get() const noexcept  { return storage_.get<T>(); }

    [[nodiscard]] Storage&       storage() noexcept       { return storage_; }
    [[nodiscard]] const Storage& storage() const noexcept { return storage_; }

private:
    Storage storage_;

    std::vector<std::unique_ptr<GameObject>> game_objects_;

}; // class Scene

} // namespace ffd

#endif //FORCEFIELDDEMO_SCENE_HPP
