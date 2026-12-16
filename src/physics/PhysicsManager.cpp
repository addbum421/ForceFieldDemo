#include "PhysicsManager.hpp"

#include <algorithm>
#include <cmath>

#include "runtime/FrameContext.hpp"

namespace ffd
{

namespace
{

constexpr float kTwoPi = 6.28318530718f;

// 원뿔 × 거리 감쇠 × 선풍기에서 멀어지는 돌풍
glm::vec3 fanWind(const ForceSource& f, const glm::vec3& p, float t)
{
    const glm::vec3 d = p - f.position;
    const float     L = glm::length(d);
    if (L < 1e-4f) return glm::vec3(0.0f);
    const glm::vec3 dHat = d / L;

    const float cosCone = std::cos(glm::radians(f.coneDegrees));
    const float cosT    = glm::dot(dHat, f.direction);
    if (cosT <= cosCone) return glm::vec3(0.0f);
    const float cone = (cosT - cosCone) / (1.0f - cosCone);

    const float range = std::max(f.radius, 1e-3f);
    const float fall  = 1.0f / (1.0f + (L / range) * (L / range));
    const float gust  = (1.0f - f.gust) + f.gust * std::sin(kTwoPi * (f.gustFrequency * t - L / f.gustLength));

    return f.strength * cone * fall * gust * glm::normalize(0.85f * f.direction + 0.15f * dHat);
}

glm::vec3 directionalWind(const ForceSource& f, const glm::vec3& p, float t)
{
    const glm::vec3 dir  = f.direction;
    glm::vec3       side = glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f));
    side = glm::dot(side, side) > 1e-6f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);

    // 바람 방향으로 진행하는 파동 몇 개를 겹쳐 규칙성이 덜 보이는 돌풍을 만든다
    const float along  = glm::dot(p, dir) / f.gustLength;
    const float across = glm::dot(p, side) / f.gustLength;
    const float ft     = f.gustFrequency * t;
    const float wave = 0.55f * std::sin(kTwoPi * (along - ft))
                     + 0.30f * std::sin(kTwoPi * (0.61f * along + 0.83f * across - 1.37f * ft) + 1.7f)
                     + 0.15f * std::sin(kTwoPi * (1.93f * along - 0.71f * across - 2.11f * ft) + 4.1f);
    const float sway = std::sin(kTwoPi * (0.77f * across + 0.40f * along - 0.90f * ft) + 2.3f);

    return f.strength * ((1.0f + f.gust * wave) * dir + 0.25f * f.gust * sway * side);
}

// 반경 안에서 (1 - r/R)² 로 줄어드는 가중치
float falloff(float r, float radius)
{
    if (radius <= 0.0f || r >= radius) return 0.0f;
    const float x = 1.0f - r / radius;
    return x * x;
}

glm::vec3 evaluate(const ForceSource& f, const glm::vec3& p, float t)
{
    switch (f.type)
    {
    case ForceType::Fan:
        return fanWind(f, p, t);

    case ForceType::Directional:
        return directionalWind(f, p, t);

    case ForceType::Radial:
    {
        const glm::vec3 d = p - f.position;
        const float     r = glm::length(d);
        if (r < 1e-4f) return glm::vec3(0.0f);
        return f.strength * falloff(r, f.radius) * (d / r);
    }

    case ForceType::Vortex:
    {
        const glm::vec3 d      = p - f.position;
        const glm::vec3 radial = d - f.direction * glm::dot(d, f.direction);
        const float     r      = glm::length(radial);
        if (r < 1e-4f) return glm::vec3(0.0f);
        const float core = std::min(r / (0.2f * f.radius), 1.0f);   // 중심은 0 으로 (특이점 방지)
        return f.strength * falloff(r, f.radius) * core * glm::cross(f.direction, radial / r);
    }

    case ForceType::Sphere:
    {
        const glm::vec3 d = p - f.position;
        const float     r = glm::length(d);
        if (r < 1e-4f || r >= f.radius) return glm::vec3(0.0f);   // 중심은 방향이 없어 0
        const float edge = 1.0f - glm::smoothstep(0.7f * f.radius, f.radius, r);
        return f.strength * edge * (d / r);
    }
    }
    return glm::vec3(0.0f);
}

} // namespace

PhysicsManager::PhysicsManager()
{
    syncGridLayout();
}

void PhysicsManager::update(const FrameContext& frame)
{
    syncGridLayout();

    accumulator_ = std::min(accumulator_ + frame.delta_time, static_cast<double>(kStep) * kMaxSteps);
    while (accumulator_ >= kStep)
    {
        step();
        accumulator_ -= kStep;
        simTime_     += kStep;
    }

    lastForceCount_ = forces_.size();
    forces_.clear();
}

void PhysicsManager::clearGrid()
{
    std::fill(grid_.cells.begin(), grid_.cells.end(), glm::vec4(0.0f));
}

void PhysicsManager::syncGridLayout()
{
    const glm::uvec3 res = glm::max(settings_.resolution, glm::uvec3(2));
    grid_.origin   = settings_.gridCenter - 0.5f * settings_.gridSize;
    grid_.cellSize = settings_.gridSize / glm::vec3(res);

    if (res == grid_.resolution) return;

    // 해상도가 바뀌면 격자를 새로 만든다 (바람은 0 부터)
    grid_.resolution = res;
    grid_.cells.assign(static_cast<std::size_t>(res.x) * res.y * res.z, glm::vec4(0.0f));

    // 가장자리에서 2 cell 안쪽까지 0 → 1
    const auto axisWeight = [](uint32_t i, uint32_t n)
    {
        const uint32_t d = std::min(i, n - 1 - i);
        return std::min(static_cast<float>(d) * 0.5f, 1.0f);
    };
    edgeWeight_.resize(grid_.cells.size());
    for (uint32_t z = 0; z < res.z; ++z)
        for (uint32_t y = 0; y < res.y; ++y)
            for (uint32_t x = 0; x < res.x; ++x)
                edgeWeight_[grid_.index({ x, y, z })] = axisWeight(x, res.x) * axisWeight(y, res.y) * axisWeight(z, res.z);
}

void PhysicsManager::step()
{
    const float damping = std::clamp(settings_.damping, 0.0f, 1.0f);
    const bool  inject  = settings_.enabled && !forces_.empty();
    const float time    = static_cast<float>(simTime_);
    const glm::uvec3 res = grid_.resolution;

    for (uint32_t z = 0; z < res.z; ++z)
        for (uint32_t y = 0; y < res.y; ++y)
            for (uint32_t x = 0; x < res.x; ++x)
            {
                const std::size_t i = grid_.index({ x, y, z });
                glm::vec3 v = glm::vec3(grid_.cells[i]) * damping;

                if (inject && edgeWeight_[i] > 0.0f)
                {
                    const glm::vec3 p = grid_.cellCenter({ x, y, z });
                    glm::vec3 force(0.0f);
                    for (const ForceSource& f : forces_) force += evaluate(f, p, time);
                    v += edgeWeight_[i] * (1.0f - damping) * force;
                }
                grid_.cells[i] = glm::vec4(v, 0.0f);
            }
}

} // namespace ffd
