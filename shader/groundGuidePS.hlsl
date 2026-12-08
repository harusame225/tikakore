#include "common.hlsl"

cbuffer GroundGuide : register(b10)
{
    float Radius;
    float Extent;
    float LineLength;
    float HalfWidth;
};

float4 main(in PS_IN In) : SV_Target
{
    float2 point = (In.TexCoord * 2.0f - 1.0f) * Extent;
    float distanceToStroke = LineLength > 0.0f ? abs(point.y) : abs(length(point) - Radius);
    float aa = max(fwidth(distanceToStroke), 0.06f);
    float core = 1.0f - smoothstep(HalfWidth - aa, HalfWidth + aa, distanceToStroke);
    // 照準だけに局所的なブルームを加える。広いぼかしは薄く、光の芯を残す。
    float blurDistance = max(distanceToStroke - HalfWidth, 0.0f);
    float glow = 0.20f * exp(-0.5f * blurDistance * blurDistance);
    float intensity = core * 0.85f + glow;
    if (LineLength > 0.0f)
    {
        float endDistance = min(In.TexCoord.x, 1.0f - In.TexCoord.x) * LineLength;
        intensity *= smoothstep(0.0f, 0.8f, endDistance);
    }
    else
    {
        // 円の拡大中も、狙った中心を示す光点の大きさを一定に保つ。
        float radius = length(point);
        float dot = exp(-2.0f * radius * radius);
        intensity += dot;
    }
    float alpha = saturate(intensity * In.Diffuse.a);
    clip(alpha - 0.001f);
    return float4(In.Diffuse.rgb, alpha);
}
