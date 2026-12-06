#include "engine.h"
#include "input.h"

#include "log.h"

#include <fstream>

namespace dsr2 {

using nlohmann::json;
constexpr int kAimRaw = 40;

bool Calibration::load(const fs::path& p) {
    std::ifstream in(p);
    if (!in) return false;
    try {
        json j = json::parse(in);
        if (!j.is_object() || !j.contains("r2") || !j.contains("l2") ||
            !j["r2"].is_array() || !j["l2"].is_array() || j["r2"].size() != 10 || j["l2"].size() != 10)
            return false;
        std::array<int, 10> nr{}, nl{};
        for (int i = 0; i < 10; ++i) {
            if (!j["r2"][i].is_number_integer() || !j["l2"][i].is_number_integer()) return false;
            nr[i] = j["r2"][i].get<int>();
            nl[i] = j["l2"][i].get<int>();
            if (nr[i] < 0 || nr[i] > 255 || nl[i] < 0 || nl[i] > 255) return false;
            if (i > 0 && (nr[i] < nr[i - 1] || nl[i] < nl[i - 1])) return false;
        }
        r2 = nr;
        l2 = nl;
        calibrated = true;
    } catch (...) {
        return false;
    }
    return true;
}

static std::array<int, 10> zones_from(const json& j, const char* key, std::array<int, 10> def = {}) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_array() || j[key].size() != 10) return def;
    std::array<int, 10> z{};
    for (int i = 0; i < 10; ++i) z[i] = clampv(j[key][i].get<int>(), 0, 8);
    return z;
}

static float jnum(const json& j, const char* k, float d) {
    if (!j.is_object()) return d;
    auto it = j.find(k);
    return it != j.end() && it->is_number() ? it->get<float>() : d;
}

static std::string jstr(const json& j, const char* k, const std::string& d = "") {
    if (!j.is_object()) return d;
    auto it = j.find(k);
    return it != j.end() && it->is_string() ? it->get<std::string>() : d;
}

static std::vector<int> jints(const json& j, const char* k) {
    std::vector<int> v;
    if (j.is_object() && j.contains(k) && j[k].is_array())
        for (auto& x : j[k]) v.push_back(x.get<int>());
    return v;
}

// Recoil on the trigger: a shove (the motor pushes back against your finger at full force, like a
// trigger slapping forward), then a lower, longer rumble that fades - shaped by the gun's recorded shot.
bool WeaponEngine::Kick::block(float dt, float slow, fx::Block& out) const {
    if (dt < 0 || steps.empty()) return false;
    float shove = 0.035f * slow;
    if (dt < shove) {
        out = fx::feedback(0, std::min(8, steps[0] + 1));
        return true;
    }
    float step = step_s * slow * 1.6f;
    size_t i = size_t((dt - shove) / step);
    if (i >= steps.size()) return false;
    out = fx::vibration(0, steps[i], std::max(18, int(freq * 0.75f)));
    return true;
}

WeaponEngine::WeaponEngine(const json& prof, const Calibration& cal, const Settings& s,
                           const std::vector<std::vector<int>>& kick_variants)
    : p_(prof), cal_(cal), set_(s), kick_variants_(kick_variants) {
    id_ = jstr(p_, "id", "?");
    kind_ = jstr(p_, "type", "gun");
    bank_ = jstr(p_, "bank");
    const json f = p_.value("fire", json::object());
    mode_ = jstr(f, "engine", "feedback");
    double_action_ = f.value("double_action", false);
    curve_ = zones_from(f, "curve");
    auto wf = jints(f, "weapon_effect");
    if (wf.size() == 3) weapon_fx_ = {wf[0], wf[1], wf[2]};
    auto sf = jints(f, "simple_weapon");
    if (sf.size() == 3) simple_fx_ = {sf[0], sf[1], sf[2]};
    break_zone_ = clampv(int(jnum(f, "break_zone", 6)), 0, 9);
    reset_click_ = f.value("reset_click", true);
    pre_cue_ = jstr(p_, "pre");
    if (f.contains("break_raw")) break_raw_ = f["break_raw"].get<int>();
    else if (mode_ == "weapon" || mode_ == "hybrid") break_raw_ = cal_.raw_at(weapon_fx_[1]) + s.fire_margin;
    else if (mode_ == "simple_weapon") break_raw_ = simple_fx_[1];
    else break_raw_ = cal_.raw_at(break_zone_) + s.fire_margin;
    if (!f.contains("break_raw") && kind_ == "gun" && !learned_path.empty()) {
        std::ifstream in(learned_path);
        json l = json::parse(in, nullptr, false);
        if (l.is_object() && l.contains(id_) && l[id_].is_number_integer()) {
            break_raw_ = clampv(l[id_].get<int>(), 30, 254);
            LOGI("%s: learned shot point %d", id_.c_str(), break_raw_);
        }
    }
    reset_raw_ = cal_.raw_at(int(jnum(f, "reset_zone", 2)));
    if (reset_raw_ >= break_raw_ - 10) reset_raw_ = std::max(0, break_raw_ - 25);
    stop_zone_ = int(jnum(f, "stop_zone", 0));
    stop_strength_ = int(jnum(f, "stop_strength", 8));
    empty_feel_ = jstr(f, "empty", "click");
    after_curve_ = zones_from(p_, "after_shot", {1, 1, 1, 1, 1, 1, 1, 1, 1, 1});
    grit_ = jnum(f, "grit", 0);
    if (f.contains("ticks"))
        for (auto& t : f["ticks"]) ticks_[t.value("zone", 0)] = t;
    const json rec = p_.value("recoil", json::object());
    const json trig = rec.value("trigger", json::object());
    kick_.freq = int(jnum(trig, "freq", 40));
    kick_.base = jints(trig, "steps");
    kick_.step_s = std::max(1.0f, jnum(trig, "step_ms", 16)) / 1000;
    float ks = s.kick_scale * jnum(p_, "kick_scale", 1.0f);
    if (ks > 0.001f)
        for (int a : kick_.base) kick_.steps.push_back(clampv(int(std::lround(a * ks)), 1, 8));
    lock_s_ = jnum(rec, "lock_ms", 5) / 1000;
    shot_haptic_ = jstr(rec, "haptic");
    haptic_gain_ = jnum(p_, "haptic_gain", 1.0f);
    rate_s_ = jnum(p_, "rate_ms", 400) / 1000;
    action_ = p_.value("action", json{{"type", "none"}});
    action_type_ = jstr(action_, "type", "none");
    action_open_ = jstr(action_, "open");
    action_close_ = jstr(action_, "close");
    action_min_s_ = jnum(action_, "min_ms", 120) / 1000.0f;
    action_fan_ = action_.value("fan", false);
    action_curve_ = zones_from(action_, "curve");
    action_break_raw_ = clampv(cal_.raw_at(int(jnum(action_, "break_zone", 7))) + s.fire_margin, 30, 245);
    if (action_.contains("ticks"))
        for (auto& t : action_["ticks"]) action_ticks_[t.value("zone", 0)] = t;
    clip_size_ = p_.contains("clip") && p_["clip"].is_number() ? p_["clip"].get<int>() : 0;
    clip_ = clip_size_;
    reload_ = p_.value("reload", json::object());
    if (s.aim_resistance > 0) {
        Zones z = zones_from(p_, "aim_curve");
        // light: only L2 zone 0 (raw 0-25) - measured (F11 aim probe): the game's aim value starts at raw 12,
        // Arthur focuses / aims from raw 20. You feel the aim engage, the rest of the travel is free.
        if (s.aim_resistance == 1)
            for (size_t i = 1; i < z.size(); ++i) z[i] = 0;
        aim_block_ = fx::multi_feedback(z);
    }
    bow_ = p_.value("draw", json::object());
    melee_ = p_.value("melee", json::object());
    tension_ = p_.value("tension", json::object());
    noise_phase_ = rng_.range(0, 100);
}

