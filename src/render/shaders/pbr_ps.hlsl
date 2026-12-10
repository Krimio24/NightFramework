cbuffer PBRConstants : register(b0) {
    float4x4 view_projection;
    float4x4 light_view_projection;
    float4 camera_position;
    float4 light_direction_intensity;
    float4 light_color;
};

Texture2D<float> shadow_map : register(t0);
SamplerComparisonState shadow_sampler : register(s1);

struct PixelInput {
    float4 position : SV_POSITION;
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 base_color : COLOR0;
    float3 material : TEXCOORD2;
    float4 light_position : TEXCOORD3;
};

static const float PI = 3.14159265359;

float distribution_ggx(float n_dot_h, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float denominator = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denominator * denominator, 0.0001);
}

float geometry_schlick_ggx(float n_dot_v, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return n_dot_v / max(n_dot_v * (1.0 - k) + k, 0.0001);
}

float3 fresnel_schlick(float cosine, float3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - saturate(cosine), 5.0);
}

float shadow_visibility(float4 light_position, float3 normal, float3 light_direction) {
    if (light_position.w <= 0.0) return 1.0;
    float3 projected = light_position.xyz / light_position.w;
    float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 ||
        projected.z < 0.0 || projected.z > 1.0) {
        return 1.0;
    }

    float bias = max(0.0012 * (1.0 - dot(normal, light_direction)), 0.00025);
    float visibility = 0.0;
    float2 texel = 1.0 / 1024.0;
    [unroll]
    for (int y = -1; y <= 1; ++y) {
        [unroll]
        for (int x = -1; x <= 1; ++x) {
            visibility += shadow_map.SampleCmpLevelZero(
                shadow_sampler, uv + float2(x, y) * texel, projected.z - bias);
        }
    }
    return visibility / 9.0;
}

float3 aces_filmic(float3 value) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((value * (a * value + b)) / (value * (c * value + d) + e));
}

float4 main(PixelInput input) : SV_TARGET {
    float3 albedo = max(input.base_color.rgb, 0.0);
    float metallic = saturate(input.material.x);
    float roughness = clamp(input.material.y, 0.04, 1.0);
    float ao = saturate(input.material.z);
    float3 n = normalize(input.world_normal);
    float3 v = normalize(camera_position.xyz - input.world_position);
    float3 l = normalize(-light_direction_intensity.xyz);
    float3 h = normalize(v + l);

    float n_dot_v = max(dot(n, v), 0.0001);
    float n_dot_l = max(dot(n, l), 0.0);
    float n_dot_h = max(dot(n, h), 0.0);
    float h_dot_v = max(dot(h, v), 0.0);
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    float3 fresnel = fresnel_schlick(h_dot_v, f0);
    float distribution = distribution_ggx(n_dot_h, roughness);
    float geometry = geometry_schlick_ggx(n_dot_v, roughness) *
                     geometry_schlick_ggx(n_dot_l, roughness);
    float3 specular = distribution * geometry * fresnel /
                      max(4.0 * n_dot_v * n_dot_l, 0.001);
    float3 diffuse_weight = (1.0 - fresnel) * (1.0 - metallic);
    float visibility = shadow_visibility(input.light_position, n, l);
    float3 radiance = light_color.rgb * light_direction_intensity.w;
    float3 direct = (diffuse_weight * albedo / PI + specular) *
                    radiance * n_dot_l * visibility;
    float3 ambient = (albedo * 0.035 + fresnel * 0.018) * ao;
    float3 color = aces_filmic(direct + ambient);
    color = pow(max(color, 0.0), 1.0 / 2.2);
    return float4(color, 1.0);
}
