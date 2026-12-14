// Mesh pass: vertex buffer + 오브젝트별 ModelUniform (BDA) → Lambert + ambient
//
// 행렬은 glm(column-major) 그대로 업로드되므로 mul(M, v) 로 곱한다.

// C++ ModelUniform (render/model/Mesh.hpp) 과 레이아웃 일치
struct ModelUniform
{
    float4x4 model;
    float4x4 normal;   // transpose(inverse(model))
};

// C++ MeshPushConstants (render/Renderer.cpp) 와 레이아웃 일치 (offset 0/64)
struct PushConstants
{
    float4x4      viewProj;
    ModelUniform* object;
};

[[vk::push_constant]] ConstantBuffer<PushConstants> pc;

static const float3 kLightDir = normalize(float3(0.4, 1.0, 0.6));   // 빛이 오는 방향 (world)
static const float  kAmbient  = 0.25;

// C++ Vertex 와 레이아웃 일치
struct VSInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
};

struct VSOutput
{
    float4 position : SV_Position;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
};

[shader("vertex")]
VSOutput vertMain(VSInput input)
{
    const ModelUniform obj = *pc.object;
    const float4 world = mul(obj.model, float4(input.position, 1.0));

    VSOutput o;
    o.position = mul(pc.viewProj, world);
    o.normal   = mul(obj.normal, float4(input.normal, 0.0)).xyz;
    o.color    = input.color;
    return o;
}

[shader("fragment")]
float4 fragMain(VSOutput input) : SV_Target
{
    const float diffuse = max(dot(normalize(input.normal), kLightDir), 0.0);
    return float4(input.color * (kAmbient + (1.0 - kAmbient) * diffuse), 1.0);
}