Cue WeaponEngine::cue(const std::string& name, float gain, int variant) const {
    Cue c;
    c.name = name;
    c.gain = gain;
    c.variant = variant;
    c.speed = speed();
    c.bank = bank_;
    c.speaker = kind_ == "tension";     // rope sounds: the game's own recordings where labelled
    return c;
}

void WeaponEngine::play(EngineFrame& f, const std::string& name, float gain, int variant) const {
    if (!name.empty()) f.cues.push_back(cue(name, gain, variant));
}

void WeaponEngine::schedule(double at, const std::string& name, float gain, int variant, bool has_pan, float pan) {
    if (name.empty()) return;
    Cue c = cue(name, gain, variant);
    c.has_pan = has_pan;
    c.pan = pan;
    timers_.push_back({at, c});
}

WeaponEngine::Zones WeaponEngine::action_feel() const {
    float d = dirt();
    const bool uniform_spring = action_type_ == "hammer" || action_type_ == "lever" || action_type_ == "pump";
    if (uniform_spring || action_type_ == "bolt") {
        Zones z{};
        for (int i = 0; i < 10; ++i) {
            int v = action_curve_[i];
            if (!v) continue;
            // Bolt preserves its two-phase unlock/lock contrast even when dirty.
            float extra = (action_type_ == "bolt" && v < 4) ? d * 2.0f : d * 2.5f;
            z[i] = clampv(int(std::lround(float(v) + extra)), 1, 8);
        }
        return z;
    }
    int wall = -1;
    for (int i = 0; i < 10; ++i) if (action_curve_[i] > 0) wall = i;
    Zones z{};
    for (int i = 0; i < 10; ++i) {
        int v = action_curve_[i];
        if (!v) continue;
        float clean = i == wall ? float(v) : 1.0f;                       // light travel, one firm point, a clean snap
        float mud = float(std::min(8, v + int(std::lround(d * 2))));     // heavy and even, like sinking in mud
        z[i] = clampv(int(std::lround(clean * (1 - d) + mud * d)), 1, 8);
    }
    return z;
}

WeaponEngine::Zones WeaponEngine::after_feel() const {
    Zones z{};
    float d = dirt();
    if (d < 0.15f) return z;                                             // clean: the trigger is free after the shot
    for (int i = 0; i < 10; ++i)
        if (after_curve_[i] > 0) z[i] = clampv(int(std::lround(after_curve_[i] * (1 + d * 2))), 1, 3);
    return z;
}

fx::Block WeaponEngine::fire_block(int raw, double now) {
    if (clip_size_ && clip_ == 0) {
        if (empty_feel_ == "dead")
            return fx::multi_feedback({0, 1, 1, 1, 1, 1, 1, 1, 1, 1});        // slide locked open: mush
        if (empty_feel_ == "click")
            return fx::weapon(std::max(1, break_zone_ - 2), clampv(break_zone_, 2, 8), 2);
    }
    if (mode_ == "weapon") return fx::weapon(weapon_fx_[0], weapon_fx_[1], weapon_fx_[2]);
    if (mode_ == "simple_weapon") return fx::simple_weapon(simple_fx_[0], simple_fx_[1], simple_fx_[2]);
    if (mode_ == "hybrid" && raw >= cal_.raw_at(weapon_fx_[0]) - 6) return fx::weapon(weapon_fx_[0], weapon_fx_[1], weapon_fx_[2]);
    Zones z = curve_;
    if (mode_ == "hybrid")
        for (int i = weapon_fx_[0]; i < 10; ++i) z[i] = 0;
    if (dead_eye_)
        for (auto& v : z) if (v) v = std::min(8, v + 1);           // time thickens
    const float d = dirt();
    const float dirt_thresh = double_action_ ? 0.10f : 0.15f;
    if (d >= dirt_thresh) {                                        // dirty gun drags through take-up / DA mainspring
        const float mult = double_action_ ? 2.5f : 1.5f;
        for (int i = 0; i < break_zone_ && i < 10; ++i)
            if (z[i]) z[i] = std::min(8, z[i] + int(std::lround(d * mult)));
    }
    return fx::multi_feedback(texture(z, raw, now));
}

WeaponEngine::Zones WeaponEngine::texture(Zones z, int raw, double now) {
    int zone = cal_.zone_of(raw);
    for (auto it = bumps_.begin(); it != bumps_.end();) {
        if (now < it->second && z[it->first] > 0) z[it->first] = std::min(8, z[it->first] + 2);
        if (now >= it->second) it = bumps_.erase(it);
        else ++it;
    }
    float grit = std::min(1.0f, grit_ + game_grit_);
    if (grit > 0 && z[zone] > 0 && std::fabs(vel_) > 120) {
        if (now >= grit_until_) {
            int step = std::max(1, int(std::lround(grit * 2)));
            int choice = rng_.below(3) - 1;
            grit_zone_ = {zone, choice * step};
            grit_until_ = now + rng_.range(0.006f, 0.014f);
        }
        if (grit_zone_.first == zone) z[zone] = clampv(z[zone] + grit_zone_.second, 1, 8);
    }
    if (game_tremor_ > 0.05f && z[zone] > 0) {     // exhausted / freezing / drunk: the pull wavers
        float w = game_tremor_ * 1.5f * std::sin(2 * kPi * 7.5f * float(now) + noise_phase_);
        z[zone] = clampv(int(std::lround(z[zone] + w)), 1, 8);
    }
    return z;
}

fx::Block WeaponEngine::stop_block(const Zones* base) const {
    Zones z = base ? *base : Zones{};
    if (stop_zone_)
        for (int i = stop_zone_; i < 10; ++i) z[i] = std::max(z[i], stop_strength_);
    return fx::multi_feedback(z);
}

void WeaponEngine::crossed(const std::map<int, json>& ticks, int raw, EngineFrame& f, double now) {
    int zp = cal_.zone_of(prev_raw_), zn = cal_.zone_of(raw);
    for (int z = zp + 1; z <= zn; ++z) {
        auto it = ticks.find(z);
        if (it == ticks.end()) continue;
        play(f, jstr(it->second, "haptic"), jnum(it->second, "gain", 1));
        if (it->second.value("bump", true)) bumps_[z] = now + 0.040;
    }
}

