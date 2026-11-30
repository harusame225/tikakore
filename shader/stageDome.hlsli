cbuffer StageDome : register(b8)
{
    float4x4 LightViewProjection;
    float3 DomePosition;
    float DepthBiasFactor;
};
