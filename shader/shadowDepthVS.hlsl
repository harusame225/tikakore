#include "shadowCommon.hlsl"

struct DepthPixel
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
};

DepthPixel main(VS_IN input)
{
    DepthPixel output;
    output.Position = mul(mul(input.Position, World), LightViewProjection);
    output.TexCoord = input.TexCoord;
    return output;
}
