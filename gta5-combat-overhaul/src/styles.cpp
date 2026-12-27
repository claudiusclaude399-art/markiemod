#include "styles.h"
using namespace D;

namespace {
constexpr Clip HA{Core, "hit_heavy_punch_a"}, HB{Core, "hit_heavy_punch_b"}, HC{Core, "hit_heavy_punch_c"};
constexpr Clip HAv{Var, "hit_heavy_punch_a_var_1"}, HBv{Var, "hit_heavy_punch_b_var_1"}, HCv{Var, "hit_heavy_punch_c_var_1"};
constexpr Clip HL{Core, "hit_light_finishing_punch"}, HF{Core, "hit_heavy_finishing_move"};

// ---- Southside Flow: hands first. Long, quick strings that speed up while you stay untouched.
constexpr Move kSouthChain[] = {
    {{Core, "short_0_punch"}, {}, 6, 11, Weight::Light, 1.22f, 0.50f},
    {{Var, "heavy_punch_b_var_1"}, HBv, 7, 13, Weight::Light, 1.30f, 0.52f},
    {{Core, "short_0_punch"}, {}, 6, 11, Weight::Light, 1.30f, 0.48f},
    {{Core, "heavy_punch_a"}, HA, 9, 17, Weight::Medium, 1.25f, 0.56f},
    {{Core, "light_finishing_punch"}, HL, 14, 32, Weight::Heavy, 1.15f, 0.68f},
};
constexpr Move kSouthAlt[] = {
    {{Core, "short_0_punch"}, {}, 6, 11, Weight::Light, 1.26f, 0.50f},
    {{Core, "heavy_punch_b"}, HB, 7, 13, Weight::Light, 1.30f, 0.52f},
    {{Var, "heavy_punch_a_var_1"}, HAv, 8, 15, Weight::Medium, 1.28f, 0.54f},
    {{Var, "heavy_punch_c_var_1"}, HCv, 9, 17, Weight::Medium, 1.24f, 0.56f},
    {{Var, "heavy_punch_b_var_2"}, HB, 14, 32, Weight::Heavy, 1.18f, 0.68f},
};
constexpr Move kSouthHeavy[] = {
    {{Core, "heavy_punch_c"}, HC, 15, 34, Weight::Heavy, 1.18f, 0.66f},
    {{Var, "heavy_punch_b_var_2"}, HB, 15, 34, Weight::Heavy, 1.18f, 0.66f},
};
constexpr Move kSouthGround[] = {
    {{Core, "ground_attack_0"}, {}, 12, 0, Weight::Medium, 1.12f, 0.66f},
    {{Core, "ground_attack_on_spot"}, {}, 12, 0, Weight::Medium, 1.12f, 0.66f},
};
constexpr Takedown kSouthFront[] = {
    {{Var, "plyr_takedown_front_cross_r"}, {Var, "victim_takedown_front_cross_r"}, 1.05f, "TD_melee_face_l"},
    {{Core, "plyr_takedown_front_uppercut"}, {Core, "victim_takedown_front_uppercut"}, 0.95f, "MTD_melee_face_jaw"},
    {{Var, "plyr_takedown_front_low_punch"}, {Var, "victim_takedown_front_low_punch"}, 0.95f, "Skin_Melee_0"},
};
constexpr Takedown kSouthRear[] = {{{Core, "plyr_takedown_rear_lefthook"}, {Core, "victim_takedown_rear_lefthook"}, 0.95f, "TD_melee_face_l"}};

// ---- Old Guard: short, ugly and economical. Elbows, backhands and reversals.
constexpr Move kOldChain[] = {
    {{Core, "short_0_punch"}, {}, 8, 17, Weight::Light, 0.98f, 0.56f},
    {{Core, "heavy_punch_b"}, HB, 10, 22, Weight::Medium, 1.02f, 0.60f},
    {{Var, "heavy_punch_a_var_1"}, HAv, 11, 25, Weight::Medium, 1.00f, 0.60f},
    {{Core, "heavy_finishing_punch"}, HF, 19, 46, Weight::Launch, 1.02f, 0.74f},
};
constexpr Move kOldAlt[] = {
    {{Core, "heavy_punch_a"}, HA, 9, 19, Weight::Medium, 1.00f, 0.58f},
    {{Core, "shove"}, {}, 5, 26, Weight::Medium, 1.10f, 0.56f},
    {{Core, "light_finishing_punch"}, HL, 20, 48, Weight::Launch, 1.00f, 0.74f},
};
constexpr Move kOldHeavy[] = {
    {{Core, "heavy_finishing_punch"}, HF, 21, 50, Weight::Heavy, 1.04f, 0.72f},
    {{Core, "heavy_punch_c"}, HC, 19, 46, Weight::Heavy, 0.98f, 0.70f},
};
constexpr Move kOldGround[] = {
    {{Core, "ground_attack_on_spot"}, {}, 15, 0, Weight::Heavy, 1.0f, 0.70f},
    {{Var, "ground_attack_0_var_a"}, {}, 14, 0, Weight::Medium, 1.0f, 0.70f},
};
constexpr Takedown kOldFront[] = {
    {{Core, "plyr_takedown_front_elbow"}, {Core, "victim_takedown_front_elbow"}, 0.90f, "TD_melee_face_l"},
    {{Var, "plyr_takedown_front_backslap"}, {Var, "victim_takedown_front_backslap"}, 1.00f, "MTD_melee_face_r"},
    {{Var, "plyr_takedown_front_slap"}, {Var, "victim_takedown_front_slap"}, 1.00f, "TD_melee_face_l"},
};
constexpr Takedown kOldRear[] = {
    {{Var, "plyr_takedown_rear_righthook"}, {Var, "victim_takedown_rear_righthook"}, 0.95f, "MTD_melee_face_r"},
    {{Var, "plyr_takedown_rear_backhit"}, {Var, "victim_takedown_rear_backhit"}, 0.95f, "Skin_Melee_0"},
};

// ---- Badlands Rage: wild swings that cannot be interrupted, stomps, and the psycho takedowns.
constexpr Move kBadChain[] = {
    {{Wild, "heavy_punch_a"}, HA, 11, 20, Weight::Medium, 1.12f, 0.62f, MF_ARMOR},
    {{WildVar, "heavy_punch_b_var_1"}, HBv, 11, 20, Weight::Medium, 1.12f, 0.62f, MF_ARMOR},
    {{Core, "heavy_punch_c"}, HC, 13, 26, Weight::Medium, 1.10f, 0.64f, MF_ARMOR},
    {{WildVar, "heavy_punch_c_var_1"}, HCv, 20, 44, Weight::Launch, 1.08f, 0.76f, MF_ARMOR},
};
constexpr Move kBadAlt[] = {
    {{Wild, "heavy_punch_c"}, HC, 12, 22, Weight::Medium, 1.12f, 0.62f, MF_ARMOR},
    {{WildVar, "heavy_punch_a_var_1"}, HAv, 12, 23, Weight::Medium, 1.12f, 0.62f, MF_ARMOR},
    {{Wild, "heavy_punch_b"}, HB, 12, 22, Weight::Medium, 1.12f, 0.62f, MF_ARMOR},
    {{Core, "kick_close_b"}, {}, 20, 44, Weight::Launch, 1.08f, 0.76f, uint8_t(MF_ARMOR | MF_KICK)},
};
constexpr Move kBadHeavy[] = {
    {{Core, "kick_close_b"}, {}, 20, 42, Weight::Launch, 1.08f, 0.74f, uint8_t(MF_ARMOR | MF_KICK)},
    {{WildVar, "heavy_punch_a_var_1"}, HAv, 21, 44, Weight::Heavy, 1.08f, 0.72f, MF_ARMOR},
};
constexpr Move kBadGround[] = {
    {{Psycho, "ground_attack_on_spot_psycho_a"}, {}, 17, 0, Weight::Heavy, 1.10f, 0.66f, MF_KICK},
    {{Psycho, "ground_attack_on_spot_psycho_b"}, {}, 17, 0, Weight::Heavy, 1.10f, 0.66f, MF_KICK},
    {{Psycho, "ground_attack_on_spot_psycho_c"}, {}, 17, 0, Weight::Heavy, 1.10f, 0.66f, MF_KICK},
    {{Psycho, "ground_attack_0_psycho"}, {}, 17, 0, Weight::Heavy, 1.10f, 0.66f, MF_KICK},
};
constexpr Takedown kBadFront[] = {
    {{Psycho, "plyr_psycho_front_takedown"}, {Psycho, "victim_psycho_front_takedown"}, 1.00f, "SCR_TrevorTreeBang"},
    {{Var, "plyr_takedown_front_headbutt"}, {Var, "victim_takedown_front_headbutt"}, 0.85f, "Splashback_Face_0"},
    {{Psycho, "plyr_psycho_front_takedown_b"}, {Psycho, "victim_psycho_front_takedown_b"}, 1.00f, "MTD_melee_face_jaw"},
    {{Psycho, "plyr_psycho_front_takedown_c"}, {Psycho, "victim_psycho_front_takedown_c"}, 1.00f, "Splashback_Face_1"},
};
constexpr Takedown kBadRear[] = {
    {{Psycho, "plyr_psycho_rear_takedown"}, {Psycho, "victim_psycho_rear_takedown"}, 0.95f, "MTD_melee_face_r"},
    {{Psycho, "plyr_psycho_rear_takedown_b"}, {Psycho, "victim_psycho_rear_takedown_b"}, 0.95f, "Splashback_Face_0"},
};

// ---- Crossfire: ring-trained hands and feet. Kicks, leg sweeps and chokes.
constexpr Move kCrossChain[] = {
    {{Core, "short_0_punch"}, {}, 7, 12, Weight::Light, 1.12f, 0.52f},
    {{Core, "kick_close_a"}, {}, 9, 18, Weight::Medium, 1.14f, 0.58f, MF_KICK},
    {{Var, "heavy_punch_c_var_1"}, HCv, 10, 19, Weight::Medium, 1.14f, 0.58f},
    {{Core, "kick_far_a"}, {}, 17, 40, Weight::Launch, 1.10f, 0.72f, MF_KICK},
};
constexpr Move kCrossAlt[] = {
    {{Core, "kick_close_a"}, {}, 8, 15, Weight::Light, 1.20f, 0.54f, MF_KICK},
    {{Core, "heavy_punch_a"}, HA, 9, 18, Weight::Medium, 1.16f, 0.56f},
    {{Core, "short_0_punch"}, {}, 7, 12, Weight::Light, 1.20f, 0.50f},
    {{Core, "low_attack_0"}, {}, 14, 36, Weight::Heavy, 1.18f, 0.72f, uint8_t(MF_SWEEP | MF_KICK)},
};
constexpr Move kCrossHeavy[] = {
    {{Core, "low_attack_0"}, {}, 12, 40, Weight::Heavy, 1.18f, 0.70f, uint8_t(MF_SWEEP | MF_KICK)},
    {{Core, "kick_close_b"}, {}, 18, 38, Weight::Heavy, 1.12f, 0.70f, MF_KICK},
};
constexpr Move kCrossGround[] = {
    {{Var, "ground_attack_on_spot_var_a"}, {}, 13, 0, Weight::Medium, 1.08f, 0.66f},
    {{Var, "ground_attack_0_var_b"}, {}, 13, 0, Weight::Medium, 1.08f, 0.66f},
};
constexpr Takedown kCrossFront[] = {
    {{Var, "plyr_takedown_front_low_punch"}, {Var, "victim_takedown_front_low_punch"}, 0.95f, "Skin_Melee_0"},
    {{Var, "plyr_takedown_front_cross_r"}, {Var, "victim_takedown_front_cross_r"}, 1.05f, "TD_melee_face_l"},
    {{Core, "plyr_takedown_front_uppercut"}, {Core, "victim_takedown_front_uppercut"}, 0.95f, "MTD_melee_face_jaw"},
};
constexpr Takedown kCrossRear[] = {
    {{Stealth, "plyr_stealth_kill_unarmed_non_lethal_a"}, {Stealth, "victim_stealth_kill_unarmed_non_lethal_a"}, 0.80f, "Skin_Melee_0", 1.15f},
    {{Stealth, "plyr_stealth_kill_unarmed_non_lethal_b"}, {Stealth, "victim_stealth_kill_unarmed_non_lethal_b"}, 0.80f, "Skin_Melee_0", 1.15f},
};

// ---- Choreographed finishers, one pair per style
constexpr Clip DL{Core, "melee_damage_left"}, DR{Core, "melee_damage_right"}, LA{Core, "melee_damage_legs_a"}, LB{Core, "melee_damage_legs_b"};
constexpr auto Li = Weight::Light, Me = Weight::Medium, He = Weight::Heavy, La = Weight::Launch;
constexpr Routine kSouthRoutines[] = {
    {{{{Core, "dodge_generic_l"}, {Core, "recoil_heavy_left"}, 1.45f, 1.00f, 0.36f, Li},   // slip outside, then hands everywhere
      {{Core, "short_0_punch"}, DL, 1.45f, 0.95f, 0.44f, Li},
      {{Var, "heavy_punch_b_var_1"}, HBv, 1.45f, 0.95f, 0.46f, Me},
      {{Var, "heavy_punch_a_var_1"}, HAv, 1.40f, 0.95f, 0.48f, Me},
      {{Core, "light_finishing_punch"}, HL, 1.10f, 0.98f, 0.80f, La}}, 5, "TD_melee_face_l"},
    {{{{Core, "short_0_punch"}, DR, 1.50f, 0.95f, 0.42f, Li},
      {{Core, "short_0_punch"}, DL, 1.55f, 0.95f, 0.42f, Li},
      {{Core, "heavy_punch_c"}, HC, 1.35f, 0.96f, 0.50f, Me},
      {{Var, "heavy_punch_b_var_2"}, HL, 1.12f, 0.98f, 0.80f, La}}, 4, "MTD_melee_face_jaw"}};
constexpr Routine kOldRoutines[] = {
    {{{{Core, "counter_attack_l"}, {Core, "hit_counter_attack_l"}, 1.12f, 0.98f, 0.55f, He},   // turn them, shove them off, put them out
      {{Core, "shove"}, DR, 1.10f, 0.92f, 0.52f, Me},
      {{Core, "heavy_finishing_punch"}, HF, 1.02f, 1.02f, 0.80f, La}}, 3, "MTD_melee_face_r"},
    {{{{Var, "heavy_punch_a_var_1"}, HAv, 1.08f, 0.95f, 0.50f, Me},
      {{Core, "kick_close_a"}, LA, 1.08f, 1.05f, 0.52f, Me},
      {{Core, "heavy_finishing_punch"}, HF, 1.04f, 1.00f, 0.80f, La}}, 3, "TD_melee_face_l"},
    {{{{Core, "walking_punch"}, DL, 1.12f, 0.96f, 0.50f, Me},   // walks them down
      {{Core, "heavy_punch_b"}, HB, 1.12f, 0.94f, 0.50f, Me},
      {{Core, "counter_attack_r"}, {Core, "hit_counter_attack_r"}, 1.10f, 0.96f, 0.56f, He},
      {{Core, "light_finishing_punch"}, HL, 0.98f, 1.00f, 0.80f, La}}, 4, "MTD_melee_face_jaw"}};
constexpr Routine kBadRoutines[] = {
    {{{{Wild, "heavy_punch_a"}, HA, 1.25f, 0.95f, 0.48f, Me},   // no plan, just arms
      {{WildVar, "heavy_punch_b_var_1"}, HBv, 1.28f, 0.95f, 0.48f, Me},
      {{Wild, "heavy_punch_c"}, HC, 1.30f, 0.95f, 0.48f, He},
      {{Core, "kick_close_b"}, HF, 1.08f, 1.08f, 0.80f, La}}, 4, "Splashback_Face_0"},
    {{{{Core, "kick_close_a"}, LB, 1.15f, 1.05f, 0.50f, Me},
      {{Wild, "heavy_punch_b"}, HB, 1.25f, 0.92f, 0.48f, He},
      {{WildVar, "heavy_punch_c_var_1"}, HF, 1.08f, 0.98f, 0.80f, La}}, 3, "Splashback_Face_1"},
    {{{{Core, "shove"}, DR, 1.25f, 0.92f, 0.46f, Me},   // shove, chase, shove, swing
      {{Core, "running_punch_long_range"}, HC, 1.25f, 1.00f, 0.50f, He},
      {{Core, "shove"}, DL, 1.30f, 0.92f, 0.46f, Me},
      {{WildVar, "heavy_punch_a_var_1"}, HF, 1.06f, 0.98f, 0.80f, La}}, 4, "SCR_TrevorTreeBang"}};
constexpr Routine kCrossRoutines[] = {
    {{{{Core, "kick_close_a"}, LA, 1.25f, 1.08f, 0.46f, Me},   // legs, body, head, out
      {{Core, "heavy_punch_a"}, HA, 1.30f, 0.95f, 0.46f, Me},
      {{Core, "counter_attack_r"}, {Core, "hit_counter_attack_r"}, 1.20f, 0.98f, 0.55f, He},
      {{Core, "kick_close_b"}, HF, 1.12f, 1.10f, 0.80f, La}}, 4, "MTD_melee_face_jaw"},
    {{{{Core, "short_0_punch"}, DL, 1.40f, 0.95f, 0.42f, Li},
      {{Var, "heavy_punch_c_var_1"}, HCv, 1.30f, 0.95f, 0.46f, Me},
      {{Core, "kick_close_a"}, LB, 1.25f, 1.05f, 0.46f, Me},
      {{Core, "kick_far_a"}, HF, 1.10f, 1.18f, 0.80f, La}}, 4, "TD_melee_face_l"}};

const Style kStyles[4] = {
    {Southside, "SOUTHSIDE FLOW", "Stay untouched to speed up. Slip a punch, then counter.", 126, 210, 126,
     {kSouthChain, kSouthHeavy,
      {{Core, "long_0_punch"}, {}, 8, 14, Weight::Light, 1.20f, 0.60f},
      {{Core, "running_punch"}, HL, 14, 30, Weight::Heavy, 1.12f, 0.72f},
      kSouthGround, kSouthFront, kSouthRear, {{Core, "short_90_punch"}, {Core, "short_-90_punch"}, {Core, "short_180_punch"}}, kSouthAlt, kSouthRoutines},
     1.10f, 0.95f, 0.95f, 1.00f, 230, 380, 1.25f, 0.85f, 0.90f,
     {Var, "melee_intro_a"}, {Taunt, "taunt_02"}},
    {OldGuard, "OLD GUARD", "Hits hard, wastes nothing. Reversals disarm. Tougher when hurt.", 101, 180, 212,
     {kOldChain, kOldHeavy,
      {{Core, "walking_punch"}, {}, 10, 20, Weight::Medium, 1.04f, 0.62f},
      {{Core, "running_shove"}, {}, 9, 40, Weight::Launch, 1.05f, 0.72f},
      kOldGround, kOldFront, kOldRear, {{Core, "long_90_punch"}, {Core, "long_-90_punch"}, {Core, "long_180_punch"}}, kOldAlt, kOldRoutines},
     0.97f, 1.12f, 1.20f, 0.90f, 280, 260, 0.90f, 0.70f, 0.70f,
     {Var, "melee_intro_b"}, {Taunt, "gesture_right"}},
    {Badlands, "BADLANDS RAGE", "Swings through hits. The closer to death, the harder he lands.", 255, 163, 87,
     {kBadChain, kBadHeavy,
      {{Core, "running_punch_long_range"}, HC, 14, 26, Weight::Medium, 1.10f, 0.68f, MF_ARMOR},
      {{Core, "running_punch_long_range"}, HF, 18, 44, Weight::Launch, 1.12f, 0.74f, MF_ARMOR},
      kBadGround, kBadFront, kBadRear, {{Wild, "long_90_punch"}, {Wild, "long_-90_punch"}, {Wild, "long_180_punch"}}, kBadAlt, kBadRoutines},
     1.02f, 1.08f, 1.05f, 1.10f, 0, 270, 0.80f, 1.15f, 0.35f,
     {Var, "melee_intro_c"}, {Taunt, "taunt_05"}},
    {Crossfire, "CROSSFIRE", "Mix hands and feet for bonus damage. Sweeps, kicks and chokes.", 178, 143, 255,
     {kCrossChain, kCrossHeavy,
      {{Core, "kick_far_a"}, {}, 11, 20, Weight::Medium, 1.14f, 0.66f, MF_KICK},
      {{Core, "running_shove"}, {}, 10, 44, Weight::Launch, 1.10f, 0.72f},
      kCrossGround, kCrossFront, kCrossRear, {{Core, "low_attack_90"}, {Core, "low_attack_-90"}, {Core, "low_attack_180"}, MF_KICK}, kCrossAlt, kCrossRoutines},
     1.05f, 1.00f, 1.05f, 0.97f, 230, 340, 1.15f, 0.90f, 0.85f,
     {Taunt, "taunt_06"}, {Taunt, "taunt_03"}},
};

// ---- Melee weapons
constexpr uint8_t W = MF_WEAPON, B = MF_WEAPON | MF_BLADE;
constexpr Move kLargeChain[] = {
    {{Large, "short_0_attack"}, {Large, "melee_damage_front"}, 16, 26, Weight::Medium, 1.02f, 0.62f, W},
    {{Large, "short_0_attack"}, {Large, "melee_damage_left"}, 17, 28, Weight::Medium, 1.10f, 0.62f, W},
    {{Large, "plyr_walking_attack"}, {}, 26, 60, Weight::Launch, 1.05f, 0.74f, W},
};
constexpr Move kLargeHeavy[] = {{{Large, "long_0_attack"}, {}, 27, 60, Weight::Launch, 1.02f, 0.74f, W}};
constexpr Move kLargeGround[] = {
    {{Large, "ground_attack_on_spot"}, {}, 26, 0, Weight::Heavy, 1.0f, 0.72f, W},
    {{Large, "ground_attack_0"}, {}, 26, 0, Weight::Heavy, 1.0f, 0.72f, W}};
constexpr Takedown kLargeFront[] = {
    {{Large, "plyr_front_takedown_bat_headhit"}, {Large, "victim_front_takedown_bat_headhit"}, 1.25f, "TD_MELEE_FRONT"},
    {{LargeVar, "plyr_front_takedown_bat_jawhit"}, {LargeVar, "victim_front_takedown_bat_jawhit"}, 1.25f, "MTD_melee_face_jaw"},
    {{LargeVar, "plyr_front_takedown_bat_l_facehit"}, {LargeVar, "victim_front_takedown_bat_l_facehit"}, 1.25f, "TD_melee_face_l"}};
constexpr Takedown kLargeRear[] = {{{Large, "plyr_rear_takedown_bat_r_facehit"}, {Large, "victim_rear_takedown_bat_r_facehit"}, 1.2f, "TD_MELEE_REAR"}};

constexpr Move kSmallChain[] = {
    {{Small, "small_melee_wpn_short_range_0"}, {Small, "melee_damage_front"}, 13, 20, Weight::Medium, 1.08f, 0.58f, W},
    {{Small, "small_melee_wpn_short_range_0"}, {Small, "melee_damage_right"}, 14, 22, Weight::Medium, 1.16f, 0.58f, W},
    {{Small, "plyr_walking_attack_a"}, {}, 21, 46, Weight::Heavy, 1.05f, 0.72f, W}};
constexpr Move kSmallHeavy[] = {{{Small, "small_melee_wpn_long_range_0"}, {}, 21, 46, Weight::Heavy, 1.05f, 0.72f, W}};
constexpr Move kSmallGround[] = {
    {{Small, "ground_attack_on_spot"}, {}, 21, 0, Weight::Heavy, 1.0f, 0.70f, W},
    {{Small, "ground_attack_0"}, {}, 21, 0, Weight::Heavy, 1.0f, 0.70f, W}};
constexpr Takedown kSmallFront[] = {
    {{Small, "plyr_front_takedown"}, {Small, "victim_front_takedown"}, 1.1f, "TD_MELEE_FRONT"},
    {{SmallVar, "plyr_small_melee_wpn_front_takedown"}, {SmallVar, "victim_small_melee_wpn_front_takedown"}, 1.1f, "MTD_melee_face_jaw"}};
constexpr Takedown kSmallRear[] = {
    {{Small, "plyr_rear_takedown"}, {Small, "victim_rear_takedown"}, 1.05f, "TD_MELEE_REAR"},
    {{SmallVar, "plyr_small_melee_wpn_rear_takedown"}, {SmallVar, "victim_small_melee_wpn_rear_takedown"}, 1.05f, "TD_MELEE_REAR"}};

constexpr Move kBladeChain[] = {
    {{Knife, "knife_short_range_0"}, {Knife, "melee_damage_front"}, 19, 15, Weight::Light, 1.12f, 0.56f, B},
    {{Knife, "knife_short_range_0"}, {Knife, "melee_damage_left"}, 20, 16, Weight::Light, 1.20f, 0.56f, B},
    {{Knife, "plyr_walking_attack_b"}, {}, 28, 34, Weight::Heavy, 1.08f, 0.70f, B}};
constexpr Move kBladeHeavy[] = {{{Knife, "knife_long_range_0"}, {}, 28, 36, Weight::Heavy, 1.08f, 0.70f, B}};
constexpr Move kBladeGround[] = {
    {{Knife, "ground_attack_on_spot"}, {}, 30, 0, Weight::Heavy, 1.0f, 0.70f, B},
    {{Knife, "ground_attack_0"}, {}, 30, 0, Weight::Heavy, 1.0f, 0.70f, B}};
constexpr Takedown kBladeFront[] = {
    {{Knife, "plyr_knife_front_takedown"}, {Knife, "victim_knife_front_takedown"}, 1.0f, "TD_KNIFE_FRONT"},
    {{KnifeVar, "plyr_knife_front_takedown_variation_a"}, {KnifeVar, "victim_knife_front_takedown_variation_a"}, 1.0f, "TD_KNIFE_FRONT_VA"},
    {{KnifeVar, "plyr_knife_front_takedown_variation_b"}, {KnifeVar, "victim_knife_front_takedown_variation_b"}, 1.0f, "TD_KNIFE_FRONT_VB"}};
constexpr Takedown kBladeRear[] = {
    {{Knife, "plyr_knife_rear_takedown"}, {Knife, "victim_knife_rear_takedown"}, 0.9f, "TD_KNIFE_REAR"},
    {{KnifeVar, "plyr_knife_rear_takedown_variation_a"}, {KnifeVar, "victim_knife_rear_takedown_variation_a"}, 0.9f, "TD_KNIFE_REAR_VA"}};

const MoveSet kLargeSet{kLargeChain, kLargeHeavy, {{Large, "long_0_attack"}, {}, 18, 34, Weight::Medium, 1.08f, 0.66f, W},
                        {{Large, "plyr_running_attack"}, {}, 26, 60, Weight::Launch, 1.05f, 0.74f, W}, kLargeGround, kLargeFront, kLargeRear,
                        {{Large, "short_90_attack"}, {Large, "short_-90_attack"}, {Large, "short_180_attack"}, W}, {}, {}};
const MoveSet kSmallSet{kSmallChain, kSmallHeavy, {{Small, "small_melee_wpn_long_range_0"}, {}, 14, 24, Weight::Medium, 1.10f, 0.64f, W},
                        {{Small, "plyr_running_attack_a"}, {}, 21, 46, Weight::Heavy, 1.08f, 0.72f, W}, kSmallGround, kSmallFront, kSmallRear,
                        {{Small, "small_melee_wpn_short_range_+90"}, {Small, "small_melee_wpn_short_range_-90"}, {Small, "small_melee_wpn_short_range_+180"}, W}, {}, {}};
const MoveSet kBladeSet{kBladeChain, kBladeHeavy, {{Knife, "knife_long_range_0"}, {}, 21, 20, Weight::Medium, 1.14f, 0.64f, B},
                        {{Knife, "plyr_running_attack_a"}, {}, 28, 36, Weight::Heavy, 1.08f, 0.70f, B}, kBladeGround, kBladeFront, kBladeRear,
                        {{Knife, "knife_short_range_90"}, {Knife, "knife_short_range_-90"}, {Knife, "knife_short_range_180"}, B}, {}, {}};
}  // namespace