EngineFrame WeaponEngine::update(const InputState& in, const GameHints& g) {
    double now = in.t;
    int raw = in.r2;
    l2_ = in.l2;
    double dt = now - prev_t_;
    if (dt > 0 && dt < 0.1) vel_ = 0.5f * vel_ + 0.5f * float((raw - prev_raw_) / dt);
    history_.push_back({now, raw});
    while (history_.size() > 200) history_.pop_front();
    EngineFrame f;
    f.l2 = aim_block_;
    uint32_t pressed = in.buttons & ~prev_buttons_;

    in_game_ = g.valid;
    if (g.valid) {
        dead_eye_ = g.dead_eye;
        game_grit_ = g.grit;
        game_tremor_ = g.tremor;
        if (g.clip >= 0 && clip_size_) clip_ = g.clip;
        if (g.clip_max > 0 && clip_size_) clip_size_ = g.clip_max;
        if (std::fabs(g.kick_mult - game_kick_mult_) > 0.01f) {
            game_kick_mult_ = g.kick_mult;
            float ks = set_.kick_scale * jnum(p_, "kick_scale", 1.0f) * game_kick_mult_;
            kick_.steps.clear();
            if (ks > 0.001f)
                for (int a : kick_.base) kick_.steps.push_back(clampv(int(std::lround(a * ks)), 1, 8));
        }
    } else if (pressed & SQUARE && clip_size_ && clip_ < clip_size_ && (state_ == "ready" || state_ == "held")) {
        start_reload(now);
    }

    // Dead Eye: every target you paint ticks under your finger
    if (g.valid) {
        if (dead_eye_ && g.deadeye_marks > marks_) {
            play(f, "deadeye_mark");
            mark_tick_until_ = now + 0.035;
        }
        marks_ = g.deadeye_marks;
    }

    fx::Block blk;
    if (kind_ == "bow") blk = update_bow(raw, now, f, g);
    else if (kind_ == "auto") blk = update_auto(raw, now, f);
    else if (kind_ == "melee") blk = update_melee(raw, pressed, now, f, g);
    else if (kind_ == "tension") blk = update_tension(in, pressed, now, f, g);
    else if (kind_ == "tool") {
        if (id_.rfind("WEAPON_KIT_CAMERA", 0) == 0) {
            blk = fx::weapon(4, 6, 3);
        } else {
            blk = fx::off();
        }
    }
    else blk = update_gun(raw, now, f, g);
    if (kind_ == "gun" && in_game_ && !last_dry_) {    // the recoil, whenever the game's shot came
        double kdt = now - kick_t_;
        fx::Block k;
        if (kdt >= 0 && kdt < kick_.duration(slow()) && kick_.block(float(kdt), slow(), k)) blk = k;
    }
    f.r2 = blk;
    if (now < mark_tick_until_) f.r2 = fx::vibration(0, 6, 60);

    if (dead_eye_ && now >= next_heartbeat_) {
        next_heartbeat_ = now + 0.85;
        Cue c;
        c.name = "heartbeat";
        c.gain = 0.8f;
        c.scripted = false;
        f.cues.push_back(c);
    }
    for (auto it = timers_.begin(); it != timers_.end();) {
        if (it->at <= now) {
            f.cues.push_back(it->cue);
            it = timers_.erase(it);
        } else {
            ++it;
        }
    }
    analyse(now);
    const double flash_t = kind_ == "gun" && in_game_ ? fire_t_ : shot_t_;
    f.flash = now - flash_t >= 0 && now - flash_t < 0.06 && (kind_ == "gun" || kind_ == "auto" || kind_ == "bow");
    f.game_rt = game_rt_;
    if (kind_ == "melee" || kind_ == "tool" || kind_ == "tension") f.game_rt = -1;
    f.state = state_;
    prev_raw_ = raw;
    prev_t_ = now;
    prev_buttons_ = in.buttons;
    return f;
}

