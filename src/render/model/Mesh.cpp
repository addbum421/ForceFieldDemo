//
// Created by 유범익 on 26. 11. 6..
//

#include "Mesh.hpp"

#include <format>
#include <stdexcept>
#include <string>

#include "render/vulkan/VulkanAPI.hpp"

namespace ffd
{

Mesh Mesh::create(gfx::VulkanAPI& vk, std::span<const Vertex> vertices, std::span<const uint32_t> indices,
                  std::string_view debugName)
{
    if (vertices.empty() || indices.empty())
        throw std::invalid_argument("Mesh::create(): vertices and indices must not be empty");
    if (indices.size() % 3 != 0)
        throw std::invalid_argument(std::format("Mesh::create(): index count {} is not a multiple of 3", indices.size()));
    for (const uint32_t i : indices)
        if (i >= vertices.size())
            throw std::invalid_argument(std::format("Mesh::create(): index {} out of range ({} vertices)", i, vertices.size()));

    const std::string name(debugName.empty() ? "mesh" : debugName);
    constexpr auto kDeviceLocal = vk::MemoryPropertyFlagBits::eDeviceLocal;

    Mesh mesh;
    mesh.vertexCount_ = static_cast<uint32_t>(vertices.size());
    mesh.indexCount_  = static_cast<uint32_t>(indices.size());
    mesh.vertices_    = vk.createBuffer(vertices.size_bytes(),
                                        vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eTransferDst,
                                        kDeviceLocal, {}, name + ".vertices");
    mesh.indices_     = vk.createBuffer(indices.size_bytes(),
                                        vk::BufferUsageFlagBits::eIndexBuffer | vk::BufferUsageFlagBits::eTransferDst,
                                        kDeviceLocal, {}, name + ".indices");
    vk.uploadBuffer(mesh.vertices_, 0, gfx::bytesOf(vertices));
    vk.uploadBuffer(mesh.indices_,  0, gfx::bytesOf(indices));
    return mesh;
}

} // namespace ffd
