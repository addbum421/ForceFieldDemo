// 3DGS preprocess (compute): splat 별 culling / 2D 공분산 (EWA) / SH 색 → ProjectedSplat + 정렬 key 를 압축해서 기록.
// 보이는 개수는 drawArgs.instanceCount 에 atomic 으로 누적되고, indirect draw (splat.slang) 와
// radix sort (radix_sort.slang, key 오름차순 = 깊이 내림차순) 가 그대로 사용한다.
// 투영 전에 splat 마다 힘 격자에 대한 spring 운동을 적분해 위치를 옮긴다 (simulateSplat).

#include "splat_common.slangh"

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

// IEEE half (하위 16 bit) → float. 16-bit 타입 capability 없이 bit 연산으로 변환 (inf/NaN 은 다루지 않음)
float halfToFloat(uint h)
{
    const float magnitude = asfloat((h & 0x7fffu) << 13) * asfloat(0x77800000u);   // × 2^112
    return (h & 0x8000u) != 0 ? -magnitude : magnitude;
}

float loadShHalf(uint base, uint index)
{
    const uint word = pc.sh[base + (index >> 1)];
    return halfToFloat((index & 1) != 0 ? (word >> 16) : (word & 0xffffu));
}

float3 shCoeff(uint base, uint k)
{
    return float3(loadShHalf(base, k * 3 + 0), loadShHalf(base, k * 3 + 1), loadShHalf(base, k * 3 + 2));
}

// 3DGS 의 SH 평가 (degree ≤ 3). dir 은 카메라 → splat 방향 (local 공간, 정규화).
float3 evalSH(uint splat, uint degree, uint stride, float3 dir)
{
    const uint base = splat * stride;
    float3 result = 0.28209479177387814 * shCoeff(base, 0);
    if (degree == 0) return result;

    const float x = dir.x, y = dir.y, z = dir.z;
    result += 0.4886025119029199 * (-y * shCoeff(base, 1) + z * shCoeff(base, 2) - x * shCoeff(base, 3));
    if (degree == 1) return result;

    const float xx = x * x, yy = y * y, zz = z * z;
    const float xy = x * y, yz = y * z, xz = x * z;
    result += 1.0925484305920792  * xy                    * shCoeff(base, 4)
            - 1.0925484305920792  * yz                    * shCoeff(base, 5)
            + 0.31539156525252005 * (2.0 * zz - xx - yy)  * shCoeff(base, 6)
            - 1.0925484305920792  * xz                    * shCoeff(base, 7)
            + 0.5462742152960396  * (xx - yy)             * shCoeff(base, 8);
    if (degree == 2) return result;

    result += -0.5900435899266435 * y * (3.0 * xx - yy)        * shCoeff(base, 9)
            +  2.890611442640554  * xy * z                     * shCoeff(base, 10)
            + -0.4570457994644658 * y * (4.0 * zz - xx - yy)   * shCoeff(base, 11)
            +  0.3731763325901154 * z * (2.0 * zz - 3.0 * xx - 3.0 * yy) * shCoeff(base, 12)
            + -0.4570457994644658 * x * (4.0 * zz - xx - yy)   * shCoeff(base, 13)
            +  1.445305721320277  * z * (xx - yy)              * shCoeff(base, 14)
            + -0.5900435899266435 * x * (xx - 3.0 * yy)        * shCoeff(base, 15);
    return result;
}

// q = (w, x, y, z), 정규화됨
float3x3 quatToMatrix(float4 q)
{
    const float w = q.x, x = q.y, y = q.z, z = q.w;
    return float3x3(
        1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - w * z),       2.0 * (x * z + w * y),
        2.0 * (x * y + w * z),       1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - w * x),
        2.0 * (x * z - w * y),       2.0 * (y * z + w * x),       1.0 - 2.0 * (x * x + y * y));
}

// 3DGS 색은 sRGB 공간에서 학습됨. swapchain 이 *_SRGB 라 셰이더 출력은 linear 여야 한다.
// (blend 는 linear 공간에서 일어나므로 원본 3DGS 와 겹친 부분의 색이 약간 다를 수 있다)
float3 srgbToLinear(float3 c)
{
    return select(c <= 0.04045, c / 12.92, pow((c + 0.055) / 1.055, 2.4));
}

// ---------------------------------------------------------------------------
// physics
// ---------------------------------------------------------------------------

