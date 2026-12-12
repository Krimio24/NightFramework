Texture2D<float4> scene_texture : register(t0);
SamplerState scene_sampler : register(s0);

cbuffer RainConstants : register(b0) {
    float time_seconds;
    float intensity;
    float2 screen_size;
};

struct PixelInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float rain_random(float2 value) {
    value = value - floor(value / 1000.0) * 1000.0;
    uint2 cell = (uint2)value;
    uint hash = cell.x * 0x9e3779b9u ^ cell.y * 0x85ebca6bu;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    hash *= 0x846ca68bu;
    hash ^= hash >> 16;
    return (float)(hash >> 8) * (1.0 / 16777216.0);
}

float rain_distance(float2 position, float scale) {
    position *= 0.1;
    position.x += position.y * 0.1;
    position.y -= time_seconds * 500.0 / scale;
    position.y *= 0.03;

    float cell_x = floor(position.x);
    position.y += (cell_x - floor(cell_x * 0.5) * 2.0) * 0.5 +
                  (rain_random(float2(cell_x, cell_x)) - 0.5) * 0.3;
    float cell_y = floor(position.y);
    float2 cell = float2(cell_x, cell_y);
    position -= cell;
    position.x += (rain_random(cell.yx) * 2.0 - 1.0) * 0.35;

    float distance = max(abs(position.x - 0.5) * 0.8,
                         abs(position.y - 0.5) * 0.5) - 0.1;
    return rain_random(cell) < 1.0 - 0.9 * intensity ? 1.0 : distance;
}

float4 main(PixelInput input) : SV_TARGET {
    static const float scales[4] = {1.0, 1.8, 2.6, 4.8};
    float2 position = input.uv * screen_size - 0.5;
    float2 warped_position = position;
    float rain_sum = 0.0;
    float added_light = 0.0;

    [unroll]
    for (int layer = 0; layer < 4; ++layer) {
        float scale = scales[layer];
        float2 sample_position = warped_position * scale + 500.0 * layer;
        float distance = rain_distance(sample_position, scale);
        if (distance < 0.0) {
            float drop = (1.0 - exp(distance * 5.0)) / scale * 2.0;
            warped_position.x += drop * 10.0;
            warped_position.y -= drop * 2.0;
            added_light += 0.15 * drop;
            rain_sum += (1.0 - rain_sum) * 0.75;
        }
    }

    float2 uv = saturate((warped_position + 0.5) / screen_size);
    float4 scene = scene_texture.Sample(scene_sampler, uv);
    float3 color = scene.rgb + added_light * float3(0.1, 0.15, 0.2);
    color = lerp(color, float3(0.62, 0.72, 0.82), 0.1 * rain_sum);
    return float4(color, scene.a);
}
