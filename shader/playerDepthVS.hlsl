#include "common.hlsl"
#include "stageDome.hlsli"
#include "moleGait.hlsli"

void main(VS_IN input, out float4 position : SV_Position, out float2 uv : TEXCOORD0)
{
    input = animateMole(input);
    position = mul(mul(input.Position, World), LightViewProjection);
    uv = input.TexCoord;
}
