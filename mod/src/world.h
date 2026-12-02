// Game state, read every frame on the ScriptHook script thread and published as a snapshot
// for the controller thread. Read-only towards the game, except the gameplay camera (gyro aim)
// and the small on-screen note shown while teaching a surface.
#pragma once

#include "common.h"
#include "dialogue.h"
#include "surfaces.h"

#include <deque>
#include <fstream>
#include <map>
#include <set>

namespace dsr2 {

struct GameSnapshot {
    bool valid = false;            // in game, player exists
    bool menu = false;             // a menu is open (pause, satchel, map, catalog...)
    bool blocked = true;           // pause menu, loading, fade, cutscene / no control: no triggers, no actions
    bool halted = true;            // pause menu, loading, fade: no effects at all (cutscenes are NOT halted: the
                                   // world keeps moving - steps, hooves, shots and hits are felt there too)
    bool cutscene = false;         // no control, but the world runs (cutscene / scripted moment)
    uint32_t weapon = 0, group = 0;
    bool armed = false;
    int clip = -1, clip_max = -1;
    bool reloading = false, shooting = false, aiming = false;
    bool free_aim = false, lock_on = false;   // aiming freely / the game's aim assist holds a target
    bool dead_eye = false;
    bool eagle_eye = false;
    int health_core = 100, stamina_core = 100;   // health_core: real health in % (100 when fortified)
    float stamina_norm = 1.0f;
    float grit = 0, weapon_dirt = 0, kick_mult = 1, tremor = 0;
    bool can_quickdraw = false;
    bool on_mount = false;
    float mount_speed = 0, mount_pitch = 0, mount_agitation = 0;
    int mount_stamina = 100;
    float mount_stamina_norm = 1.0f;
    bool on_fire = false;
    bool grappling = false;
    int grapple_state = 0;
    bool hogtying = false;
    std::string horse_surface = "ground";
    bool hoof_bones = false;       // the horse's leg bones were found
    float hoof_rate = 0;           // real hoof contacts per second over the last 1.5 s
    bool in_train = false, in_vehicle = false, in_boat = false;
    bool vehicle_braking = false;
    float vehicle_decel = 0;
    std::string vehicle_surface = "ground";
    float speed = 0;
    bool swimming = false;
    float wade = 0, horse_wade = 0;          // how deep in water (0..1 of the body: Arthur / the horse)
    bool foliage = false, horse_foliage = false;   // pushing through bushes (the game's own ped blackboard)
    float foliage_height = 0, horse_foliage_height = 0;
    float temperature = 15;
    bool wanted = false;
    int wanted_score = 0;          // 0..1000+ (scales wanted heartbeat & police LED speed)
    int hour = 12;
    uint32_t weather = 0;
    bool lantern = false;
    bool carrying = false;         // carrying a body, carcass, or heavy load
    float near_train_dist = -1;    // distance (m) to a nearby moving train (< 35 m), -1 = none
    float near_train_speed = 0;
    float near_train_pan = 0;
    bool wheel = false;            // weapon / item wheel open
    uint32_t wheel_item = 0;          // the item highlighted in the wheel (0 when closed)
    bool ready = true;             // the game: the gun in hand can fire right now (cooldown over, cocked)
    bool holstering = false;       // a weapon is going into / coming out of the holster
    int attach_point = -1;         // where the weapon in hand is carried otherwise (GET_DEFAULT_WEAPON_ATTACH_POINT)
    bool dual_wield = false;       // a second gun in the off hand
    FishingState fishing;
    int deadeye_marks = 0;         // targets painted in Dead Eye
    int minigame = 0;              // 1 five finger fillet, 2 poker, 3 blackjack, 4 dominoes
    float rain = 0;                // 0..1
    bool indoors = false;
    std::string activity;          // clean_gun, skin, scrub, craft, cook (a texture while it lasts)
    float activity_pan = 0;
    bool lasso_attached = false;
    float lasso_pull = 0;
    int melee_hits = 0;
    int melee_ko = 0;              // counter: melee knockouts / final blows
    bool melee_target_near = false;
    bool in_cover = false;
    bool leading_horse = false;
    bool on_ladder = false;
    bool sliding = false;
    bool horse_braking = false;
    float horse_brake_decel = 0.0f;
    bool in_steamboat = false;
    int carry_kind = 0;            // 0 none, 1 human/body, 2 animal/carcass, 3 object/supply
    float wind_speed = 0.0f;
    float wind_pan = 0.0f;
    float train_accel = 0.0f;      // -1..+1 (braking..accelerating)
    double time = 0;
};

struct WorldEvent {
    enum Type { Damage, Gunfire, HitConfirm, Footstep, Hoof, Land, Climb, Door, Ack, Honor, Minigame, Horse, Life, Explosion, Swim } type;
    float pan = 0;          // -1 left .. +1 right (relative to the camera / which foot)
    float strength = 1;     // 0..1
    std::string cause;      // damage: bullet melee animal fall; steps/hooves: surface; swim: pull kick paddle dive
};

class World {
public:
    void tick();                                     // script thread, every frame
    void shutdown();                                 // stop background surface worker on unload
    void on_script_reload();                         // reset transient state after ScriptHook V2 reload
    // hoof diagnostics (debug log)
    int hoof_plants_ = 0;
    int foot_plants_ = 0;                // debug: steps felt since foot_stat_t_
    bool foliage_logged_ = false, horse_foliage_logged_ = false;
    void bush_probe(int me);
    int bush_handle_ = 0, bush_flag_i_ = 0;  // research probe: capsule tests against vegetation
    std::map<int, bool> bush_hit_;
    std::string weather_set_;            // testing: the SetWeather last applied
    int damaged_me_by_ = 0;               // the game's last damage event on Arthur: by whom, when
    uint32_t damaged_me_weapon_ = 0, damaged_me_ammo_ = 0;
    double damaged_me_t_ = -10;
    std::map<int, double> hit_by_me_t_;   // people Arthur damaged in the last second (their damage events)
    bool storm_ = false;                  // testing: SetWeather=storm runs
    double next_bolt_ = 0, storm_t0_ = 0;
    int storm_reapplied_ = 0;
    bool explosion_on_ = false;           // an explosion within 150 m right now
    double explosion_t_ = -10;
    double last_ev_explosion_t_ = -10;
    float last_ev_exp_x_ = 0, last_ev_exp_y_ = 0, last_ev_exp_z_ = 0;
    double last_prompt_t_ = -10;
    std::string foot_surface_ = "-";
    bool last_ready_ = true;
    int fish_log_state_ = -1;
    int cores_logged_ = -1;
    bool menu_logged_ = false, aim_logged_ = false;
    // honor (story-mode stats)
    double honor_poll_t_ = 0;
    int honor_ = 0, honor_pos_ = -1, honor_neg_ = -1;
    bool honor_ok_ = false, honor_logged_ = false;
    int marks_logged_ = 0;
    // voice horse commands
    int soothe_frames_ = 0, spur_frames_ = 0, spurs_left_ = 0;
    double next_spur_ = 0;
    double rein_until_ = 0;
    // table games
    int minigame_ = 0;
    double minigame_poll_t_ = 0, tile_at_ = 0;
    std::string mg_state_;
    // camp life
    double life_poll_t_ = 0, last_apply_t_ = 0, last_interact_t_ = 0, care_until_ = 0, care_start_ = 0, skin_until_ = 0;
    bool smoking_ = false, drinking_ = false, eating_ = false, bathing_ = false;
    uint32_t last_item_ = 0;
    bool was_on_mount_ = false, was_in_wagon_ = false, was_in_boat_ = false, was_in_train_ = false, mount_seen_ = false;
    double pluck_t_ = -10;
    std::string care_;
    double ready_change_t_ = 0;
    double hoof_stat_t_ = 0, foot_stat_t_ = 0;
    GameSnapshot snapshot();
    std::vector<WorldEvent> take_events();
    void add_gyro(float yaw_deg, float pitch_deg);
    void notify_shot(double now);
    static bool allow_gyro_pitch(double now, double mute_until, float pitch) {
        return now >= mute_until && std::fabs(pitch) > 1e-3f;
    }
    static float landing_strength(double air_time, float peak_fall_vz, bool horse) {
        const float time_term = clampv(float(air_time) / (horse ? 1.0f : 1.2f), 0.0f, 1.0f);
        const float vel_term = clampv(peak_fall_vz / (horse ? 11.0f : 12.0f), 0.0f, 1.0f);
        const float lo = horse ? 0.35f : 0.25f;
        return clampv(std::max(time_term, vel_term), lo, 1.0f);
    }
    static inline float carry_weight_scale(int carry_kind) {
        if (carry_kind == 1) return 1.35f;   // human body
        if (carry_kind == 2) return 1.15f;   // animal carcass
        if (carry_kind == 3) return 0.90f;   // object / supply
        return 1.0f;
    }
    static inline float injury_heartbeat_bpm(int health_core) {
        if (health_core >= 40) return 0.0f;
        float t = clampv(float(40 - std::max(0, health_core)) / 40.0f, 0.0f, 1.0f);
        return 58.0f + (130.0f - 58.0f) * t;
    }
    static inline float injury_heartbeat_gain(int health_core) {
        if (health_core >= 40) return 0.0f;
        float t = clampv(float(40 - std::max(0, health_core)) / 40.0f, 0.0f, 1.0f);
        return 0.18f + (0.85f - 0.18f) * t;
    }
    static std::string classify_damage_cause(bool has_attacker, bool attacker_human, float attacker_dist,
                                             uint32_t weapon_hash, uint32_t weapon_group,
                                             bool on_fire, bool underwater, bool falling_or_ragdoll) {
        static const uint32_t kUnarmed = joaat("WEAPON_UNARMED");
        static const uint32_t kFire = joaat("WEAPON_FIRE"), kMolotov = joaat("WEAPON_THROWN_MOLOTOV"),
                              kFireBottle = joaat("WEAPON_THROWN_FIRE_BOTTLE"), kPoison = joaat("WEAPON_POISON"),
                              kPoisonKnife = joaat("WEAPON_THROWN_POISON_THROWING_KNIFE"),
                              kDrown = joaat("WEAPON_DROWNING"), kDrownVeh = joaat("WEAPON_DROWNING_IN_VEHICLE"),
                              kFall = joaat("WEAPON_FALL");
        static const uint32_t kGroupUnarmed = joaat("GROUP_UNARMED"), kGroupMelee = joaat("GROUP_MELEE"),
                              kGroupPistol = joaat("GROUP_PISTOL"), kGroupRevolver = joaat("GROUP_REVOLVER"),
                              kGroupRifle = joaat("GROUP_RIFLE"), kGroupRepeater = joaat("GROUP_REPEATER"),
                              kGroupShotgun = joaat("GROUP_SHOTGUN"), kGroupSniper = joaat("GROUP_SNIPER");
        if (weapon_hash == kFire || weapon_hash == kMolotov || weapon_hash == kFireBottle || (on_fire && !has_attacker))
            return "fire";
        if (weapon_hash == kDrown || weapon_hash == kDrownVeh || (underwater && !has_attacker))
            return "drown";
        if (weapon_hash == kPoison || weapon_hash == kPoisonKnife)
            return "poison";
        if (weapon_hash == kFall)
            return "fall";
        if (has_attacker) {
            if (!attacker_human) return "animal";
            if (weapon_group == kGroupUnarmed || weapon_group == kGroupMelee || weapon_hash == kUnarmed)
                return "melee";
            if (weapon_group == kGroupPistol || weapon_group == kGroupRevolver || weapon_group == kGroupRifle ||
                weapon_group == kGroupRepeater || weapon_group == kGroupShotgun || weapon_group == kGroupSniper)
                return "bullet";
            return attacker_dist < 2.2f ? "melee" : "bullet";
        }
        if (on_fire) return "fire";
        if (underwater) return "drown";
        if (falling_or_ragdoll) return "fall";
        return "other";
    }
    void request_greet() { greet_requested_ = true; }   // any thread (voice recognizer)
    enum HorseCommand { HorseNone, HorseCalm, HorseStop, HorseSpur };
    void request_horse(HorseCommand c) { horse_cmd_ = c; }   // any thread (voice recognizer)
    std::atomic<bool> gyro_wants_always{false};
    std::atomic<bool> gyro_enabled{false};
    std::atomic<bool> gyro_stick_busy{false};

private:
    void reset_session_state();
    struct Limb {                               // a hoof or a foot (World::steps)
        int bone = -1;
        double last_plant = 0, last_td = 0, last_seen = -10, reset_t = 0;   // felt / any touchdown / tracked / restarted
        float good_gz = 0, held = 0;            // the last plausible ground under it, how long it has been held
        bool have_gz = false, have_h = false;
        int td = 0;                             // touchdown: 0 after one, 1 rose enough, 2 falling
        float hi = 0, low = 0, last_low = 0, prev_h = 0, swing = 0.2f;
    };
    float pan_to(float x, float y, float cam_heading, float px, float py) const;
    void steps(int ped, Limb* limbs, int n, float body_speed, double now, bool horse, std::vector<WorldEvent>& ev);
    bool limb_height(Limb& L, float x, float y, float z, float dt, float& h, float& raw_gz, uint32_t* mat_out = nullptr);
    std::string classify_surface(uint32_t mat, int ped, bool detail = true);
    static bool touchdown(Limb& L, float h, float dt, float rise_min, float stop, float margin, float swing_max);
    void record_swim(int ped, const char* mode, const int* bones, int n, float speed, double now);
    // swimming: a stroke is a hand / foot / leg that reached forward and starts pulling back (World::strokes)
    struct Stroke {
        int bone = -1;
        bool init = false;
        int state = 0;                          // 0 reaching forward (tracking the top), 1 pulling back (the bottom)
        float top = 0, low = 0, size = 0.4f;    // size: the recent stroke length (m)
    };
    void strokes(int ped, Stroke* limbs, int n, bool horse, float speed, std::vector<WorldEvent>& ev);
    Stroke swim_[4], paddle_[4], oar_[2];        // Arthur: hands, feet; horse: legs; boat: left/right oar hands
    int swim_ped_ = 0, paddle_horse_ = 0, oar_ped_ = 0;
    bool swim_logged_ = false, horse_swim_logged_ = false, swim_was_ = false, horse_swim_was_ = false, oar_was_ = false;
    double oar_last_t_[2] = {-10, -10};
    float boat_heading_prev_ = 0;
    bool boat_heading_ok_ = false;
    float wagon_speed_prev_ = 0;
    bool wagon_speed_ok_ = false;
    float fall_max_ = 0;                        // fastest fall in the last 0.5 s (a jump into water)
    double fall_max_t_ = 0;
    void record_limbs(const char* mode, int n, const float* x, const float* y, const float* z, const float* gz,
                      const bool* plant, float speed, double now);
    bool limb_probe_ = false;             // research: record limb heights (General.Probes + Debug)
    std::ofstream limb_csv_;
    long limb_lines_ = 0;
    void bind_limbs(int ped, Limb* limbs, int n, const char* const* names, int names_n);
    std::string surface_at(float x, float y, float z, int ped, uint32_t* mat_out = nullptr, bool detail = true);