// 힘 격자 trilinear 샘플 (world). 격자 밖은 0
float3 sampleForce(SplatFrame frame, float3 world)
{
    if (frame.gridResolution.w == 0) return 0.0;

    const uint3  res      = frame.gridResolution.xyz;
    const float3 maxCoord = float3(res) - 1.0;
    const float3 g        = (world - frame.gridOrigin.xyz) / frame.gridCellSize.xyz - 0.5;   // cell 중심이 정수
    if (any(g < -0.5) || any(g > maxCoord + 0.5)) return 0.0;

    const float3 c  = clamp(g, 0.0, maxCoord);
    const uint3  i0 = uint3(floor(c));
    const uint3  i1 = min(i0 + 1, res - 1);
    const float3 f  = c - float3(i0);

    float3 v[8];
    [unroll]
    for (uint k = 0; k < 8; ++k)
    {
        const uint3 idx = uint3((k & 1) != 0 ? i1.x : i0.x, (k & 2) != 0 ? i1.y : i0.y, (k & 4) != 0 ? i1.z : i0.z);
        v[k] = pc.grid[idx.x + res.x * (idx.y + res.y * idx.z)].xyz;
    }
    const float3 x0 = lerp(v[0], v[1], f.x), x1 = lerp(v[2], v[3], f.x);
    const float3 x2 = lerp(v[4], v[5], f.x), x3 = lerp(v[6], v[7], f.x);
    return lerp(lerp(x0, x1, f.y), lerp(x2, x3, f.y), f.z);
}

// a = F(x) (1 - αV) - k d - (c0 + βV) v  를 substep 만큼 적분하고 변위 (local) 를 돌려준다.
// 힘은 world 에서 현재 위치로 샘플하고 local 로 바꿔 쓴다 (model 회전 / scale 반영).
float3 simulateSplat(SplatFrame frame, uint i, float3 rest, float volume)
{
    SplatState s = pc.state[i];
    float3 d = s.displacement.xyz;
    float3 v = s.velocity.xyz;

    const float h = frame.simulation.x;
    if (h <= 0.0) return d;

    const float k       = frame.response.x;
    const float damping = frame.response.y + frame.response.w * volume;
    const float gain    = 1.0 - frame.response.z * volume;
    const uint  steps   = uint(frame.simulation.y);
    const float3x3 toLocal = float3x3(frame.worldToLocal[0].xyz, frame.worldToLocal[1].xyz, frame.worldToLocal[2].xyz);

    for (uint n = 0; n < steps; ++n)
    {
        const float3 world = mul(frame.localToWorld, float4(rest + d, 1.0)).xyz;
        const float3 force = mul(toLocal, sampleForce(frame, world));
        const float3 a     = force * gain - k * d - damping * v;
        v += a * h;
        d += v * h;
    }

    const float maxD = frame.simulation.z;
    const float len  = length(d);
    if (len > maxD) { d *= maxD / len; v = 0.0; }

    s.displacement = float4(d, 0.0);
    s.velocity     = float4(v, 0.0);
    pc.state[i] = s;
    return d;
}

// V 디버그 색: 파랑 (0) → 초록 → 빨강 (1)
float3 volumeColor(float v)
{
    return saturate(float3(2.0 * v - 0.5, 1.0 - abs(2.0 * v - 1.0), 1.5 - 2.0 * v));
}

// ---------------------------------------------------------------------------
// projection
// ---------------------------------------------------------------------------

