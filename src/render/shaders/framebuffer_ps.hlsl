Texture2D framebuffer_texture : register(t0);
SamplerState framebuffer_sampler : register(s0);

float4 main(float4 position : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {
    return framebuffer_texture.Sample(framebuffer_sampler, uv);
}