// ---------------- guns & throwables ----------------
fx::Block WeaponEngine::update_gun(int raw, double now, EngineFrame& f, const GameHints& g) {
    if (g.valid) {
        if (g.reloading && state_ != "reloading") {
            state_ = "reloading";
            hammer_slipped_ = false;
            hammer_slip_wait_reset_ = false;
            game_rt_ = 0;
            reload_clip_ = clip_;
            reload_start_clip_ = clip_;
            play(f, jstr(reload_, "begin"));
        } else if (state_ == "reloading" && g.reloading) {
            if (clip_size_ && reload_clip_ >= 0 && clip_ > reload_clip_) {
                play(f, jstr(reload_, "tick", "reload_round"));
                reload_clip_ = clip_;
            }
        } else if (!g.reloading && state_ == "reloading") {
            bool jumped_end = clip_size_ && reload_clip_ >= 0 && clip_ > reload_clip_;
            bool any_added = !clip_size_ || (reload_start_clip_ >= 0 && clip_ > reload_start_clip_);
            if (jumped_end) play(f, jstr(reload_, "tick", "reload_round"));
            if (any_added) {
                Cue end = cue(jstr(reload_, "end"));
                if (jumped_end && !end.name.empty()) timers_.push_back({now + 0.14 * slow(), end});
                else if (!end.name.empty()) play(f, end.name);
            }
            game_rt_ = 0;
            rt_low_t_ = now;
            state_ = raw > reset_raw_ ? "held" : "ready";
            reload_clip_ = reload_start_clip_ = -1;
        }
        // fire-rate sync: a shot we felt but the game did not take means we re-armed too early
        if (unconfirmed_since_ > 0 && !ready_usable_) {
            if (g.shooting) unconfirmed_since_ = -1;
            else if (now - unconfirmed_since_ > 0.3) {
                rate_s_ = std::min(2.5f, rate_s_ * 1.12f);
                LOGI("%s: the game skipped a shot - re-arm delay now %.0f ms", id_.c_str(), rate_s_ * 1000);
                unconfirmed_since_ = -1;
            }
        }
    }
    // Dead Eye volley: the game fires the marked shots by itself - each one kicks as it really goes off
    if (g.valid) {
        bool fired = (g.shooting && !was_shooting_) || (g.clip >= 0 && last_clip_ >= 0 && g.clip < last_clip_);
        if (fired) LOGD("%s: the game fired, clip %d", id_.c_str(), g.clip);
        was_shooting_ = g.shooting;
        last_clip_ = g.clip;
        if (await_fire_ > 0) {
            if (fired) {                          // the shot really went off: now the kick and the recoil
                LOGD("%s: kick %.0f ms after the break", id_.c_str(), (now - await_fire_) * 1000);
                kick_t_ = now;
                fire_t_ = now;
                schedule(now, shot_haptic_, haptic_gain_, await_variant_);
                await_fire_ = -1;
            } else if (now - await_fire_ > 1.5) {  // the game didn't take the shot: no kick
                // debug: did the game even read the press (our XInput hook), and how full was the clip
                double read = input().rt_press_read_t();
                LOGD("%s: no shot from the game - no kick (the game %s R2 pressed; clip %d, reloading %d, ready %d)",
                     id_.c_str(), read >= await_fire_ - 0.05 ? "read" : "never read", g.clip, int(g.reloading),
                     int(g.ready));
                await_fire_ = -1;
            }
        }
        if (dead_eye_ && fired && now - shot_t_ > 0.14 && now - kick_t_ > 0.14) {
            shot_t_ = now;
            kick_t_ = now;
            fire_t_ = now;
            last_dry_ = false;
            schedule(now, shot_haptic_, haptic_gain_);
        }
        // If the game reports ready again after a timeout, re-enable live readiness tracking
        if (g.ready && !ready_usable_) {
            ready_usable_ = true;
            not_ready_since_ = -1;
        }
        // Self-heal: if the game fired while we thought we were waiting to cock ("action"), the hammer was already cocked
        if (fired && state_ == "action") {
            state_ = "held";
            shot_t_ = now;
            kick_t_ = now;
            fire_t_ = now;
            last_dry_ = false;
            await_fire_ = -1;
            hammer_slipped_ = false;
            hammer_slip_wait_reset_ = false;
            not_ready_since_ = -1;
            schedule(now, shot_haptic_, haptic_gain_);
            LOGD("%s: fired while in action - resynced to held", id_.c_str());
        }
    }
    const bool manual = action_type_ != "none" && action_type_ != "semi" && set_.manual_action;
    const bool free_fire = g.valid && (!manual || g.hip_fire || g.dual_wield);
    const int reset = free_fire ? std::max(reset_raw_, break_raw_ - 50) : reset_raw_;
    if (free_fire && (state_ == "action" || state_ == "cycling")) {
        state_ = "held";
        hammer_slipped_ = false;
        hammer_slip_wait_reset_ = false;
    }
    const std::string st = state_;
    if (st == "ready") {
        if (kind_ == "throw" && !pre_cue_.empty()) {
            const bool fuse_now = l2_ >= kAimRaw || (g.valid && !g.hip_fire) || raw >= cal_.raw_at(2);
            if (fuse_now) {
                if (!fuse_lit_) {
                    fuse_lit_ = true;
                    fuse_t_ = now;
                    next_fuse_crackle_ = now + 0.08;
                }
                const float u = clampv(float((now - fuse_t_) / 4.0), 0.0f, 1.0f);
                f.fuse = 0.25f + 0.75f * u;
                if (now >= next_fuse_crackle_) {
                    Cue fc = cue("fuse_crackle", 0.35f + 0.55f * u);
                    fc.has_pan = true;
                    fc.pan = 0.55f;
                    fc.speaker = false;
                    f.cues.push_back(fc);
                    next_fuse_crackle_ = now + (0.14 - 0.08 * u) * rng_.range(0.75f, 1.25f);
                }
            } else {
                fuse_lit_ = false;
            }
        } else {
            fuse_lit_ = false;
        }
        crossed(ticks_, raw, f, now);
        if (!pre_cue_.empty() && cal_.zone_of(prev_raw_) < 2 && cal_.zone_of(raw) >= 2) play(f, pre_cue_);
        // quick follow-up shots don't need the whole pull again; the game must have seen R2 released (2 frames)
        const bool follow_up = free_fire && now - shot_t_ < 0.7;
        const int fire_at = follow_up ? std::min(break_raw_, reset + 20) : break_raw_;
        if (raw >= fire_at && now - rt_low_t_ >= 0.034) {
            LOGD("%s: shot at raw %d (ready %d, hip %d, dual %d, free %d, %.0f ms after the last)", id_.c_str(), raw,
                 int(g.ready), int(g.hip_fire), int(g.dual_wield), int(free_fire), (now - shot_t_) * 1000);
            shoot(raw, now, f);
            return stop_block();
        }
        return fire_block(raw, now);
    }
    if (st == "held") {
        if (raw <= reset && game_rt_ != 0) {
            game_rt_ = 0;
            rt_low_t_ = now;
        }
        if (raw >= break_raw_ && prev_raw_ < break_raw_ && now - shot_t_ > 0.05)
            LOGD("%s: press not passed on (ready %d, hip %d, dual %d, %.0f ms after the shot)", id_.c_str(), int(g.ready),
                 int(g.hip_fire), int(g.dual_wield), (now - shot_t_) * 1000);
        double kdt = now - kick_t_;
        fx::Block k;
        if (!last_dry_ && kdt < kick_.duration(slow())) return kick_.block(float(kdt), slow(), k) ? k : stop_block();
        bool game_rate = g.valid && ready_usable_;
        if (!free_fire && game_rate && !g.ready && raw <= reset) {
            if (not_ready_since_ < 0) not_ready_since_ = now;
            if (manual && clip_ != 0 && now - shot_t_ > 0.08) {
                state_ = "action";
                hammer_slipped_ = false;
                hammer_slip_wait_reset_ = false;
                not_ready_since_ = -1;
                return fx::multi_feedback(texture(action_feel(), raw, now));
            }
            if (now - not_ready_since_ > 2.5) {          // never became ready: don't trust the signal for this gun
                ready_usable_ = false;
                LOGI("%s: the game's 'ready to shoot' never came back - using timing for this gun", id_.c_str());
            }
        }
        bool can_rearm = free_fire || (game_rate ? g.ready : now - shot_t_ >= rate_s_ * slow());
        // free fire: released at any moment since the shot counts - also during the kick above (a re-pull
        // during the kick is a real shot: fanning, quick double action)
        bool released = free_fire ? game_rt_ == 0 : raw <= reset;
        if (can_rearm && released && now - shot_t_ > 0.05) {
            not_ready_since_ = -1;
            if (last_dry_ && clip_size_ && !g.valid) {
                start_reload(now);
                return fx::off();
            }
            if (!free_fire && !game_rate && manual && clip_ != 0) {
                state_ = "action";
                hammer_slipped_ = false;
                hammer_slip_wait_reset_ = false;
                return fx::multi_feedback(texture(action_feel(), raw, now));
            }
            state_ = "ready";
            if (reset_click_ && !last_dry_) play(f, "reset_click");
            return fire_block(raw, now);
        }
        Zones after = after_feel();
        return stop_block(&after);
    }
    if (st == "action") {                         // manual cocking / cycling press
        if (hammer_slip_wait_reset_) {
            if (raw <= reset_raw_) hammer_slip_wait_reset_ = false;
            if (now < hammer_slip_until_) return hammer_slip_fx_;
            if (hammer_slip_wait_reset_) return fx::off();
        }
        if (g.valid && ready_usable_ && g.ready && raw <= reset_raw_) {   // the game cocked it itself
            state_ = "ready";
            game_rt_ = 0;
            rt_low_t_ = now;
            hammer_slipped_ = false;
            hammer_slip_wait_reset_ = false;
            return fire_block(raw, now);
        }
        crossed(action_ticks_, raw, f, now);
        if (raw >= action_break_raw_) {
            bool fan = action_fan_ && set_.fanning && l2_ < kAimRaw && now - shot_t_ < 0.9 * slow();
            if (fan) {                     // palm slaps the hammer: cock and fire in one stroke
                hammer_slipped_ = false;
                hammer_slip_wait_reset_ = false;
                play(f, "hammer_cock_auto", 0.7f);
                shoot(raw, now, f, true);
                return stop_block();
            }
            if (set_.hammer_slip && !hammer_slipped_ && dirt() >= 0.45f) {
                static constexpr struct {
                    const char* type;
                    const char* cue;
                    float gain;
                    int amp;
                    int freq;
                    double dur;
                    float max_p;
                } kSlipSpecs[] = {
                    {"hammer", "dry_fire",   0.55f, 6, 36, 0.14, 0.32f},
                    {"lever",  "lever_open", 0.45f, 7, 30, 0.14, 0.26f},
                    {"bolt",   "bolt_open",  0.50f, 7, 26, 0.15, 0.26f},
                    {"pump",   "pump_back",  0.45f, 6, 28, 0.14, 0.26f},
                };
                for (const auto& sp : kSlipSpecs) {
                    if (action_type_ != sp.type) continue;
                    float slip_p = clampv((dirt() - 0.45f) / 0.55f, 0.0f, 1.0f) * sp.max_p;
                    if (rng_.uniform() < slip_p) {
                        hammer_slipped_ = true;
                        hammer_slip_wait_reset_ = true;
                        hammer_slip_until_ = now + sp.dur;
                        hammer_slip_fx_ = fx::vibration(0, sp.amp, sp.freq);
                        Cue sl = cue(sp.cue, sp.gain);
                        sl.speaker = true;
                        f.cues.push_back(sl);
                        return hammer_slip_fx_;
                    }
                    break;
                }
            }
            hammer_slipped_ = false;
            hammer_slip_wait_reset_ = false;
            Cue c = cue(action_open_);
            c.speaker = true;
            if (!c.name.empty()) timers_.push_back({now, c});
            state_ = "cycling";
            action_t_ = now;
            game_rt_ = 255;
            return fx::off();
        }
        return fx::multi_feedback(texture(action_feel(), raw, now));
    }
    if (st == "cycling") {
        if (g.valid && ready_usable_ && !g.ready && now - action_t_ > 2.5) {
            ready_usable_ = false;
            LOGI("%s: cycling timed out waiting for 'ready' - falling back to timing", id_.c_str());
        }
        bool done = g.valid && ready_usable_ ? g.ready : now - action_t_ >= action_min_s_;
        if (raw <= reset_raw_ && done) {
            Cue c = cue(action_close_);
            c.speaker = true;
            if (!c.name.empty()) timers_.push_back({now, c});
            state_ = "ready";
            game_rt_ = 0;
            rt_low_t_ = now;
            return fire_block(raw, now);
        }
        return fx::off();
    }
    if (st == "reloading") return g.valid ? fx::off() : update_reload(now, f);
    fuse_lit_ = false;
    return fx::off();
}

