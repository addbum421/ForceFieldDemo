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
    uint64_t frame_count    {};   // 이번 프레임 번호 (0 부터)
    double   delta_time     {};   // 직전 프레임과의 간격 (초)
    double   time           {};   // run() 시작 후 경과 시간 (초)
};

} // namespace ffd

#endif //FORCEFIELDDEMO_FRAMECONTEXT_HPP
