cbuffer PBRConstants : register(b0) {
    float4x4 view_projection;
    float4x4 light_view_projection;
    float4 camera_position;
    float4 light_direction_intensity;
    float4 light_color;
    float4 raytraced_shadows;
    float4 fog_color;
    float4 fog_parameters;
};

struct VertexInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 base_color : COLOR0;
    float3 material : TEXCOORD0;
    float ray_visibility : TEXCOORD1;
};

struct VertexOutput {
    float4 position : SV_POSITION;
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 base_color : COLOR0;
    float3 material : TEXCOORD2;
    float4 light_position : TEXCOORD3;
    float ray_visibility : TEXCOORD4;
};

VertexOutput main(VertexInput input) {
    VertexOutput output;
    float4 world_position = float4(input.position, 1.0);
    output.position = mul(view_projection, world_position);
    output.position.z = output.position.z * 0.5 + output.position.w * 0.5;
    output.light_position = mul(light_view_projection, world_position);
    output.world_position = input.position;
    output.world_normal = normalize(input.normal);
    output.base_color = input.base_color;
    output.material = input.material;
    output.ray_visibility = input.ray_visibility;
    return output;
}
