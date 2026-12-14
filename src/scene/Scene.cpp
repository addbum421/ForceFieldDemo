//
// Created by 유범익 on 26. 11. 6..
//

#include "Scene.hpp"

namespace ffd
{

void Scene::tick(const FrameContext& frame)
{
    // tick 중 spawn 은 pending_ 에만 쌓이므로 game_objects_ 순회는 안전하다
    for (const auto& object : game_objects_)
        object->tick(frame);

    flushPending();
}

void Scene::flushPending()
{
    // init() 안에서 또 spawn 될 수 있으므로 빌 때까지 반복
    while (!pending_.empty())
    {
        std::vector<std::unique_ptr<GameObject>> batch = std::move(pending_);
        pending_.clear();
        for (auto& object : batch)
        {
            object->init();
            game_objects_.push_back(std::move(object));
        }
    }
}

} // namespace ffd
