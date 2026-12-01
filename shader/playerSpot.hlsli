cbuffer PlayerSpot : register(b9)
{
    float4x4 SpotViewProjection;
    float3 SpotPosition;
    float SpotDepthBias;
    float SpotIntensity;
};

float spotLighting(float3 world, float3 normal, float4 clip)
{
    if (SpotIntensity <= 0 || clip.w <= 0 || clip.z < 0 || clip.z > clip.w) return 0;
    float radius = length(clip.xy / clip.w);
    float falloff = 1 - smoothstep(0.45, 1.0, radius);
    return SpotIntensity * falloff * saturate(dot(normal, normalize(SpotPosition - world)));
}
