#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace GrassPlacement
{
    // Grass size and amount: edit these values, then rebuild and restart the game.
    constexpr float GRASS_MIN_HEIGHT = 6.5f;
    constexpr float GRASS_MAX_HEIGHT = 10.0f;
    constexpr float GRASS_DENSITY = 0.48f; // Higher = more plants; lower = fewer plants.

    // The map's 50-unit square is split 2x2: one jittered candidate per 25-unit cell.
    constexpr float CELL_SIZE = 25.0f;
    constexpr float CLEARANCE = 7.0f;
    constexpr uint32_t SEED = 0x51A63u;
    struct Instance { float x, z, yaw, height, tint; };

    inline uint32_t hash(uint32_t value)
    {
        value ^= value >> 16; value *= 0x7feb352du;
        value ^= value >> 15; value *= 0x846ca68bu;
        return value ^ (value >> 16);
    }
    inline float random(uint32_t seed) { return (hash(seed) >> 8) * (1.0f / 16777216.0f); }
    inline float gradient(int x, int z, float dx, float dz, uint32_t seed)
    {
        const auto h = hash(uint32_t(x) * 0x9e3779b9u ^ uint32_t(z) * 0x85ebca6bu ^ seed) & 7;
        const float u = h < 4 ? dx : dz, v = h < 4 ? dz : dx;
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }
    inline float perlin(float x, float z, uint32_t seed = SEED)
    {
        const int ix = int(std::floor(x)), iz = int(std::floor(z));
        const float dx = x - ix, dz = z - iz;
        const auto fade = [](float t) { return t*t*t*(t*(t*6-15)+10); };
        const auto mix = [](float a,float b,float t) { return a+(b-a)*t; };
        return mix(mix(gradient(ix,iz,dx,dz,seed), gradient(ix+1,iz,dx-1,dz,seed), fade(dx)),
            mix(gradient(ix,iz+1,dx,dz-1,seed), gradient(ix+1,iz+1,dx-1,dz-1,seed), fade(dx)), fade(dz));
    }

    template<class Allowed>
    std::vector<Instance> generate(int stage, Allowed allowed, uint32_t seed = SEED)
    {
        std::vector<Instance> result;
        if (stage != 1) return result;
        for (int row=0;row<40;++row)
            for (int col=0;col<40;++col)
            {
                const uint32_t key = hash(uint32_t(row*40+col) ^ seed);
                const float x = -500 + (col+0.5f)*CELL_SIZE + (random(key+1)-0.5f)*CELL_SIZE*0.8f;
                const float z = -500 + (row+0.5f)*CELL_SIZE + (random(key+2)-0.5f)*CELL_SIZE*0.8f;
                // Two octaves create broad patches, with smaller variation inside each patch.
                const float noise = perlin(x/160,z/160,seed)*0.75f + perlin(x/65,z/65,seed+1)*0.25f;
                const float density = std::clamp(GRASS_DENSITY + noise*0.8f, 0.08f, 0.90f);
                if (random(key+3) >= density || !allowed(x,z,CLEARANCE)) continue;
                result.push_back({x,z,random(key+4)*6.283185307f,
                    GRASS_MIN_HEIGHT+random(key+5)*(GRASS_MAX_HEIGHT-GRASS_MIN_HEIGHT),
                    0.85f+random(key+6)*0.25f});
            }
        return result;
    }
}
