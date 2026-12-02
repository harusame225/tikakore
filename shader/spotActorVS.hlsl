#define main baseLighting
#include "vertexLightingVS.hlsl"
#undef main

void main(VS_IN v, out PS_IN surface, out float3 world : TEXCOORD1,
    out float3 normal : TEXCOORD2, out float3 albedo : COLOR1)
{
    surface = baseLighting(v);
    v = animateMole(v);
    world = mul(v.Position, World).xyz;
    normal = mul(v.Normal.xyz, transpose(Inverse3x3((float3x3)World)));
    albedo = v.Diffuse.rgb * Material.Diffuse.rgb;
}