const Style& styleOf(int id) { return kStyles[clampv(id, 0, 3)]; }

const MoveSet* weaponSet(WeaponKind k) {
    switch (k) {
        case WeaponKind::Large: return &kLargeSet;
        case WeaponKind::Small: return &kSmallSet;
        case WeaponKind::Blade: return &kBladeSet;
        default: return nullptr;
    }
}

WeaponKind weaponKind(Hash w, Hash group) {
    if (w == joaat("WEAPON_UNARMED") || w == joaat("WEAPON_KNUCKLE") || w == 0) return WeaponKind::Fists;
    for (const char* n : {"WEAPON_BAT", "WEAPON_GOLFCLUB", "WEAPON_POOLCUE", "WEAPON_BATTLEAXE"})
        if (w == joaat(n)) return WeaponKind::Large;
    for (const char* n : {"WEAPON_KNIFE", "WEAPON_DAGGER", "WEAPON_BOTTLE", "WEAPON_SWITCHBLADE", "WEAPON_MACHETE"})
        if (w == joaat(n)) return WeaponKind::Blade;
    if (group == joaat("GROUP_MELEE")) return WeaponKind::Small;
    if (group == joaat("GROUP_UNARMED")) return WeaponKind::Fists;
    for (const char* n : {"GROUP_PISTOL", "GROUP_SMG", "GROUP_RIFLE", "GROUP_MG", "GROUP_SHOTGUN", "GROUP_SNIPER"})
        if (group == joaat(n)) return WeaponKind::Gun;
    return WeaponKind::Other;
}

const char* const kPlayerDicts[] = {Core, Var, Psycho, Wild, WildVar, Taunt, Crowd, Stealth, Foot, Fps,
                                    Large, LargeVar, Small, SmallVar, Knife, KnifeVar};
const int kPlayerDictCount = int(sizeof kPlayerDicts / sizeof *kPlayerDicts);
