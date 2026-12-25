// layouts.h: made by character-creator\\tools\\make_layouts.py from the game's own houses (v1.21). Each layout's real front door in the
// layout's own coordinates: where it is, which way is out, how far in from it there is open floor to
// stand on, and how much higher the floor is there than in the living room.
#pragma once
namespace {
struct FrontDoor { const char* design; float x, y, ox, oy, in, dz; };
const FrontDoor kFronts[] = {
    {"int_trl_5_gfa", 1.67f, -1.97f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_trl_2_gfa", 2.18f, -2.18f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_trl_6_gfa", 2.56f, -2.68f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_trl_3_gfa", 2.31f, -4.63f, 0.f, -1.f, 1.4f, 0.0f},
    {"int_trl_1_gfa", 1.39f, 2.11f, 1.f, 0.f, 1.2f, 0.0f},
    {"int_hse_1_gfa", -0.26f, -4.56f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_2_gfa", -1.39f, -8.01f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_3_gfa", -0.71f, -5.81f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_5_gfa", 0.80f, -5.87f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_6_gfa", -0.72f, -5.87f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_7_gfa", 0.27f, -10.17f, 0.f, -1.f, 1.2f, 0.0f},
    {"int_hse_9_gfa", 6.80f, 7.10f, 0.f, 1.f, 1.2f, 0.0f},
    {"int_hse_10_gfa", -1.44f, -4.19f, 0.f, -1.f, 1.2f, 0.0f},
    {"ma_cfm04_hse_1_gfa", -0.01f, -5.77f, 0.f, -1.f, 1.2f, 0.0f},
    {"tw3_15_hse_1_gfa", 0.02f, -0.05f, 0.f, -1.f, 1.2f, 0.0f},
    {"tw4_31_hse_3_gfa", -3.76f, -5.63f, 0.f, -1.f, 1.2f, 0.0f},
    {"tw5_01_hse_1_gfa", -4.81f, -5.87f, 0.f, -1.f, 1.2f, 0.0f},
    {"tw5_02_hse_1_gfa", -4.76f, -5.85f, 0.f, -1.f, 1.2f, 0.0f},
    {"vk05_man_1_gfa", 6.63f, -8.49f, 0.f, -1.f, 1.2f, 0.4f},
    {"int_man_7_gfa", 8.85f, 0.27f, 1.f, 0.f, 1.4f, 0.0f},  // a double door, onto the carport
    {"int_hsb_1_gfa", -1.60f, 12.50f, 0.f, 1.f, 1.2f, 0.0f},  // the houseboat: the glass door to its deck, by the gangway
};
}  // namespace