void WeaponEngine::shoot(int raw, double now, EngineFrame& f, bool fanned) {
    bool empty = clip_size_ && clip_ == 0;
    fuse_lit_ = false;
    state_ = "held";
    shot_t_ = now;
    game_rt_ = 255;
    kick_t_ = now + std::max(double(lock_s_ * slow()), set_.audio_latency_ms / 1000.0);
    last_dry_ = empty;
    if (empty) {
        if (empty_feel_ == "click") {
            Cue c = cue(jstr(p_, "dry", "dry_fire"));
            c.speaker = true;
            f.cues.push_back(c);
        }
        return;
    }
    if (clip_size_) clip_ = std::max(0, clip_ - 1);
    ++shots_;
    unconfirmed_since_ = kind_ == "gun" ? now : -1;
    int variant = -1;
    if (!kick_variants_.empty()) {
        variant = rng_.below(int(kick_variants_.size()));
        const auto& a = kick_variants_[size_t(variant)];
        float ks = set_.kick_scale * jnum(p_, "kick_scale", 1.0f) * game_kick_mult_;
        kick_.steps.clear();
        if (ks > 0.001f) {
            for (size_t i = 0; i < kick_.base.size(); ++i) {
                int au = i < a.size() ? a[i] : 1;
                kick_.steps.push_back(clampv(int(std::lround(std::min(kick_.base[i], au) * ks)), 1, 8));
            }
        }
    }
    if (in_game_ && kind_ == "gun") {
        // the break: only the sear's click under the finger. The kick waits for the game's real shot.
        kick_t_ = -10;
        await_fire_ = now;
        await_variant_ = variant;
        play(f, "reset_click", 0.6f);
    } else {
        schedule(now + lock_s_ * slow(), shot_haptic_, haptic_gain_, variant);
    }
    std::string at = jstr(action_, "type", "none");
    if (!set_.manual_action || at == "semi") {
        Cue c = cue(jstr(action_, "auto"));
        c.speaker = true;
        if (!c.name.empty()) timers_.push_back({now + jnum(action_, "auto_ms", 200) / 1000 * slow(), c});
    }
    if (kind_ == "throw" && p_.contains("explode") && set_.scheduled_explosions) {
        const json ex = p_["explode"];
        schedule(now + jnum(ex, "after_ms", 2500) / 1000 * slow(), jstr(ex, "haptic", "explosion_far"), jnum(ex, "gain", 1));
    }
    if (!fanned) pending_.push_back({now, raw});
}

void WeaponEngine::start_reload(double now) {
    if (!clip_size_) return;
    state_ = "reloading";
    reload_t_ = now;
    game_rt_ = 0;
    reload_ticks_done_ = 0;
    reload_rounds_ = reload_.value("per_round", false) ? clip_size_ - clip_ : 1;
    last_dry_ = false;
    Cue c = cue(jstr(reload_, "begin"));
    c.speaker = true;
    if (!c.name.empty()) timers_.push_back({now, c});
}

fx::Block WeaponEngine::update_reload(double now, EngineFrame& f) {
    float tick = std::max(1.0f, jnum(reload_, "tick_ms", 400)) / 1000 * slow(), start = std::max(0.0f, jnum(reload_, "start_ms", 300)) / 1000 * slow();
    double el = now - reload_t_;
    int due = el < start ? 0 : std::min(reload_rounds_, int((el - start) / tick) + 1);
    while (reload_ticks_done_ < due) {
        ++reload_ticks_done_;
        if (set_.reload_ticks) {
            Cue c = cue(jstr(reload_, "tick", "reload_round"));
            c.speaker = true;
            f.cues.push_back(c);
        }
    }
    if (el >= start + reload_rounds_ * tick + jnum(reload_, "end_ms", 250) / 1000 * slow()) {
        clip_ = clip_size_;
        play(f, jstr(reload_, "end"));
        state_ = "ready";
    }
    return fx::off();
}

// ---------------- mounted machine guns ----------------
fx::Block WeaponEngine::update_auto(int raw, double now, EngineFrame& f) {
    double interval = 60.0 / std::max(1.0f, jnum(p_, "rpm", 400)) / speed();
    if (state_ == "ready") {
        if (raw >= break_raw_) {
            state_ = "firing";
            shot_t_ = now - interval;
            game_rt_ = 255;
        } else {
            return fire_block(raw, now);
        }
    }
    if (state_ == "firing") {
        if (raw <= reset_raw_) {
            state_ = "ready";
            game_rt_ = 0;
            return fire_block(raw, now);
        }
        if (now - shot_t_ >= interval) {
            shot_t_ = now;
            ++shots_;
            schedule(now, shot_haptic_, haptic_gain_);
        }
        if (kick_.steps.empty()) return fx::off();
        int amp = kick_.steps[0];
        return fx::vibration(0, amp, std::max(1, int(std::lround(1 / interval))));
    }
    return fx::off();
}

// ---------------- bow ----------------
fx::Block WeaponEngine::update_bow(int raw, double now, EngineFrame& f, const GameHints& g) {
    constexpr int kBowAimReleaseRaw = 12;   // RDR2 keeps aiming down to ~L2 12-20
    const bool aiming = !g.valid || l2_ >= kAimRaw || !g.hip_fire;
    int start_raw = cal_.raw_at(int(jnum(bow_, "start_zone", 2)));
    int pos = clampv(int(jnum(bow_, "position", 1)), 0, 8);
    double draw_s = std::max(1.0f, jnum(bow_, "draw_ms", 900)) / 1000 / speed();
    float hi = clampv(jnum(bow_, "strength_to", 8), 1.0f, 8.0f);
    float lo = clampv(std::max(4.0f, jnum(bow_, "strength_from", 4)), 1.0f, hi);
    auto ramp = [&](float front, float back) {
        Zones z{};
        float span = float(std::max(1, 9 - pos));
        for (int i = pos; i < fx::kZones; ++i) {
            float u = float(i - pos) / span;
            z[i] = clampv(int(std::lround(front + (back - front) * u)), 1, 8);
        }
        return z;
    };
    if (state_ == "ready") {
        if (!aiming) {
            game_rt_ = -1;
            return fx::off();
        }
        if (raw >= start_raw) {
            state_ = "draw";
            draw_t_ = now;
            bow_creak_stage_ = 0;
            bow_strain_t_ = now;
            bow_l2_held_ = (l2_ >= kAimRaw);
            game_rt_ = 255;
            Cue c = cue(jstr(bow_, "creak", "bow_creak"), 0.85f);
            c.speaker = true;
            f.cues.push_back(c);
        } else {
            game_rt_ = 0;
            float rest_front = clampv(std::max(3.0f, jnum(bow_, "rest_strength", 3)), 1.0f, 6.0f);
            return fx::multi_feedback(ramp(rest_front, hi));
        }
    }
    if (state_ == "draw") {
        if (l2_ >= kAimRaw) bow_l2_held_ = true;
        if (bow_l2_held_ && l2_ < kBowAimReleaseRaw && (!g.valid || g.hip_fire)) {
            game_rt_ = -1;  // passthrough: never force R2=0 while L2 is releasing
            last_dry_ = false;
            bow_l2_held_ = false;
            shot_t_ = -10;
            kick_t_ = -10;
            state_ = raw < start_raw ? "ready" : "held";
            play(f, "bow_letdown");
            return fx::off();
        }
        float p = float(std::min(1.0, (now - draw_t_) / draw_s));
        if (raw < start_raw - 8) {
            if (bow_l2_held_ && l2_ < kBowAimReleaseRaw) {
                game_rt_ = -1;
                last_dry_ = false;
                bow_l2_held_ = false;
                shot_t_ = -10;
                kick_t_ = -10;
                state_ = "ready";
                play(f, "bow_letdown");
                return fx::off();
            }
            game_rt_ = 0;
            last_dry_ = false;
            bow_l2_held_ = false;
            if (p >= jnum(bow_, "min_draw", 0.35f)) {
                state_ = "held";
                shot_t_ = now;
                ++shots_;
                play(f, shot_haptic_.empty() ? "bow_release" : shot_haptic_, 0.35f + 0.65f * p);
                kick_t_ = now + set_.audio_latency_ms / 1000;
                schedule(now + rate_s_ * 0.7, jstr(bow_, "nock", "bow_nock"));
            } else {
                state_ = "ready";
                play(f, "bow_letdown");
                kick_t_ = -10;
            }
            return fx::off();
        }
        if (bow_creak_stage_ == 0 && p >= 0.50f) {
            bow_creak_stage_ = 1;
            bow_strain_t_ = now;
            Cue c = cue(jstr(bow_, "creak", "bow_creak"), 1.0f);
            c.speaker = false;
            f.cues.push_back(c);
        } else if (bow_creak_stage_ == 1 && p >= 0.95f) {
            bow_creak_stage_ = 2;
            bow_strain_t_ = now;
            Cue c = cue(jstr(bow_, "creak", "bow_creak"), 1.3f);
            c.speaker = false;
            f.cues.push_back(c);
        }
        float eased = 1.0f - (1.0f - p) * (1.0f - p);
        float front = lo + (hi - lo) * eased;
        float back = hi;
        double hold = now - draw_t_ - draw_s - jnum(bow_, "tremor_after_ms", 2500) / 1000;
        float tremor = game_tremor_;
        if (hold > 0) tremor += float(std::min(1.0, hold / 2.0));
        if (tremor > 0.05f) {
            float depth = std::min(2.2f, jnum(bow_, "tremor_depth", 2) * std::min(1.2f, tremor));
            float wave = 0.5f * std::sin(2 * kPi * jnum(bow_, "tremor_hz", 9) * float(now)) - 0.5f;
            float dip = depth * wave + rng_.range(-0.25f, 0.25f) * depth;
            front = std::max(lo, front + dip);
            back = std::max(std::min(6.0f, hi), back + dip);
            if (now - bow_strain_t_ >= 0.35) {
                bow_strain_t_ = now;
                Cue c = cue(jstr(bow_, "creak", "bow_creak"), clampv(0.55f + 0.45f * tremor, 0.55f, 1.1f));
                c.speaker = false;
                f.cues.push_back(c);
            }
        }
        // Keep solid FEEDBACK (0x21) through full draw rather than dropping into VIBRATION (0x26),
        // which oscillates on/off and halves steady holding resistance.
        return fx::multi_feedback(ramp(front, back));
    }
    if (state_ == "held") {
        fx::Block k;
        if (now - kick_t_ < kick_.duration(slow()) && kick_.block(float(now - kick_t_), slow(), k)) return k;
        if (now - shot_t_ >= rate_s_ && raw < start_raw) {
            state_ = "ready";
            game_rt_ = aiming ? 0 : -1;
        }
        return fx::off();
    }
    return fx::off();
}

