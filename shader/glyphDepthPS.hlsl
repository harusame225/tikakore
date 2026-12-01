Texture2D glyph : register(t0);

void main(float4 position : SV_Position, float2 uv : TEXCOORD0)
{
    uint width, height;
    glyph.GetDimensions(width, height);
    int2 texel = min(int2(saturate(uv) * uint2(width, height)), int2(width, height) - 1);
    clip(glyph.Load(int3(texel, 0)).a - 0.5);
}
