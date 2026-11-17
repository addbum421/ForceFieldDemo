//
// Created by 유범익 on 26. 11. 13..
//

#ifndef FORCEFIELDDEMO_FRAMECONTEXT_HPP
#define FORCEFIELDDEMO_FRAMECONTEXT_HPP

#include <cstdint>

namespace ffd
{

struct FrameContext
{
    uint64_t frame_count    {};
    double   delta_time     {};

};

} // namespace ffd

#endif //FORCEFIELDDEMO_FRAMECONTEXT_HPP
