cbuffer ShadowConstants : register(b0) {
    float4x4 light_view_projection;
};

struct VertexInput {
    float3 position : POSITION;
};

float4 main(VertexInput input) : SV_POSITION {
    return mul(light_view_projection, float4(input.position, 1.0));
}