// ---------------- melee ----------------
fx::Block WeaponEngine::update_melee(int raw, uint32_t pressed, double now, EngineFrame& f, const GameHints& g) {
    float sl = slow();
    auto impacts = [&]() {
        std::vector<std::string> v;
        if (melee_.contains("impact") && melee_["impact"].is_array())
            for (auto& x : melee_["impact"]) v.push_back(x.get<std::string>());
        else v.push_back(jstr(melee_, "impact", "impact_blade"));
        return v;
    };
    auto land = [&](const std::string& result, float pan, double at, bool knockout = false) {
        bool finisher = (knockout || (result == "hit" && combo_ >= int(jnum(melee_, "finisher_at", 3)))) && !jstr(melee_, "finisher").empty();
        std::string name;
        float gain = knockout ? 1.35f : 1.0f;
        if (result == "hit") {
            auto v = impacts();
            if (v.empty()) v.push_back("impact_blade");
            name = finisher ? jstr(melee_, "finisher") : v[size_t(rng_.below(int(v.size())))];
        } else if (result == "blocked") {
            name = jstr(melee_, "blocked", "melee_blocked");
        } else {
            name = jstr(melee_, "miss", "melee_miss");
        }
        schedule(at, name, gain, -1, true, pan);
        if (finisher) combo_ = 0;
        last_strike_ = knockout ? "knockout" : finisher ? "finisher" : result;
        LOGD("strike: %s", last_strike_.c_str());
    };
    // in game: resolve pending strikes from real damage (and distinguish knockouts)
    if (g.valid) {
        if (melee_hits_seen_ < 0 || g.melee_hits < melee_hits_seen_) melee_hits_seen_ = g.melee_hits;
        if (melee_ko_seen_ < 0 || g.melee_ko < melee_ko_seen_) melee_ko_seen_ = g.melee_ko;
        int new_ko = g.melee_ko - melee_ko_seen_;
        int new_hits = g.melee_hits - melee_hits_seen_;
        melee_ko_seen_ = g.melee_ko;
        melee_hits_seen_ = g.melee_hits;
        for (auto& s : strikes_) {
            if (s.done) continue;
            if (new_ko > 0 && g.melee_ko > s.ko_at_start) {
                s.done = true;
                --new_ko;
                if (new_hits > 0) --new_hits;
                land("hit", s.pan, now, true);
            } else if (new_hits > 0 && g.melee_hits > s.hits_at_start) {
                s.done = true;
                --new_hits;
                land("hit", s.pan, now, false);
            } else if (now > s.deadline) {
                s.done = true;
                land(g.melee_target_near ? "blocked" : "miss", s.pan, now, false);
            }
        }
        strikes_.erase(std::remove_if(strikes_.begin(), strikes_.end(), [](const Strike& s) { return s.done; }), strikes_.end());
    }
    const uint32_t melee_btn = g.valid ? CIRCLE : (CIRCLE | R1);
    if ((pressed & melee_btn) && now - shot_t_ > jnum(melee_, "recover_ms", 330) / 1000 * sl) {
        bool in_combo = last_strike_ == "hit" && now - shot_t_ < jnum(melee_, "combo_ms", 1100) / 1000 * sl;
        combo_ = in_combo ? combo_ + 1 : 1;
        shot_t_ = now;
        ++shots_;
        hand_ = melee_.value("alternate", false) ? -hand_ : 1;
        float pan = 0.65f * hand_;
        Cue sw = cue(jstr(melee_, "swing", "melee_swing"));
        sw.has_pan = true;
        sw.pan = pan;
        f.cues.push_back(sw);
        double impact_at = now + jnum(melee_, "impact_ms", 140) / 1000 * sl;
        if (g.valid) {
            strikes_.push_back({impact_at + 0.3 * sl, pan, g.melee_hits, g.melee_ko, false});
        } else {
            std::string result = l2_ < kAimRaw ? "miss" : (rng_.uniform() < jnum(melee_, "block_chance", 0.15f) ? "blocked" : "hit");
            land(result, pan, result == "miss" ? impact_at + 0.04 * sl : impact_at, false);
        }
    }
    // Quick-draw / duel slow half-press on R2 while sidearm is holstered and fists aren't swinging
    if (id_ == "WEAPON_UNARMED" && g.can_quickdraw && l2_ < kAimRaw && raw >= 12 && (now - shot_t_ > 0.6)) {
        static constexpr Zones kQuickDraw = {0, 1, 2, 3, 4, 5, 7, 8, 0, 0};
        if (quickdraw_t_ < 0.0) {
            quickdraw_t_ = now;
            next_qd_pulse_ = now + 0.25;
            qd_snapped_ = false;
        }
        if (raw >= 25 && raw < cal_.raw_at(8) && now >= next_qd_pulse_) {
            float charge = clampv(float((now - quickdraw_t_) / 2.2), 0.0f, 1.0f);
            play(f, "quickdraw_tension", 0.35f + 0.45f * charge);
            next_qd_pulse_ = now + (0.36 - 0.14 * charge);
        }
        if (!qd_snapped_ && raw >= cal_.raw_at(8) && prev_raw_ < cal_.raw_at(8)) {
            qd_snapped_ = true;
            play(f, "reset_click", 0.65f);
        }
        return fx::multi_feedback(kQuickDraw);
    }
    quickdraw_t_ = -1.0;
    qd_snapped_ = false;
    return fx::off();
}

