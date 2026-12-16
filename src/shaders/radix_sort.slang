// GPU LSD radix sort: 32-bit key 오름차순 + 32-bit value, pass 당 8 bit (shift 0/8/16/24 로 4 번).
// 정렬 개수는 GPU 가 쓴 *count 에서 읽으므로 CPU 는 최대 개수 기준으로 dispatch 한다.
//
// pass 하나 = histogramMain → scanMain → scatterMain (사이에 compute barrier)
//   histogramMain : block(4096 key) 별 digit 개수 → histogram[digit * numBlocks + block]
//   scanMain      : histogram 전체 exclusive prefix sum (digit 우선 → 전역 출력 위치) → offsets
//                   (제자리 scan 은 slangc 2026.13 이 load 를 store 뒤로 옮겨 잘못 컴파일하므로 별도 버퍼에 쓴다)
//   scatterMain   : block 안에서 안정적으로 순위를 매겨 keysOut/valuesOut 에 기록
//                   (wave ballot 으로 같은 digit 의 lane 을 찾는다. LSD 는 pass 마다 안정 정렬이어야 함)
//
// 가정: compute 의 subgroup 이 local index 순서대로 연속 (subgroup i = local index [i*size, (i+1)*size)),
//       subgroup 크기 32..128. C++ 쪽에서 크기와 ballot 지원을 확인한다.

static const uint kGroupSize      = 256;
static const uint kItemsPerThread = 16;
static const uint kBlockSize      = kGroupSize * kItemsPerThread;   // C++ kRadixBlockSize 와 일치
static const uint kRadix          = 256;
static const uint kMinWaveSize    = 32;   // C++ kMinSortSubgroupSize 와 일치
static const uint kMaxWaves       = kGroupSize / kMinWaveSize;
static const uint kScanGroupSize  = 512;

// C++ RadixSortPushConstants (render/Renderer.cpp) 와 레이아웃 일치
struct PushConstants
{
    uint* keysIn;
    uint* valuesIn;
    uint* keysOut;
    uint* valuesOut;
    uint* histogram;   // uint[kRadix * maxBlocks], histogramMain 이 쓴다
    uint* offsets;     // uint[kRadix * maxBlocks], scanMain 이 쓴다
    uint* count;       // 정렬할 개수
    uint  shift;
};

