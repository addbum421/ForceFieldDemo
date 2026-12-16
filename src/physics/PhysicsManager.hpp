#ifndef FORCEFIELDDEMO_PHYSICSMANAGER_HPP
#define FORCEFIELDDEMO_PHYSICSMANAGER_HPP

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "physics/ForceGrid.hpp"

namespace ffd
{

struct FrameContext;

enum class ForceType : uint8_t
{
    Fan,           // position 에서 direction 으로 부는 원뿔 바람, 거리 감쇠 + 퍼져 나가는 돌풍
    Directional,   // direction 으로 부는 바람 + 진행하는 돌풍 (영역 제한 없음)
    Radial,        // position 에서 밖으로 (strength < 0 이면 안으로), radius 안에서만
    Vortex,        // direction 축을 도는 소용돌이, radius 안에서만
    Sphere,        // position 에서 모든 방향 밖으로 미는 구. radius 의 70% 안은 일정한 세기, 가장자리에서 0 으로
                   // (풀 위의 player / 물체가 주변을 밀어 눕히는 용도)
};

// GameObject 가 매 프레임 PhysicsManager::addForce() 로 넘기는 힘. strength 는 가속도 (unit/s²).
struct ForceSource
{
    ForceType type      = ForceType::Fan;
    glm::vec3 position  { 0.0f };               // Fan / Radial / Vortex / Sphere 중심 (world)
    glm::vec3 direction { 1.0f, 0.0f, 0.0f };   // Fan / Directional: 바람 방향, Vortex: 회전 축 (정규화)
    float     strength  = 3.0f;
    float     radius    = 8.0f;                 // Fan: 감쇠 거리 1/(1+(L/radius)²), Radial / Vortex / Sphere: 영향 반경
    float     coneDegrees = 35.0f;              // Fan 원뿔 반각

    // 돌풍 (Fan / Directional)
    float gust          = 0.35f;  // 세기를 (1 - gust) .. 1 (Fan) / 1 ± gust (Directional) 로 흔든다
    float gustFrequency = 0.35f;  // 초당 파동 수
    float gustLength    = 5.0f;   // 파장 (world unit)
};

// 힘 격자. 고정 step (kStep) 마다 cell 마다
//   cell = cell * damping + Σ force(cell 중심) * (1 - damping)
// 일정한 힘은 그 값으로 수렴하고, damping 이 1 에 가까울수록 천천히 차오르고 천천히 잦아든다 (힘이 사라지면 0 으로).
// 격자 가장자리 2 cell 은 힘을 덜 받아 경계 밖 (힘 0) 과 매끄럽게 이어진다.
class PhysicsManager
{
public:
    static constexpr float kStep     = 1.0f / 60.0f;
    static constexpr int   kMaxSteps = 4;   // 한 프레임에 따라잡는 최대 step 수 (느린 프레임에서 폭주 방지)

    struct Settings
    {
        bool       enabled    = true;    // false: 힘을 무시 (격자는 damping 으로 잦아든다)
        float      damping    = 0.95f;   // step 마다 격자 값에 곱하는 값
        glm::vec3  gridCenter { 0.0f, 0.5f, 0.0f };
        glm::vec3  gridSize   { 8.0f, 3.0f, 8.0f };
        glm::uvec3 resolution { 24, 24, 24 };
        SplatPhysics splat;
    };

    PhysicsManager();

    // 이번 프레임에 적용할 힘. 매 프레임 다시 넣어야 한다 (update() 가 비운다).
    void addForce(const ForceSource& force) { forces_.push_back(force); }

    // Scene::tick 뒤에 한 번. 쌓인 시간만큼 고정 step 을 돌고 힘 목록을 비운다.
    void update(const FrameContext& frame);

    // 격자 힘을 0 으로
    void clearGrid();

    [[nodiscard]] const ForceGrid& grid() const noexcept { return grid_; }
    [[nodiscard]] Settings&        settings() noexcept { return settings_; }
    [[nodiscard]] std::size_t      forceCount() const noexcept { return lastForceCount_; }

private:
    void syncGridLayout();   // settings 의 영역 / 해상도를 grid_ 에 반영
    void step();

    Settings                 settings_;
    ForceGrid                grid_;
    std::vector<float>       edgeWeight_;   // cell 별 힘 가중치 (가장자리 0 → 안쪽 1)
    std::vector<ForceSource> forces_;
    std::size_t              lastForceCount_ = 0;

    double accumulator_ = 0.0;
    double simTime_     = 0.0;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_PHYSICSMANAGER_HPP
