void main(VS_IN v, out PS_IN surface, out float3 world : TEXCOORD1)
{
    surface = surfaceVertex(v);
    world = mul(v.Position, World).xyz;
}
