// Basic layer smoke test: compute(BDA write) -> vertex(BDA read, instancing) -> fragment(bindless texture)
//
// 전역 bindless layout (GraphicsAPI.hpp 참고)
//   set 0, binding 0 : Texture2D    gTextures[]
//   set 0, binding 2 : SamplerState gSamplers[]
//   push constant    : 모든 stage 공용

[[vk::binding(0, 0)]] Texture2D    gTextures[];
[[vk::binding(2, 0)]] SamplerState gSamplers[];

// C++ 쪽 DemoPushConstants 와 레이아웃이 같아야 함
struct PushConstants
{
    float4* offsets;       // storage buffer device address (xyz = 위치, w = 미사용)
    float   time;
    uint    count;
    uint    textureIndex;
    uint    samplerIndex;
    float   aspect;        // width / height
};

[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

// ---------------------------------------------------------------------------
// compute: 인스턴스 위치를 원형으로 배치하고 시간에 따라 회전
// ---------------------------------------------------------------------------
[shader("compute")]
[numthreads(64, 1, 1)]
void compMain(uint3 tid : SV_DispatchThreadID)
{
    const uint i = tid.x;
    if (i >= pc.count) return;

    const float t = float(i) / float(pc.count);
    const float angle  = 6.2831853 * t + pc.time * 0.5;
    const float radius = 0.55 + 0.12 * sin(pc.time * 2.0 + 12.0 * t);
    const float depth  = 0.5 + 0.4 * sin(6.2831853 * t * 3.0);   // 겹치는 quad 로 depth test 확인
    pc.offsets[i] = float4(cos(angle) * radius, sin(angle) * radius, depth, 0.0);
}

// ---------------------------------------------------------------------------
// graphics: instanced textured quad
// ---------------------------------------------------------------------------
struct VSInput
{
    float2 position : POSITION;
    float2 uv       : TEXCOORD0;
};

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv       : TEXCOORD0;
    float3 tint     : COLOR0;
};

[shader("vertex")]
VSOutput vertMain(VSInput input, uint instance : SV_InstanceID)
{
    const float4 offset = pc.offsets[instance];

    float2 p = input.position * 0.12 + offset.xy;
    p.x /= pc.aspect;

    VSOutput o;
    o.position = float4(p, offset.z, 1.0);
    o.uv       = input.uv;
    o.tint     = 0.55 + 0.45 * cos(float3(0.0, 2.0, 4.0) + float(instance) * 0.35);
    return o;
}

[shader("fragment")]
float4 fragMain(VSOutput input) : SV_Target
{
    const float4 tex = gTextures[pc.textureIndex].Sample(gSamplers[pc.samplerIndex], input.uv);
    return float4(tex.rgb * input.tint, 1.0);
}
