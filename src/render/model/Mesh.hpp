//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_MESH_HPP
#define FORCEFIELDDEMO_MESH_HPP

#include <optional>
#include <filesystem>

namespace ffd
{

class Mesh
{
public:
    [[nodiscard]] static std::optional<Mesh> OpenAndCreate(std::filesystem::path p);

private:




};

}

#endif //FORCEFIELDDEMO_MESH_HPP
