#include "common.hlsl"

void main(VS_IN input, out PS_IN surface, out float3 world : TEXCOORD1, out float3 normal : TEXCOORD2)
{
    float4 p = mul(input.Position, World);
    world = p.xyz;
    normal = mul(input.Normal.xyz, transpose(Inverse3x3((float3x3)World)));
    surface.Position = mul(mul(p, View), Projection);
    surface.Diffuse = input.Diffuse * Material.Diffuse;
    surface.TexCoord = input.TexCoord;
}
