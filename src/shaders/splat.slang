// 3DGS draw: preprocess + radix sort 가 만든 순서(뒤 → 앞)로 instanced quad 를 그린다.
// mesh pass 의 depth 로 test 만 하고 (write X), premultiplied alpha "over" 로 blend 한다.

#include "splat_common.slangh"

// ---------------------------------------------------------------------------
// draw
// ---------------------------------------------------------------------------
struct VSOutput
{
    float4 position : SV_Position;
    float2 quad     : TEXCOORD0;   // ±kQuadExtent
    float4 color    : COLOR;
};

[shader("vertex")]
VSOutput vertMain(uint vertexId : SV_VulkanVertexID, uint instanceId : SV_VulkanInstanceID)
{
    const ProjectedSplat s = pc.projected[pc.values[instanceId]];

    // triangle list 6 정점 → 모서리 (-,-) (+,-) (-,+) / (-,+) (+,-) (+,+)
    // (strip 은 MoltenVK 가 primitive restart 비활성화를 지원하지 않아 경고가 난다)
    const uint   corner = (0x312210u >> (4 * vertexId)) & 0xfu;   // vertexId 0..5 → 0 1 2 2 1 3
    const float2 quad   = (float2(float(corner & 1), float(corner >> 1)) * 2.0 - 1.0) * kQuadExtent;

    VSOutput o;
    o.position = float4(s.center.xy + quad.x * s.axes.xy + quad.y * s.axes.zw, s.center.z, 1.0);
    o.quad     = quad;
    o.color    = s.color;
    return o;
}

[shader("fragment")]
float4 fragMain(VSOutput input) : SV_Target
{
    const float power = -dot(input.quad, input.quad);
    if (power < -kQuadExtent * kQuadExtent) discard;

    const float alpha = min(0.99, exp(power) * input.color.a);
    if (alpha < kMinAlpha) discard;

    return float4(input.color.rgb * alpha, alpha);   // premultiplied
}