// ---------------- lasso / fishing ----------------
// Fishing, from the game's own fishing task. On a controller R2 casts and strikes, L2 grips the rod and the
// reel is the right stick - so L2 carries the line: its tension, the fish's surges, the strain before it snaps.
fx::Block WeaponEngine::update_fishing(const InputState& in, double now, EngineFrame& f, const GameHints& g) {
    const int raw = in.r2;
    const FishingState& fs = g.fishing;
    int st = fs.active ? fs.state : 0;
    double dt = now - fish_t_;
    fish_t_ = now;
    if (dt <= 0 || dt > 0.1) dt = 0;
    int was = fish_state_;
    fish_state_ = st;
    if (st != was) {
        if ((st == 2 || st == 3) && was != 2 && was != 3) cast_start_t_ = now;
        if (st == 4) {
            play(f, "cast");                                                  // the line flies out
            cast_pulse_until_ = now + 0.14;                                   // crisp release pulse on R2
            cast_start_t_ = -1;
        }
        if (st == 7) {                                                        // struck: the hook bites in
            play(f, "fish_hooked", clampv(0.6f + fs.weight_lb / 25.0f, 0.6f, 1.0f));
            fish_peak_ = 0;
        }
        if (was == 7 && st == 12) {                                          // landed
            play(f, "fish_landed", clampv(0.5f + fs.weight_lb / 20.0f, 0.5f, 1.0f));
            next_flop_ = now + 0.6;
            flop_until_ = now + clampv(3.0 + fs.weight_lb / 4.0, 3.0, 8.0);
        } else if (was == 12 && st != 12) {                                   // released / stowed
            play(f, "fish_release", 0.7f);
        } else if (was == 7) {                                                // gone: snapped, or it threw the hook
            play(f, fish_peak_ > 0.85f ? "line_snap" : "line_slack");
        }
    }
    const float w_scale = fs.weight_lb > 0 ? clampv(std::pow(fs.weight_lb / 15.0f, 0.65f), 0.25f, 1.0f) : 0.6f;
    // a fish takes the bait while the line waits (and the nibbles before, if the game shows them)
    bool waiting = st == 6 || st == 10;
    if (waiting && raw - prev_raw_ > 35 && now >= next_lure_twitch_) {
        next_lure_twitch_ = now + 0.35;
        play(f, "lure_twitch", 0.55f);
    }
    bool bite = waiting && fs.weight_lb > 0;
    if (bite && !fish_bite_) {
        play(f, "fish_bite");
        bite_until_ = now + 0.7;
    }
    fish_bite_ = bite;
    if (waiting && (fs.cmd & 512) && !(fish_cmd_ & 512)) {
        play(f, "fish_tug", 0.45f);
        nibble_until_ = now + 0.12;
    }
    fish_cmd_ = fs.cmd;

    if (st == 7) {
        fish_peak_ = std::max(fish_peak_ * std::exp(-float(dt) / 0.8f), fs.tension);
        if (fs.tension > 0.85f) f.l2 = fx::vibration(0, 8, 30);              // about to snap: ease off!
        else f.l2 = fx::feedback(0, clampv(int(1 + std::lround(fs.tension * (7.0f + std::max(0.0f, w_scale - 0.5f) * 2.0f))), 1, 8));
        if (fs.struggle > 0.5f && now >= next_surge_) {                       // it fights: surges to its side
            next_surge_ = now + rng_.range(0.22f, 0.6f);
            Cue c = cue("fish_tug", clampv((0.40f + 0.50f * fs.tension) * (0.75f + 0.35f * w_scale), 0.35f, 1.0f));
            if (fs.side >= 0) {
                c.has_pan = true;
                c.pan = clampv((fs.side - 0.5f) * 2.0f, -1.0f, 1.0f);
            }
            f.cues.push_back(c);
        }
    } else if (st == 12 && now < flop_until_ && now >= next_flop_) {          // flapping in your hand
        next_flop_ = now + rng_.range(0.45f, 1.2f);
        play(f, "fish_flop", rng_.range(0.5f, 0.9f));
    }
    // Ratchet clicks while retrieving the lure (state 6/10) or fighting a hooked fish (state 7).
    // Track R3 angle directly at 250 Hz so even very slow turns emit distinct clicks, with fs.reel fallback for Hold-to-Reel.
    const bool can_reel = waiting || st == 7;
    auto emit_reel_click = [&]() {
        Cue rc = cue("reel_click", st == 7 ? (0.65f + 0.35f * fs.tension) : 0.65f);
        rc.has_pan = true;
        rc.pan = 0.35f;
        f.cues.push_back(rc);
    };
    if (can_reel) {
        const float dx = float(in.rx - 128) / 127.0f;
        const float dy = float(in.ry - 128) / 127.0f;
        const float mag = std::hypot(dx, dy);
        if (mag > 0.35f) {
            const float ang = std::atan2(dy, dx);
            if (reel_angle_ok_) {
                float d = ang - reel_angle_prev_;
                while (d > kPi) d -= 2.0f * kPi;
                while (d < -kPi) d += 2.0f * kPi;
                if (std::fabs(d) > 0.004f) reel_angle_acc_ += std::fabs(d);
                constexpr float kToothRad = kPi / 12.0f;   // 15 deg -> 24 crisp clicks per full R3 revolution
                while (reel_angle_acc_ >= kToothRad) {
                    reel_angle_acc_ -= kToothRad;
                    reel_stick_t_ = now;
                    if (now - last_reel_click_t_ >= 0.026) {
                        last_reel_click_t_ = now;
                        emit_reel_click();
                    }
                }
            }
            reel_angle_prev_ = ang;
            reel_angle_ok_ = true;
        } else {
            reel_angle_ok_ = false;
        }
        if ((now - reel_stick_t_ > 0.25) && fs.reel > 0.005f) {
            reel_acc_ += float(dt) * (st == 7 ? 20.0f : 16.0f) * std::min(1.0f, fs.reel);
            while (reel_acc_ >= 1.0f) {
                reel_acc_ -= 1.0f;
                emit_reel_click();
            }
        }
    } else {
        reel_angle_ok_ = false;
        reel_angle_acc_ = 0.0f;
        reel_acc_ = 0.0f;
    }
    // R2: progressively heavier while loading the cast, crisp pulse on release, then strike on bite
    if (now < cast_pulse_until_) return fx::vibration(0, 5, 24);
    if (waiting) {
        if (now < bite_until_) return fx::vibration(2, 7, 9);
        if (now < nibble_until_) return fx::vibration(2, 3, 14);
        return fx::feedback(3, 1);
    }
    if (st == 2 || st == 3) {
        if (cast_start_t_ < 0) cast_start_t_ = now;
        float load = clampv(float((now - cast_start_t_) / 1.1), 0.0f, 1.0f);
        int s_hi = clampv(int(std::lround(2.0f + 5.0f * load)), 2, 7);
        int s_lo = std::max(1, s_hi / 2);
        return fx::multi_feedback({0, 0, s_lo, s_lo, s_hi - 1, s_hi - 1, s_hi, s_hi, s_hi, s_hi});
    }
    cast_start_t_ = -1;
    return fx::off();
}