// splat i 를 offset 만큼 옮겨 화면에 투영. 보이지 않으면 false.
bool projectSplat(SplatFrame frame, uint i, float3 offset, out ProjectedSplat result, out float depth)
{
    result = (ProjectedSplat)0;
    depth  = 0.0;

    const GaussianData g       = pc.gaussians[i];
    const float3       local   = g.positionOpacity.xyz + offset;
    const float        opacity = g.positionOpacity.w;
    if (opacity < kMinAlpha) return false;

    // ---- frustum culling (중심 기준, 3DGS 처럼 1.3 배 여유) ----
    const float3 t = mul(frame.localToCamera, float4(local, 1.0)).xyz;
    if (t.z < frame.frustum.z || t.z > frame.frustum.w) return false;
    const float2 slope = t.xy / t.z;
    if (any(abs(slope) > 1.3 * frame.frustum.xy)) return false;

    // ---- 3D 공분산 Σ = R S Sᵀ Rᵀ (local) → 화면 2D 공분산 Σ' = J W Σ Wᵀ Jᵀ ----
    const float3   s     = g.scale.xyz;
    const float3x3 M     = mul(quatToMatrix(g.rotation), float3x3(s.x, 0, 0, 0, s.y, 0, 0, 0, s.z));
    const float3x3 sigma = mul(M, transpose(M));

    const float4x4 lc = frame.localToCamera;
    const float3x3 W  = float3x3(lc[0].xyz, lc[1].xyz, lc[2].xyz);   // 행 단위 상위 3x3 (model 의 회전/scale 포함)

    const float fx = frame.viewport.z, fy = frame.viewport.w;
    const float iz = 1.0 / t.z;
    const float3x3 J = float3x3(
        fx * iz, 0.0,     -fx * t.x * iz * iz,
        0.0,     fy * iz, -fy * t.y * iz * iz,
        0.0,     0.0,     0.0);
    const float3x3 T   = mul(J, W);
    const float3x3 cov = mul(T, mul(sigma, transpose(T)));

    // 3DGS 의 low-pass (최소 ~1 pixel 크기)
    const float a = cov[0][0] + 0.3;
    const float b = cov[0][1];
    const float c = cov[1][1] + 0.3;

    // ---- 고유값/고유벡터 → 회전된 quad 의 두 축 (pixel) ----
    const float mid    = 0.5 * (a + c);
    const float radius = length(float2(0.5 * (a - c), b));
    const float l1     = mid + radius;
    const float l2     = max(mid - radius, 0.1);
    float2 v1 = float2(b, l1 - a);
    v1 = dot(v1, v1) > 1e-12 ? normalize(v1) : float2(1.0, 0.0);
    // quad 좌표 u 에서 가우시안 값이 exp(-|u|²) 가 되도록 sqrt(2λ) 배
    const float2 major = min(sqrt(2.0 * l1), 1024.0) * v1;
    const float2 minor = min(sqrt(2.0 * l2), 1024.0) * float2(v1.y, -v1.x);

    const float4 clip = mul(frame.localToClip, float4(local, 1.0));
    const float3 ndc  = clip.xyz / clip.w;

    // quad 가 화면을 완전히 벗어나면 버림
    const float2 toNdc  = 2.0 / frame.viewport.xy;
    const float2 extent = kQuadExtent * (abs(major) + abs(minor)) * toNdc;
    if (any(abs(ndc.xy) - extent > 1.0)) return false;

    // ---- 색 (view-dependent SH) ----
    const float3 dir = normalize(local - frame.cameraLocal.xyz);
    float3 rgb = evalSH(i, frame.info.y, frame.info.z, dir) + 0.5;
    if (frame.simulation.w > 0.0) rgb = volumeColor(g.scale.w);

    result.center = float4(ndc, 0.0);
    result.axes   = float4(major * toNdc, minor * toNdc);
    result.color  = float4(srgbToLinear(saturate(rgb)), opacity);
    depth         = t.z;
    return true;
}

// ---------------------------------------------------------------------------
// preprocess
// ---------------------------------------------------------------------------
[require(spirv, spvGroupNonUniform)]
[require(spirv, spvGroupNonUniformBallot)]
[shader("compute")]
[numthreads(kPreprocessGroupSize, 1, 1)]
void preprocessMain(uint3 dispatchId : SV_DispatchThreadID)
{
    const SplatFrame frame = *pc.frame;
    const uint       i     = dispatchId.x;

    ProjectedSplat projected = (ProjectedSplat)0;
    float          depth   = 0.0;
    bool           visible = false;
    if (i < frame.info.x)
    {
        const GaussianData g = pc.gaussians[i];
        const float3 offset = simulateSplat(frame, i, g.positionOpacity.xyz, g.scale.w);
        visible = projectSplat(frame, i, offset, projected, depth);
    }

    // wave 단위로 묶어 atomic 한 번 (모든 lane 이 여기까지 와야 하므로 early return 금지)
    const uint waveVisible = WaveActiveCountBits(visible);
    const uint waveOffset  = WavePrefixCountBits(visible);
    uint base = 0;
    if (WaveIsFirstLane() && waveVisible > 0) InterlockedAdd(pc.drawArgs[1], waveVisible, base);
    base = WaveReadLaneFirst(base);

    if (visible)
    {
        const uint slot = base + waveOffset;
        pc.projected[slot] = projected;
        pc.keys[slot]      = ~asuint(depth);   // depth > 0 → bit 순서 = 크기 순서. 반전해서 먼 것이 앞
        pc.values[slot]    = slot;
    }
}
