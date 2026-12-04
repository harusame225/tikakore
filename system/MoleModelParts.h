// tools/import_chase_mole.pyで生成。座標はAssimp変換後の値。
#pragma once
#include <array>
namespace MoleWalk {
struct ModelPart { const char* meshId; float x, y, z, minY, reach; };
inline constexpr std::array<ModelPart, 5> PARTS{{
    {"chase_mole_body.obj", 0.000000000f, 0.000000000f, 0.000000000f, 0.722034813f, 9.999950000f},
    {"chase_mole_fore_l.obj", -3.008478135f, 3.188986823f, -2.779602716f, -2.801361083f, 7.220347284f},
    {"chase_mole_fore_r.obj", 3.008478135f, 3.188986823f, -2.779602716f, -2.801361083f, 7.220347284f},
    {"chase_mole_hind_l.obj", -2.587291196f, 2.466952071f, 5.102609999f, -2.466952071f, 2.306655723f},
    {"chase_mole_hind_r.obj", 2.587291196f, 2.466952071f, 5.102609999f, -2.466952071f, 2.306655723f},
}};
}