fx::Block WeaponEngine::update_tension(const InputState& in, uint32_t pressed, double now, EngineFrame& f, const GameHints& g) {
    if (g.valid && id_ == "WEAPON_FISHINGROD") return update_fishing(in, now, f, g);
    const int raw = in.r2;
    const json& tn = tension_;
    auto jerk_gap = [&]() {
        auto v = jints(tn, "jerk_every_ms");
        float lo = v.size() == 2 ? float(v[0]) : 600, hi = v.size() == 2 ? float(v[1]) : 1800;
        return rng_.range(lo, hi) / 1000;
    };
    const bool is_lasso = id_.find("LASSO") != std::string::npos;
    bool live = g.valid && is_lasso;
    if (live) {                                              // the game tells us when the rope is on something
        if (g.lasso_attached && state_ != "tethered") {
            state_ = "tethered";
            tether_t_ = now;
            lasso_prev_ = g.lasso_pull;
            play(f, jstr(tn, "catch"));
        } else if (!g.lasso_attached && state_ == "tethered") {
            if (lasso_prev_ > 0.35f)
                play(f, "lasso_snap", clampv(0.55f + lasso_prev_ * 0.45f, 0.5f, 1.0f));
            state_ = "thrown";
            shot_t_ = now - 0.80;
            lasso_saw_unready_ = false;
            lasso_prev_ = 0;
        } else if (g.lasso_attached && state_ == "tethered" && lasso_prev_ - g.lasso_pull > 0.45f) {
            play(f, "lasso_snap", 0.7f);
        }
    }
    if (state_ == "ready") {
        if (is_lasso) {
            const bool can_wind = !live || ((l2_ >= kAimRaw || !g.hip_fire) && g.ready);
            if (raw >= break_raw_ && can_wind) {
                state_ = "spinning";
                lasso_spin_t_ = now;
                play(f, "lasso_spin", 0.85f);
                return fx::feedback(2, 2);
            }
        } else if (raw >= break_raw_ && prev_raw_ < break_raw_) {
            shot_t_ = now;
            play(f, shot_haptic_);
            state_ = "flying";
            return fx::off();
        }
        return fire_block(raw, now);
    }
    if (state_ == "spinning") {
        if (live && l2_ < kAimRaw && g.hip_fire) {
            state_ = "ready";
            return fx::off();
        }
        if (raw <= reset_raw_) {
            shot_t_ = now;
            lasso_saw_unready_ = live && !g.ready;
            play(f, shot_haptic_);
            state_ = live ? "thrown" : "flying";
            return fx::off();
        }
        const double spin_period = 0.65 / speed();
        if (now - lasso_spin_t_ >= spin_period) {
            lasso_spin_t_ = now;
            play(f, "lasso_spin", 0.85f);
        }
        return fx::feedback(2, 2);
    }
    if (state_ == "thrown") {
        if (live && !g.ready) lasso_saw_unready_ = true;
        const bool recovered = lasso_saw_unready_ ? (g.ready && now - shot_t_ >= 0.45) : (now - shot_t_ >= 1.65);
        if (raw <= reset_raw_ && (!live || recovered)) {
            state_ = "ready";
            lasso_saw_unready_ = false;
        }
        return fx::off();
    }
    if (state_ == "flying") {
        if (now - shot_t_ >= jnum(tn, "catch_ms", 500) / 1000 / speed()) {
            state_ = "tethered";
            tether_t_ = now;
            play(f, jstr(tn, "catch"));
            next_jerk_ = now + jerk_gap();
        }
        return fx::off();
    }
    if (state_ == "tethered") {
        if (!live && ((pressed & CIRCLE) || now - tether_t_ > jnum(tn, "hold_s", 12))) {
            state_ = "ready";
            return fx::off();
        }
        float t = float(now) * 1.3f + noise_phase_;
        float noise = 0.5f + 0.25f * std::sin(t) + 0.15f * std::sin(2.7f * t + 1) + 0.1f * std::sin(6.1f * t + 2);
        float pull = live ? 0.6f * g.lasso_pull + 0.4f * noise : noise;
        float strength = jnum(tn, "base", 3) + jnum(tn, "range", 4) * pull;
        if (raw >= break_raw_) strength += 1;
        bool jerk = live ? g.lasso_pull - lasso_prev_ > 0.25f : now >= next_jerk_;
        lasso_prev_ = g.lasso_pull;
        if (jerk && now > jerk_until_ + 0.25) {
            next_jerk_ = now + jerk_gap();
            jerk_until_ = now + 0.07;
            play(f, jstr(tn, "jerk"));
        }
        if (now < jerk_until_) strength = 8;
        int s_int = clampv(int(std::lround(strength)), 1, 8);
        // Both triggers stiffen while holding a roped target; hard pulls / jerks add struggle vibration
        bool struggling = (now < jerk_until_) || pull > 0.65f;
        fx::Block rope = struggling ? fx::vibration(1, std::max(4, s_int), clampv(int(std::lround(14.0f + pull * 14.0f)), 14, 28))
                                    : fx::feedback(1, s_int);
        f.l2 = rope;
        return rope;
    }
    return fx::off();
}

// ---------------- auto-align: fire exactly where this trigger really snaps ----------------
void WeaponEngine::analyse(double now) {
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (now - it->t < 0.06) { ++it; continue; }
        double t0 = it->t - 0.05, t1 = it->t + 0.06;
        float best_v = 0;
        int snap_from = -1;
        std::vector<float> speeds;
        const std::pair<double, int>* prev = nullptr;
        for (auto& h : history_) {
            if (h.first < t0 || h.first > t1) continue;
            if (prev) {
                float v = float((h.second - prev->second) / std::max(1e-4, h.first - prev->first));
                speeds.push_back(std::fabs(v));
                if (v > best_v) { best_v = v; snap_from = prev->second; }
            }
            prev = &h;
        }
        it = pending_.erase(it);
        if (speeds.size() < 2 || snap_from < 0) continue;
        std::sort(speeds.begin(), speeds.end());
        if (best_v < 1500 || best_v < 3 * speeds[speeds.size() / 2]) continue;
        // a real break can only happen where this gun's wall is: from one zone before the configured
        // break to three zones after it. Anything else is a fast pull or a tap, not a snap.
        if (snap_from < cal_.raw_at(std::max(1, break_zone_ - 1)) || snap_from > cal_.raw_at(std::min(10, break_zone_ + 3))) {
            LOGD("%s: ignored a jump at raw %d (not where the wall is)", id_.c_str(), snap_from);
            continue;
        }
        snaps_.push_back(snap_from);
        LOGD("%s: the trigger snapped at raw %d (shot point %d)", id_.c_str(), snap_from, break_raw_);
        if (snaps_.size() > 7) snaps_.erase(snaps_.begin());
        if (set_.auto_align && snaps_.size() >= 5 && kind_ == "gun") {
            std::vector<int> s = snaps_;
            std::sort(s.begin(), s.end());
            // move only on snaps that agree (the middle ones close together) and clearly elsewhere; then start
            // over, so snaps felt with the old point don't mix into the next decision - with 3 snaps and a 3-step
            // threshold it see-sawed between two points (~170 <-> ~218)
            const int lo = s[s.size() / 4], hi = s[s.size() - 1 - s.size() / 4];
            const int target = clampv(s[s.size() / 2] + 2, 30, 254);
            if (hi - lo <= 20 && std::abs(target - break_raw_) >= 8) {
                snaps_.clear();
                LOGI("%s: shot point %d -> %d (the trigger snaps at ~%d)", id_.c_str(), break_raw_, target, target - 2);
                break_raw_ = target;
                reset_raw_ = std::max(0, std::min(reset_raw_, target - 25));
                if (!learned_path.empty()) {             // remember it for the next game start (atomic write)
                    json l;
                    { std::ifstream in(learned_path); l = json::parse(in, nullptr, false); }
                    if (!l.is_object()) l = json::object();
                    l[id_] = target;
                    fs::path tmp = learned_path;
                    tmp += L".tmp";
                    bool wrote = false;
                    { std::ofstream out(tmp, std::ios::binary | std::ios::trunc); out << l.dump(2); wrote = out.good(); }
                    if (wrote) {
                        if (!MoveFileExW(tmp.c_str(), learned_path.c_str(), MOVEFILE_REPLACE_EXISTING))
                            DeleteFileW(tmp.c_str());
                    } else {
                        DeleteFileW(tmp.c_str());
                    }
                }
            }
        }
    }
}

}  // namespace dsr2
