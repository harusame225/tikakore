#include "common.hlsl"
#include "caveFloorCommon.hlsli"

float4 main(PS_IN input) : SV_Target
{
    return shadeCaveFloor(input.TexCoord, input.Diffuse);
}
