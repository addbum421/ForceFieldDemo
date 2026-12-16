#ifndef FORCEFIELDDEMO_TESTMESH_HPP
#define FORCEFIELDDEMO_TESTMESH_HPP

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

#include "Mesh.hpp"

// 렌더링 확인용 하드코딩 mesh.
namespace ffd::test_mesh
{

inline constexpr std::size_t kFloatsPerVertex = sizeof(Vertex) / sizeof(float);

// 원점 중심, 한 변 1 인 cube. +X 면만 빨강 (TestCube 의 힘이 나오는 면), 나머지는 회색. 면마다 법선이 달라 정점 24 개.
// 면 정점 순서: 바깥에서 볼 때 반시계 (BL, BR, TR, TL)
//   position            normal              color
inline constexpr float kCubeVertices[] = {
    // +X
     0.5f, -0.5f,  0.5f,   1.0f,  0.0f,  0.0f,   0.90f, 0.30f, 0.30f,
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,   0.90f, 0.30f, 0.30f,
     0.5f,  0.5f, -0.5f,   1.0f,  0.0f,  0.0f,   0.90f, 0.30f, 0.30f,
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,   0.90f, 0.30f, 0.30f,
    // -X
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    -0.5f, -0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    -0.5f,  0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    // +Y
    -0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
     0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    // -Y
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
     0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    -0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,   0.75f, 0.75f, 0.75f,
    // +Z
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.75f, 0.75f, 0.75f,
     0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.75f, 0.75f, 0.75f,
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.75f, 0.75f, 0.75f,
    -0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,   0.75f, 0.75f, 0.75f,
    // -Z
     0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.75f, 0.75f, 0.75f,
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.75f, 0.75f, 0.75f,
    -0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.75f, 0.75f, 0.75f,
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,   0.75f, 0.75f, 0.75f,
};

inline constexpr uint32_t kCubeIndices[] = {
     0,  1,  2,   2,  3,  0,   // +X
     4,  5,  6,   6,  7,  4,   // -X
     8,  9, 10,  10, 11,  8,   // +Y
    12, 13, 14,  14, 15, 12,   // -Y
    16, 17, 18,  18, 19, 16,   // +Z
    20, 21, 22,  22, 23, 20,   // -Z
};

inline constexpr std::size_t kCubeVertexCount = std::size(kCubeVertices) / kFloatsPerVertex;
static_assert(std::size(kCubeVertices) % kFloatsPerVertex == 0);

[[nodiscard]] inline Mesh createCube(gfx::VulkanAPI& vk)
{
    const auto vertices = std::bit_cast<std::array<Vertex, kCubeVertexCount>>(kCubeVertices);
    return Mesh::create(vk, vertices, kCubeIndices, "test.cube");
}

} // namespace ffd::test_mesh

#endif //FORCEFIELDDEMO_TESTMESH_HPP
