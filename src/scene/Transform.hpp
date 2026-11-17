//
// Created by 유범익 on 26. 11. 13..
//

#ifndef FORCEFIELDDEMO_TRANSFORM_HPP
#define FORCEFIELDDEMO_TRANSFORM_HPP

#include "glm/gtc/quaternion.hpp"
#include "glm/glm.hpp"

namespace ffd
{

struct Transform
{
    glm::vec3 pos      {0};
    glm::quat rot      {1, 0, 0, 0};
    glm::vec3 scale    {1};

    glm::mat4 to_matrix() const
    {
        glm::mat4 translationMat = glm::translate(glm::mat4(1.0f), pos);
        glm::mat4 rotationMat    = glm::mat4_cast(rot);
        glm::mat4 scaleMat       = glm::scale(glm::mat4(1.0f), scale);

        return translationMat * rotationMat * scaleMat;
    }
};

} // namespace ffd
#endif //FORCEFIELDDEMO_TRANSFORM_HPP
