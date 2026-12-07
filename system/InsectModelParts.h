// tools/split_insect_models.pyで生成。支点はAssimp変換後のモデル座標。
#pragma once
#include <array>
namespace InsectWalk {
struct ModelPart { const char* meshId; float x, y, z, reach; };
inline constexpr std::array<ModelPart, 7> ANT_PARTS{{
    {"follower_ant_body.obj", 0.000000000f, 0.000000000f, -0.000000000f, 0.000000000f},
    {"follower_ant_front_l.obj", -1.337790000f, 4.275580000f, -2.929450000f, 4.434411429f},
    {"follower_ant_middle_l.obj", -1.337790000f, 4.275580000f, -1.416960000f, 5.160835873f},
    {"follower_ant_rear_l.obj", -1.337790000f, 4.275580000f, 0.339950000f, 5.017129075f},
    {"follower_ant_front_r.obj", 1.345100000f, 4.275580000f, -2.929450000f, 4.439543008f},
    {"follower_ant_middle_r.obj", 1.345100000f, 4.275580000f, -1.416960000f, 5.150864363f},
    {"follower_ant_rear_r.obj", 1.345100000f, 4.275580000f, 0.339950000f, 5.011869299f},
}};
inline constexpr std::array<ModelPart, 7> BEETLE_PARTS{{
    {"normal_beetle_body.obj", 0.000000000f, 0.000000000f, -0.000000000f, 0.000000000f},
    {"normal_beetle_front_l.obj", -2.101800000f, 1.517300000f, -3.942200000f, 2.548794736f},
    {"normal_beetle_middle_l.obj", -2.657000000f, 1.438000000f, -0.611000000f, 3.961664785f},
    {"normal_beetle_rear_l.obj", -2.379000000f, 1.359000000f, 2.800000000f, 3.289812150f},
    {"normal_beetle_front_r.obj", 2.101800000f, 1.517300000f, -3.942200000f, 2.546752792f},
    {"normal_beetle_middle_r.obj", 2.657000000f, 1.438000000f, -0.611000000f, 3.978104692f},
    {"normal_beetle_rear_r.obj", 2.379000000f, 1.359000000f, 2.800000000f, 3.307537820f},
}};
inline constexpr ModelPart BEETLE_HEAD{"normal_beetle_head.obj", 0.000000000f, 1.900000000f, -5.100000000f, 0.000000000f};
}
