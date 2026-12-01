Buffer<float4> Footprints : register(t3);

float4 shadeActorShadow(float4 color, float3 world)
{
    const float4 grid = Footprints.Load(0);
    if (grid.w == 0.0) return color;
    const int2 cell = clamp(int2(floor(world.xz * grid.x + grid.y)), 0, int(grid.z) - 1);
    const int2 range = int2(Footprints.Load(1 + cell.y * int(grid.z) + cell.x).xy);
    float opacity = 0.0;
    [loop] for (int i = 0; i < range.y; ++i)
    {
        const float4 center = Footprints.Load(range.x + i * 2);
        const float4 axes = Footprints.Load(range.x + i * 2 + 1);
        const float height = center.y - world.y;
        // Small surface tolerances include bridge planks and the soles of animated models.
        if (height < -2.0) continue;
        const float2 delta = world.xz - center.xz;
        const float2 local = float2(dot(delta, axes.xy), dot(delta, axes.zw));
        const float edge = 1.0 - smoothstep(0.10, 1.0, dot(local, local));
        const float fade = rcp(1.0 + max(height, 0.0) / max(12.0, 4.0 * center.w));
        opacity = max(opacity, 0.50 * edge * fade);
    }
    return float4(color.rgb * (1.0 - opacity), color.a);
}


#ifndef ACTOR_SHADOW_FUNCTION_ONLY
float4 main(PS_IN input, float3 world : TEXCOORD1) : SV_Target
{
    return shadeActorShadow(surfaceColor(input), world);
}
#endif
