#ifndef MOLE_GAIT_INCLUDED
#define MOLE_GAIT_INCLUDED
#include "moleGaitRig.hlsli"
cbuffer MoleGait : register(b10)
{
    float MoleWalkPhase;
    float MoleWalkStrength;
    float2 MoleWalkPadding;
};

VS_IN animateMole(VS_IN v)
{
    if (MoleWalkStrength <= 0 || v.TexCoord.x < 0.5) return v;
    int limb = clamp((int)round(v.TexCoord.x), 1, 4);
    float side = (limb == 2 || limb == 3) ? -1 : 1;
    float wave = sin(MoleWalkPhase) * side;
    float swing = max(0, wave);
    float angle = swing * MoleWalkStrength * (limb <= 2 ? 0.22 : -0.30);
    float s, c;
    sincos(angle, s, c);
    float3 pivot = MOLE_PIVOTS[limb - 1];
    float3 p = v.Position.xyz - pivot;
    p.yz = float2(c * p.y - s * p.z, s * p.y + c * p.z);
    // Opposite diagonal limbs plant while this pair lifts and reaches forward.
    p.y += swing * swing * MoleWalkStrength * 0.65;
    p.z -= wave * MoleWalkStrength * 0.65;
    v.Position.xyz = p + pivot;
    v.Normal.yz = float2(c * v.Normal.y - s * v.Normal.z,
        s * v.Normal.y + c * v.Normal.z);
    return v;
}
#endif
