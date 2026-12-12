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

Texture2D<float> shadow_map : register(t0);
SamplerComparisonState shadow_sampler : register(s1);

struct PixelInput {
    float4 position : SV_POSITION;
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 base_color : COLOR0;
    float3 material : TEXCOORD2;
    float4 light_position : TEXCOORD3;
    float ray_visibility : TEXCOORD4;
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

float hash_2d(float2 coordinates) {
    return frac(sin(dot(coordinates, float2(127.1, 311.7))) * 43758.5453);
}

float value_noise_2d(float2 coordinates) {
    float2 cell = floor(coordinates);
    float2 blend = frac(coordinates);
    blend = blend * blend * (3.0 - 2.0 * blend);
    float a = hash_2d(cell);
    float b = hash_2d(cell + float2(1.0, 0.0));
    float c = hash_2d(cell + float2(0.0, 1.0));
    float d = hash_2d(cell + float2(1.0, 1.0));
    return lerp(lerp(a, b, blend.x), lerp(c, d, blend.x), blend.y);
}

float fbm_2d(float2 coordinates) {
    return value_noise_2d(coordinates) * 0.65 +
           value_noise_2d(coordinates * 2.03 + float2(17.2, 9.2)) * 0.35;
}

float triplanar_fbm(float3 position, float3 normal, float frequency) {
    float3 weights = pow(abs(normal), 4.0);
    weights /= max(weights.x + weights.y + weights.z, 0.0001);
    float3 projection_position = position * frequency;
    float x_projection = fbm_2d(projection_position.yz);
    float y_projection = fbm_2d(projection_position.zx);
    float z_projection = fbm_2d(projection_position.xy);
    return x_projection * weights.x +
           y_projection * weights.y +
           z_projection * weights.z;
}

float shadow_visibility(float4 light_position, float3 normal, float3 light_direction) {
    if (light_position.w <= 0.0) return 1.0;
    float3 projected = light_position.xyz / light_position.w;
    float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 ||
        projected.z < 0.0 || projected.z > 1.0) {
        return 1.0;
    }

    float bias = max(0.0005 * (1.0 - dot(normal, light_direction)), 0.0001);
    float visibility = 0.0;
    float2 texel = 1.0 / 2048.0;
    [unroll]
    for (int y = -2; y <= 2; ++y) {
        [unroll]
        for (int x = -2; x <= 2; ++x) {
            visibility += shadow_map.SampleCmpLevelZero(
                shadow_sampler, uv + float2(x, y) * texel, projected.z - bias);
        }
    }
    return visibility / 25.0;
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
    float3 geometric_normal = normalize(input.world_normal);
    float broad_grain = triplanar_fbm(input.world_position, geometric_normal, 0.28);
    float fine_grain = triplanar_fbm(input.world_position, geometric_normal, 4.8);
    float surface_height = broad_grain * 0.62 + fine_grain * 0.38;
    albedo *= 0.76 + broad_grain * 0.42 + fine_grain * 0.16;
    float metallic = saturate(input.material.x);
    float roughness = clamp(input.material.y + (broad_grain - 0.5) * 0.18 +
                            (fine_grain - 0.5) * 0.12, 0.04, 1.0);
    float ao = saturate(input.material.z);
    float3 n = geometric_normal;
    float3 position_dx = ddx(input.world_position);
    float3 position_dy = ddy(input.world_position);
    float3 normal_dx = cross(position_dy, n);
    float3 normal_dy = cross(n, position_dx);
    float determinant = dot(position_dx, normal_dx);
    if (abs(determinant) > 0.000001) {
        float orientation = determinant < 0.0 ? -1.0 : 1.0;
        float3 height_gradient = orientation *
            (ddx(surface_height) * normal_dx + ddy(surface_height) * normal_dy);
        n = normalize(abs(determinant) * n - 0.28 * height_gradient);
    }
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
    float visibility = raytraced_shadows.x > 0.5
        ? saturate(input.ray_visibility)
        : shadow_visibility(input.light_position, geometric_normal, l);
    float3 radiance = light_color.rgb * light_direction_intensity.w;
    float3 direct = (diffuse_weight * albedo / PI + specular) *
                    radiance * n_dot_l * visibility;
    float hemisphere = saturate(n.y * 0.5 + 0.5);
    float3 sky_ambient = float3(0.24, 0.32, 0.42);
    float3 ground_ambient = float3(0.055, 0.065, 0.042);
    float3 environment = lerp(ground_ambient, sky_ambient, hemisphere);
    float vegetation = saturate((input.base_color.g - input.base_color.r) * 3.2);
    float backlight = pow(saturate(dot(-geometric_normal, l)), 2.5);
    float3 subsurface = albedo * radiance * backlight * vegetation *
                        visibility * 0.16;
    float3 ambient = albedo * environment * ao +
                     fresnel * (0.025 + (1.0 - roughness) * 0.12) * ao;
    float3 color = aces_filmic(direct + subsurface + ambient);
    if (fog_parameters.z > 0.5) {
        float distance_to_camera = length(camera_position.xyz - input.world_position);
        float fog_amount = saturate(
            (distance_to_camera - fog_parameters.x) /
            max(fog_parameters.y - fog_parameters.x, 0.001));
        float3 fog_linear = pow(max(fog_color.rgb, 0.0), 2.2);
        color = lerp(color, fog_linear, fog_amount);
    }
    color = pow(max(color, 0.0), 1.0 / 2.2);
    return float4(color, 1.0);
}
