#include "shadowCommon.hlsl"
Texture2D Texture : register(t0);
SamplerState TextureSampler : register(s0);

float4 main(ShadowPixel input) : SV_Target
{
    const float4 texel = Material.TextureEnable ? Texture.Sample(TextureSampler, input.TexCoord) : 1.0;
    return float4(texel.rgb * shadowedColor(input), texel.a * input.Diffuse.a);
}
