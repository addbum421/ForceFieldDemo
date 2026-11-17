#ifndef FORCEFIELDDEMO_SCENE_HPP
#define FORCEFIELDDEMO_SCENE_HPP
#include <memory>
#include <vector>

#include "Transform.hpp"
#include "general/handle_container.hpp"
#include "general/tmp/type_list.hpp"
#include "render/model/Gaussian.hpp"
#include "render/model/Mesh.hpp"
#include "runtime/GameObject/GameObject.hpp"

namespace ffd
{

namespace tag {struct transform; struct mesh; struct gaussian;}

class Scene
{

public:
    using TransformHandle = lge::HandleContainer<Transform, tag::transform>::handle_type;

    Scene() {}

    auto& getTransformContainer()   { return transforms_; }
    auto& getGaussianContainer()    { return gaussians_; }
    auto& getMeshContainer()        { return meshes_; }

private:
    lge::HandleContainer<Transform, tag::transform> transforms_;
    lge::HandleContainer<Gaussian,  tag::gaussian>  gaussians_;
    lge::HandleContainer<Mesh,      tag::mesh>      meshes_;

    std::vector<std::unique_ptr<GameObject>>        game_objects_;



}; // class Scene

} // namespace ffd

#endif //FORCEFIELDDEMO_SCENE_HPP
