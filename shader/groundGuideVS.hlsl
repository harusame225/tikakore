#include "common.hlsl"

PS_IN main(in VS_IN In)
{
    PS_IN Out;
    Out.Position = mul(mul(mul(In.Position, World), View), Projection);
    Out.TexCoord = In.TexCoord;
    Out.Diffuse = In.Diffuse;
    return Out;
}