    std::mutex mu_;
    GameSnapshot snap_;
    std::vector<WorldEvent> events_;
    int last_health_ = -1;
    std::map<int, int> ped_health_;
    std::map<int, double> ped_shot_t_;
    // speech probe (debug log only): per ped speaking state, to map spoken lines to the speech files
    struct Talk { bool on = false; uint32_t last = 0; double t0 = 0; };
    std::map<int, Talk> talk_;
    bool convo_ = false;
    int blocked_why_ = 0;
    struct Req { uint32_t state = 0, type = 0; double seen = 0; uintptr_t snd = 0; double snd_t = 0; };
    std::map<uintptr_t, Req> reqs_;   // speech request probe (debug): requests seen, by address
    std::vector<Dialogue::Talker> talkers_;   // speech vibration: who near is talking this frame
    struct Scene { uintptr_t obj = 0; double logged = 0; };
    std::map<int, Scene> scenes_;     // anim scene probe (debug): scenes by handle
    double scene_poll_t_ = 0;
public:
    float frame_time() const;
private:
    void scene_probe(int me, double now);
    void speech_req(int ped, double now);
    void speech_req_prune(double now);
    void speech_probe(int me, const int* peds, int n, float px, float py, float pz, float cam, double now);
    int melee_hits_ = 0, melee_ko_ = 0;
    std::atomic<float> gyro_yaw_{0}, gyro_pitch_{0};
    std::atomic<double> gyro_pitch_mute_until_{0.0};
    // bodies
    Surfaces surfaces_;
    bool surfaces_loaded_ = false;
    int feet_ped_ = 0, hooves_horse_ = 0;
    Limb feet_[2], hooves_[4];
    int hoof_count_ = 0;
    std::deque<double> hoof_times_;
    double last_tick_ = 0, air_time_ = 0, horse_air_time_ = 0;
    float air_peak_vz_ = 0, horse_air_peak_vz_ = 0;
    int last_me_ = 0;
    bool was_loading_ = false;
    bool was_climbing_ = false, was_vaulting_ = false, was_door_ = false;
    bool was_in_cover_ = false, was_diving_ = false;
    double last_binoc_zoom_t_ = -10.0;
    float binoc_last_fov_ = 0.0f;
    bool was_binoc_view_ = false;
    double binoc_enter_t_ = -10.0;
    bool whistle_down_ = false, whistle_long_sent_ = false;
    double whistle_down_t_ = 0.0;
    double last_mount_t_ = -10.0;
    float prev_mount_speed_ = 0.0f, prev_veh_speed_ = 0.0f, prev_train_speed_ = 0.0f;
    bool horse_rearing_ = false;
    double last_horse_bump_t_ = -10.0, last_wagon_crash_t_ = -10.0;
    double train_veh_poll_t_ = -10.0;
    float near_train_veh_dist_ = -1.0f, near_train_veh_speed_ = 0.0f, near_train_veh_pan_ = 0.0f;
    float step_strength_ = 1;
    float last_step_t_ = 0;
    // teaching note
    bool teach_down_ = false;
    bool probe_down_ = false;
    bool dual_logged_ = false;
    int probe_v_ = -1;              // aim probe: the L2 value being shown to the game (-1 = not running)
    double probe_t_ = 0;
    std::string note_;
    double note_until_ = 0;
    uint32_t note_material_ = 0;
    // voice greeting
    void greet(int pl, int me, float px, float py, const int* peds, int n, const GameSnapshot& s,
               std::vector<WorldEvent>& ev);
    bool speak(int ped, const std::vector<std::string>& lines, int listener, std::string* used);
    std::atomic<bool> greet_requested_{false};
    std::atomic<int> horse_cmd_{HorseNone};
    void speech_greet(int me, int target, const GameSnapshot& s, std::vector<WorldEvent>& ev);
    int reply_target_ = 0;
    double reply_at_ = 0, last_greet_ = -10;
    // real greeting through the game's interaction actions (counts for honor)
    enum class Greet { Idle, Turn, Lock, Press, Hold } greet_ = Greet::Idle;
    int greet_target_ = 0;
    double greet_t_ = 0, lock_t_ = 0;
    float greet_from_ = 0;
    int press_frames_ = 0;
};

World& world();

}  // namespace dsr2
