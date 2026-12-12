Texture2D<float4> scene_texture : register(t0);
SamplerState scene_sampler : register(s0);

struct PixelInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float luma(float3 color) {
    return dot(color, float3(0.299, 0.587, 0.114));
}

float4 main(PixelInput input) : SV_TARGET {
    uint width;
    uint height;
    scene_texture.GetDimensions(width, height);
    float2 texel = 1.0 / float2(width, height);
    float3 northwest = scene_texture.Sample(scene_sampler, input.uv + texel * float2(-1, -1)).rgb;
    float3 northeast = scene_texture.Sample(scene_sampler, input.uv + texel * float2(1, -1)).rgb;
    float3 southwest = scene_texture.Sample(scene_sampler, input.uv + texel * float2(-1, 1)).rgb;
    float3 southeast = scene_texture.Sample(scene_sampler, input.uv + texel * float2(1, 1)).rgb;
    float3 center = scene_texture.Sample(scene_sampler, input.uv).rgb;
    float luma_center = luma(center);
    float luma_min = min(luma_center, min(min(luma(northwest), luma(northeast)),
                                          min(luma(southwest), luma(southeast))));
    float luma_max = max(luma_center, max(max(luma(northwest), luma(northeast)),
                                          max(luma(southwest), luma(southeast))));
    if (luma_max - luma_min < max(0.0312, luma_max * 0.125)) {
        return float4(center, 1.0);
    }

    float2 direction;
    direction.x = -((luma(northwest) + luma(northeast)) -
                    (luma(southwest) + luma(southeast)));
    direction.y = (luma(northwest) + luma(southwest)) -
                  (luma(northeast) + luma(southeast));
    float reduction = max((luma(northwest) + luma(northeast) +
                           luma(southwest) + luma(southeast)) * 0.03125, 0.0078125);
    float reciprocal = 1.0 /
        (min(abs(direction.x), abs(direction.y)) + reduction);
    direction = clamp(direction * reciprocal, -8.0, 8.0) * texel;

    float3 sample_a = 0.5 *
        (scene_texture.Sample(scene_sampler, input.uv + direction * (1.0 / 3.0 - 0.5)).rgb +
         scene_texture.Sample(scene_sampler, input.uv + direction * (2.0 / 3.0 - 0.5)).rgb);
    float3 sample_b = sample_a * 0.5 +
        0.25 * (scene_texture.Sample(scene_sampler, input.uv + direction * -0.5).rgb +
                scene_texture.Sample(scene_sampler, input.uv + direction * 0.5).rgb);
    float sample_b_luma = luma(sample_b);
    float3 result = sample_b_luma < luma_min || sample_b_luma > luma_max
        ? sample_a : sample_b;
    return float4(result, 1.0);
}