[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

uint blockCount(uint count) { return (count + kBlockSize - 1) / kBlockSize; }

uint countBits4(uint4 m) { return countbits(m.x) + countbits(m.y) + countbits(m.z) + countbits(m.w); }

// lane 보다 아래 lane 들의 mask
uint4 lanesBelowMask(uint lane)
{
    uint4 mask;
    [unroll]
    for (uint k = 0; k < 4; ++k)
    {
        const uint first = k * 32;
        mask[k] = lane >= first + 32 ? 0xffffffffu : (lane > first ? (1u << (lane - first)) - 1u : 0u);
    }
    return mask;
}

// ---------------------------------------------------------------------------
groupshared uint gsHistogram[kRadix];

[shader("compute")]
[numthreads(kGroupSize, 1, 1)]
void histogramMain(uint3 groupId : SV_GroupID, uint local : SV_GroupIndex)
{
    const uint count     = pc.count[0];
    const uint numBlocks = blockCount(count);
    const uint block     = groupId.x;
    if (block >= numBlocks) return;   // group 전체가 같은 분기

    gsHistogram[local] = 0;
    GroupMemoryBarrierWithGroupSync();

    const uint base = block * kBlockSize;
    for (uint it = 0; it < kItemsPerThread; ++it)
    {
        const uint index = base + it * kGroupSize + local;
        if (index < count) InterlockedAdd(gsHistogram[(pc.keysIn[index] >> pc.shift) & 0xffu], 1u);
    }
    GroupMemoryBarrierWithGroupSync();

    pc.histogram[local * numBlocks + block] = gsHistogram[local];
}

// ---------------------------------------------------------------------------
groupshared uint gsScan[kScanGroupSize];

[shader("compute")]
[numthreads(kScanGroupSize, 1, 1)]
void scanMain(uint local : SV_GroupIndex)
{
    const uint total     = kRadix * blockCount(pc.count[0]);
    const uint perThread = (total + kScanGroupSize - 1) / kScanGroupSize;
    const uint begin     = min(local * perThread, total);
    const uint end       = min(begin + perThread, total);

    uint sum = 0;
    for (uint i = begin; i < end; ++i) sum += pc.histogram[i];
    gsScan[local] = sum;
    GroupMemoryBarrierWithGroupSync();

    // Hillis-Steele inclusive scan
    for (uint offset = 1; offset < kScanGroupSize; offset <<= 1)
    {
        const uint v = local >= offset ? gsScan[local - offset] : 0u;
        GroupMemoryBarrierWithGroupSync();
        gsScan[local] += v;
        GroupMemoryBarrierWithGroupSync();
    }

    uint running = gsScan[local] - sum;   // exclusive
    for (uint i = begin; i < end; ++i)
    {
        pc.offsets[i] = running;
        running += pc.histogram[i];
    }
}

// ---------------------------------------------------------------------------
groupshared uint gsDigitBase[kRadix];                // 이 block 의 digit 별 다음 출력 위치
groupshared uint gsWaveCounts[kMaxWaves * kRadix];   // 이번 반복에서 wave 별 digit 개수

[require(spirv, spvGroupNonUniform)]
[require(spirv, spvGroupNonUniformBallot)]
[shader("compute")]
[numthreads(kGroupSize, 1, 1)]
void scatterMain(uint3 groupId : SV_GroupID, uint local : SV_GroupIndex)
{
    const uint count     = pc.count[0];
    const uint numBlocks = blockCount(count);
    const uint block     = groupId.x;
    if (block >= numBlocks) return;

    const uint  waveSize   = WaveGetLaneCount();
    const uint  numWaves   = kGroupSize / waveSize;
    const uint  waveIndex  = local / waveSize;
    const uint4 lanesBelow = lanesBelowMask(WaveGetLaneIndex());

    gsDigitBase[local] = pc.offsets[local * numBlocks + block];

    const uint base = block * kBlockSize;
    for (uint it = 0; it < kItemsPerThread; ++it)
    {
        for (uint w = 0; w < numWaves; ++w) gsWaveCounts[w * kRadix + local] = 0;
        GroupMemoryBarrierWithGroupSync();

        const uint index = base + it * kGroupSize + local;
        const bool valid = index < count;
        const uint key   = valid ? pc.keysIn[index] : 0u;
        const uint digit = (key >> pc.shift) & 0xffu;

        // 같은 digit 을 가진 (유효한) lane 집합
        uint4 same = WaveActiveBallot(valid);
        [unroll]
        for (uint b = 0; b < 8; ++b)
        {
            const bool  bit    = ((digit >> b) & 1u) != 0;
            const uint4 ballot = WaveActiveBallot(bit);
            same &= ballot ^ uint4(bit ? 0u : 0xffffffffu);   // bit 가 0 인 lane 은 ballot 을 뒤집어 비교
        }
        const uint rank = countBits4(same & lanesBelow);
        if (valid && rank == 0) gsWaveCounts[waveIndex * kRadix + digit] = countBits4(same);
        GroupMemoryBarrierWithGroupSync();

        if (valid)
        {
            uint dst = gsDigitBase[digit] + rank;
            for (uint w = 0; w < waveIndex; ++w) dst += gsWaveCounts[w * kRadix + digit];
            pc.keysOut[dst]   = key;
            pc.valuesOut[dst] = pc.valuesIn[index];
        }
        GroupMemoryBarrierWithGroupSync();

        uint added = 0;
        for (uint w = 0; w < numWaves; ++w) added += gsWaveCounts[w * kRadix + local];
        gsDigitBase[local] += added;
        GroupMemoryBarrierWithGroupSync();
    }
}
