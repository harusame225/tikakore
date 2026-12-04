#include "common.hlsl"

float4 main(in PS_IN In) : SV_Target
{
    // 画像ファイルを追加せず、輪郭をぼかした雲形の透明度を生成する。
    float2 p = In.TexCoord * 2.0f - 1.0f;
    float radius = length(p);
    float clouds = 0.5f + 0.25f * sin(p.x * 9.0f + p.y * 5.0f)
        + 0.25f * sin(p.y * 11.0f - p.x * 4.0f);
    float edge = 1.0f - smoothstep(0.25f, 1.0f, radius);
    float alpha = In.Diffuse.a * edge * (0.65f + 0.35f * clouds);
    clip(alpha - 0.001f);
    return float4(In.Diffuse.rgb, alpha);
}
