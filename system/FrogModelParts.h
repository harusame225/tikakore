// tools/import_breath_frog.pyで生成。座標はAssimp変換後の値。
#pragma once
#include <array>
namespace FrogWalk {
struct ModelPart { const char* meshId; float x, y, z, minY, reach; };
inline constexpr std::array<ModelPart, 5> PARTS{{
    {"breath_frog_body.obj", 0.000000000f, 0.000000000f, 0.000000000f, 0.365310178f, 10.000500504f},
    {"breath_frog_fore_l.obj", -3.477442066f, 4.354714742f, 0.446248064f, -4.321530252f, 10.822628171f},
    {"breath_frog_fore_r.obj", 3.463555244f, 4.354714742f, 0.446248064f, -4.321530252f, 10.851353332f},
    {"breath_frog_hind_l.obj", -4.124484188f, 2.884164464f, 5.622585041f, -2.884164442f, 8.131722677f},
    {"breath_frog_hind_r.obj", 4.110597366f, 2.884164464f, 5.622585041f, -2.884164464f, 8.143882037f},
}};
}
