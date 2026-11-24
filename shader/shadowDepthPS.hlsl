#include "common.hlsl"
Texture2D Texture : register(t0);
SamplerState TextureSampler : register(s0);

void main(float4 position : SV_POSITION, float2 uv : TEXCOORD0)
{
    const float alpha = Material.TextureEnable ? Texture.Sample(TextureSampler, uv).a : 1.0;
    clip(alpha * Material.Diffuse.a - 0.1);
}
