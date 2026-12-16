#include "SplatCloud.hpp"

#include <chrono>
#include <exception>
#include <format>
#include <iostream>
#include <utility>

#include <glm/gtc/quaternion.hpp>

#include "imgui.h"

#include "editor/TransformEditor.hpp"
#include "physics/PhysicsManager.hpp"
#include "physics/VolumeFactor.hpp"
#include "render/Renderer.hpp"

namespace ffd
{

SplatCloud::SplatCloud(const AppContext& ctx, std::filesystem::path path)
    : GameObject(ctx), path_(std::move(path))
{
}

void SplatCloud::init()
{
    const auto start = std::chrono::steady_clock::now();
    try
    {
        gaussian_ = scene().storage().emplace<Gaussian>(Gaussian::loadPly(path_));
        const Gaussian& gaussian = *scene().storage().try_resolve(gaussian_);

        const VolumeFactors volume = computeVolumeFactors(gaussian, defaultTransform().to_matrix(), physics().grid());
        std::cout << std::format("[splat] volume factor: {:.1f}% cells occupied, phi95 {:.3f}\n",
                                 volume.occupiedRatio * 100.0f, volume.phi95);

        buffers_ = scene().storage().emplace<GaussianBuffers>(
            GaussianBuffers::create(renderer().vulkan(), gaussian, volume.perSplat, "splat"));
    }
    catch (const std::exception& e)
    {
        std::cerr << std::format("[splat] load failed: {}\n", e.what());
        return;
    }
    transform_ = scene().storage().emplace<Transform>(defaultTransform());

    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    const Gaussian& g  = *scene().storage().try_resolve(gaussian_);
    const glm::vec3 lo = g.boundsMin();
    const glm::vec3 hi = g.boundsMax();
    std::cout << std::format("[splat] {}: {} splats, SH degree {}, loaded + uploaded in {:.2f}s\n"
                             "        bounds ({:.3f}, {:.3f}, {:.3f}) - ({:.3f}, {:.3f}, {:.3f})\n",
                             path_.filename().string(), g.size(), g.shDegree(), elapsed.count(),
                             lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
}

Transform SplatCloud::defaultTransform()
{
    return Transform{ .rot = glm::angleAxis(glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f)) };
}

void SplatCloud::tick(const FrameContext& /*frame*/)
{
    if (!visible_) return;

    const auto buffers   = scene().storage().try_resolve(buffers_);
    const auto transform = scene().storage().try_resolve(transform_);
    if (!buffers || !transform) return;

    renderer().render(*buffers, transform->to_matrix());
}

void SplatCloud::drawInspector()
{
    const auto gaussian = scene().storage().try_resolve(gaussian_);
    if (!gaussian)
    {
        ImGui::TextDisabled("%s (not loaded)", path_.filename().string().c_str());
        return;
    }
    ImGui::TextDisabled("%s, %zu splats", path_.filename().string().c_str(), gaussian->size());

    ImGui::Checkbox("Visible", &visible_);
    if (const auto transform = scene().storage().try_resolve(transform_))
        editTransform(*transform, defaultTransform());
}

} // namespace ffd
