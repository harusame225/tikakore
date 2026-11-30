#include "common.hlsl"
#include "stageDome.hlsli"

float4 main(VS_IN input) : SV_Position
{
    return mul(mul(input.Position, World), LightViewProjection);
}
