//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_MESH_HPP
#define FORCEFIELDDEMO_MESH_HPP

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include <glm/glm.hpp>

#include "tiny_gltf_v3.h"

#include "render/GraphicsAPI.hpp"

namespace ffd
{

namespace gfx { class VulkanAPI; }

// mesh.slang 의 VSInput 과 레이아웃 일치 (location 0/1/2, tightly packed)
struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec3 color;
};
static_assert(std::is_trivially_copyable_v<Vertex>);
static_assert(sizeof(Vertex) == sizeof(float) * 9, "Vertex must be tightly packed");

// 오브젝트별 셰이더 데이터. 프레임별 storage buffer 에 기록되고 셰이더가 BDA 로 읽는다.
// mesh.slang 의 ModelUniform 과 레이아웃 일치.
struct ModelUniform
{
    glm::mat4 model;
    glm::mat4 normal;   // transpose(inverse(model)) — 비균등 scale 에서도 법선 보정
};
static_assert(std::is_trivially_copyable_v<ModelUniform>);

// GPU 에 올라간 정적 삼각형 mesh (uint32 index).
// GPU 가 사용 중일 수 있으므로 파괴 전에 device idle 을 보장할 것.
class Mesh
{
public:
    [[nodiscard]] static Mesh create(gfx::VulkanAPI& vk, std::span<const Vertex> vertices,
                                     std::span<const uint32_t> indices, std::string_view debugName = {});

    // TODO: glTF 로딩
    [[nodiscard]] static std::optional<Mesh> OpenAndCreate(const std::filesystem::path& /*p*/)
    {
        return std::nullopt;
    }

    [[nodiscard]] vk::Buffer vertexBuffer() const noexcept { return *vertices_; }
    [[nodiscard]] vk::Buffer indexBuffer()  const noexcept { return *indices_; }
    [[nodiscard]] uint32_t   vertexCount()  const noexcept { return vertexCount_; }
    [[nodiscard]] uint32_t   indexCount()   const noexcept { return indexCount_; }

private:
    Mesh() = default;

    gfx::Buffer vertices_;
    gfx::Buffer indices_;
    uint32_t    vertexCount_ = 0;
    uint32_t    indexCount_  = 0;
};

} // namespace ffd

#endif //FORCEFIELDDEMO_MESH_HPP
