#include "input.h"

#include "config.h"
#include "log.h"
#include "world.h"

namespace dsr2 {

Input& input() {
    static Input* i = new Input();
    return *i;
}

static DWORD WINAPI hk_get_state(DWORD idx, XINPUT_STATE* s) { return input().get_state(idx, s); }
static DWORD WINAPI hk_set_state(DWORD idx, XINPUT_VIBRATION* v) { return input().set_state(idx, v); }

// Executable page within +-2 GB of `target` for a 14-byte absolute jump.
static void* alloc_near(void* target) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t t = uintptr_t(target), gran = si.dwAllocationGranularity;
    for (uintptr_t d = gran; d < 0x70000000; d += gran) {
        uintptr_t cands[2] = {t > d ? t - d : 0, t + d};
        for (uintptr_t cand : cands) {
            if (!cand) continue;
            cand &= ~(gran - 1);
            void* p = VirtualAlloc(reinterpret_cast<void*>(cand), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (p) return p;
        }
    }
    return nullptr;
}

// Redirect `target` to `detour` with an atomic 8-byte write (5-byte relative jump + 3 preserved bytes) to a relay.
static bool hook(void* target, void* detour) {
    if (!target) return false;
    auto* relay = static_cast<uint8_t*>(alloc_near(target));
    if (!relay) return false;
    relay[0] = 0xFF; relay[1] = 0x25;
    std::memset(relay + 2, 0, 4);
    std::memcpy(relay + 6, &detour, 8);
    DWORD relay_old = 0;
    if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &relay_old)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), relay, 14);
    intptr_t diff = intptr_t(relay) - (intptr_t(target) + 5);
    if (diff < INT32_MIN || diff > INT32_MAX) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(target, 8, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }
    int64_t orig = 0;
    std::memcpy(&orig, target, 8);
    uint8_t patch[8];
    std::memcpy(patch, &orig, 8);
    int32_t rel = int32_t(diff);
    patch[0] = 0xE9;
    std::memcpy(patch + 1, &rel, 4);
    int64_t next = 0;
    std::memcpy(&next, patch, 8);
    bool patched = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(target), next, orig) == orig;
    VirtualProtect(target, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, 8);
    if (!patched) VirtualFree(relay, 0, MEM_RELEASE);   // someone else patched it meanwhile
    return patched;
}

bool Input::install_hook() {
    HMODULE real = LoadLibraryW(L"xinput1_4.dll");
    if (real) {
        real_get_ = reinterpret_cast<decltype(real_get_)>(GetProcAddress(real, "XInputGetState"));
        real_set_ = reinterpret_cast<decltype(real_set_)>(GetProcAddress(real, "XInputSetState"));
    }
    HMODULE x = GetModuleHandleW(L"xinput9_1_0.dll");
    if (!x) x = LoadLibraryW(L"xinput9_1_0.dll");
    if (!x) {
        LOGE("xinput9_1_0.dll not loaded - cannot feed the game");
        return false;
    }
    bool a = hook(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")), reinterpret_cast<void*>(&hk_get_state));
    bool b = hook(reinterpret_cast<void*>(GetProcAddress(x, "XInputSetState")), reinterpret_cast<void*>(&hk_set_state));
    LOGI("XInput hook: GetState %s, SetState %s", a ? "ok" : "FAILED", b ? "ok" : "FAILED");
    return a && b;
}

static uint16_t vk_from_spec(const std::string& spec) {
    if (spec.empty()) return 0;
    if (spec.size() == 1) {
        char c = spec[0];
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return uint16_t(c);
        return 0;
    }
    if (spec[0] == 'F' && spec.size() <= 3 &&
        std::all_of(spec.begin() + 1, spec.end(), [](unsigned char c) { return std::isdigit(c); })) {
        int n = std::stoi(spec.substr(1));
        if (n >= 1 && n <= 24) return uint16_t(VK_F1 + (n - 1));
    }
    if (spec.size() == 4 && spec.rfind("NUM", 0) == 0 && spec[3] >= '0' && spec[3] <= '9')
        return uint16_t(VK_NUMPAD0 + (spec[3] - '0'));
    static const std::pair<const char*, uint16_t> named[] = {
        {"SPACE", VK_SPACE}, {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN}, {"TAB", VK_TAB},
        {"ESC", VK_ESCAPE}, {"ESCAPE", VK_ESCAPE}, {"BACKSPACE", VK_BACK}, {"BS", VK_BACK},
        {"LSHIFT", VK_LSHIFT}, {"SHIFT", VK_LSHIFT}, {"RSHIFT", VK_RSHIFT},
        {"LCTRL", VK_LCONTROL}, {"CTRL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL},
        {"LALT", VK_LMENU}, {"ALT", VK_LMENU}, {"RALT", VK_RMENU},
        {"INSERT", VK_INSERT}, {"INS", VK_INSERT}, {"DELETE", VK_DELETE}, {"DEL", VK_DELETE},
        {"HOME", VK_HOME}, {"END", VK_END}, {"PGUP", VK_PRIOR}, {"PAGEUP", VK_PRIOR},
        {"PGDN", VK_NEXT}, {"PAGEDOWN", VK_NEXT},
        {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT},
        {"MINUS", VK_OEM_MINUS}, {"OEM_MINUS", VK_OEM_MINUS},
        {"PLUS", VK_OEM_PLUS}, {"OEM_PLUS", VK_OEM_PLUS},
        {"NUM_ADD", VK_ADD}, {"NUM_SUB", VK_SUBTRACT}, {"NUM_MUL", VK_MULTIPLY}, {"NUM_DIV", VK_DIVIDE},
    };
    for (auto& [k, v] : named)
        if (spec == k) return v;
    if (spec.size() > 2 && spec[0] == '0' && spec[1] == 'X' &&
        std::all_of(spec.begin() + 2, spec.end(), [](unsigned char c) { return std::isxdigit(c); })) {
        unsigned long v = std::strtoul(spec.c_str() + 2, nullptr, 16);
        if (v >= 1 && v <= 254) return uint16_t(v);
    }
    if (spec.size() >= 2 &&
        std::all_of(spec.begin(), spec.end(), [](unsigned char c) { return std::isdigit(c); })) {
        unsigned long v = std::strtoul(spec.c_str(), nullptr, 10);
        if (v >= 1 && v <= 254) return uint16_t(v);
    }
    return 0;
}

TouchAction touch_action_from_name(const std::string& n0) {
    size_t a = n0.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {0, 0, 0.0};
    size_t b = n0.find_last_not_of(" \t\r\n");
    std::string n;
    for (char c : n0.substr(a, b - a + 1)) n += char(toupper((unsigned char)c));
    if (n == "OFF" || n == "NONE") return {0, 0, 0.0};
    if (n.rfind("KEY_", 0) == 0) {
        std::string spec = n.substr(4);
        double hold_s = 0.15;
        if (size_t colon = spec.find(':'); colon != std::string::npos) {
            std::string dur = spec.substr(colon + 1);
            spec = spec.substr(0, colon);
            if (dur == "HOLD") {
                hold_s = 0.70;
            } else {
                char* end = nullptr;
                double sec = std::strtod(dur.c_str(), &end);
                if (dur.empty() || !end || *end != '\0' || !std::isfinite(sec) || sec <= 0.0)
                    return {0, 0, 0.0};
                hold_s = clampv(sec, 0.05, 5.0);
            }
        }
        uint16_t vk = vk_from_spec(spec);
        return vk ? TouchAction{0, vk, hold_s} : TouchAction{0, 0, 0.0};
    }
    if (n == "LS" || n == "L3" || n == "CALM_HORSE" || n == "PAT_HORSE") return {XINPUT_GAMEPAD_LEFT_THUMB, 0, 0.22};
    if (n == "EAGLE_EYE") return {WORD(XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB), 0, 0.22};
    if (n == "MAP") return {XINPUT_GAMEPAD_START, 0, 0.70};
    if (n == "CINEMATIC") return {XINPUT_GAMEPAD_BACK, 0, 0.70};
    if (n == "LONG_WHISTLE") return {XINPUT_GAMEPAD_DPAD_UP, 0, 0.70};
    if (n == "SATCHEL") return {XINPUT_GAMEPAD_DPAD_RIGHT, 0, 0.70};
    if (n == "JOURNAL") return {XINPUT_GAMEPAD_DPAD_LEFT, 0, 0.70};
    if (n == "UP") return {XINPUT_GAMEPAD_DPAD_UP, 0, 0.18};
    static const std::pair<const char*, WORD> map[] = {
        {"A", XINPUT_GAMEPAD_A}, {"B", XINPUT_GAMEPAD_B}, {"X", XINPUT_GAMEPAD_X}, {"Y", XINPUT_GAMEPAD_Y},
        {"LB", XINPUT_GAMEPAD_LEFT_SHOULDER}, {"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER}, {"BACK", XINPUT_GAMEPAD_BACK},
        {"START", XINPUT_GAMEPAD_START}, {"RS", XINPUT_GAMEPAD_RIGHT_THUMB},
        {"DOWN", XINPUT_GAMEPAD_DPAD_DOWN}, {"LEFT", XINPUT_GAMEPAD_DPAD_LEFT}, {"RIGHT", XINPUT_GAMEPAD_DPAD_RIGHT},
    };
    for (auto& [k, v] : map) if (n == k) return {v, 0, 0.15};
    return {0, 0, 0.0};
}

WORD xbutton_from_name(const std::string& n0) {
    return touch_action_from_name(n0).buttons;
}

void Input::configure() {
    Config& c = config();
    GyroCfg gc;
    std::string mode = c.str("Gyro", "Mode", "off");
    for (char& ch : mode) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    gc.mode = (mode == "always") ? 2 : (mode == "aim" || mode == "1" || mode == "on" || mode == "true") ? 1 : 0;
    gc.smooth_th = std::max(0.1f, c.num("Gyro", "SmoothThreshold", 6.0f));
    gc.sensitivity = c.num("Gyro", "Sensitivity", 1.0f);
    gc.vert_ratio = c.num("Gyro", "VerticalRatio", 0.75f);
    gc.stick_rate = std::max(10.0f, c.num("Gyro", "StickRate", 90.0f));
    gc.stick_dz = clampv(c.num("Gyro", "StickDeadzone", 0.2f), 0.0f, 0.5f);
    gc.invert_x = c.flag("Gyro", "InvertX", false) ? -1.0f : 1.0f;
    gc.invert_y = c.flag("Gyro", "InvertY", false) ? -1.0f : 1.0f;
    std::string out_mode = c.str("Gyro", "Output", "camera");
    for (char& ch : out_mode) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    gc.stick_out = out_mode == "stick";
    hide_other_ = c.flag("General", "HideOtherPads", true);
    world().gyro_enabled = gc.mode != 0;
    world().gyro_wants_always = gc.mode == 2;
    auto to_cfg = [](const TouchAction& ta) -> TouchActionCfg { return {ta.buttons, ta.vk, ta.hold_s}; };
    std::string mute_raw = c.str("Touchpad", "MuteButton", "MUTE");
    std::string mute_norm;
    for (char ch : mute_raw) {
        if (!std::isspace(static_cast<unsigned char>(ch)))
            mute_norm.push_back(char(std::toupper(static_cast<unsigned char>(ch))));
    }
    const bool mute_mic = (mute_norm == "MUTE" || mute_norm == "MIC_MUTE" || mute_norm == "MIC");
    mute_is_mic_.store(mute_mic, std::memory_order_relaxed);
    std::lock_guard<std::mutex> l(mu_);
    touch_click_ = to_cfg(touch_action_from_name(c.str("Touchpad", "Click", "BACK")));
    swipe_[0] = to_cfg(touch_action_from_name(c.str("Touchpad", "SwipeUp", "")));
    swipe_[1] = to_cfg(touch_action_from_name(c.str("Touchpad", "SwipeDown", "")));
    swipe_[2] = to_cfg(touch_action_from_name(c.str("Touchpad", "SwipeLeft", "")));
    swipe_[3] = to_cfg(touch_action_from_name(c.str("Touchpad", "SwipeRight", "")));
    two_finger_ = to_cfg(touch_action_from_name(c.str("Touchpad", "TwoFingerTap", "")));
    mute_btn_ = mute_mic ? TouchActionCfg{} : to_cfg(touch_action_from_name(mute_raw));
    edge_paddle_l_ = to_cfg(touch_action_from_name(c.str("Edge", "LeftPaddle", "")));
    edge_paddle_r_ = to_cfg(touch_action_from_name(c.str("Edge", "RightPaddle", "")));
    edge_fn_l_ = to_cfg(touch_action_from_name(c.str("Edge", "LeftFn", "")));
    edge_fn_r_ = to_cfg(touch_action_from_name(c.str("Edge", "RightFn", "")));
    gyro_cfg_ = gc;
}

void Input::inject(WORD button, double seconds) {
    if (!button || seconds <= 0.0) return;
    double until = now_s() + seconds;
    std::lock_guard<std::mutex> l(mu_);
    for (auto& inj : injections_) {
        if (inj.button == button) {
            inj.until = std::max(inj.until, until);
            return;
        }
    }
    injections_.push_back({button, until});
}

void Input::inject_key(uint16_t vk, double seconds) {
    if (!vk || seconds <= 0.0) return;
    double until = now_s() + seconds;
    std::lock_guard<std::mutex> l(mu_);
    for (auto& inj : key_injections_) {
        if (inj.vk == vk) {
            inj.until = std::max(inj.until, until);
            return;
        }
    }
    key_injections_.push_back({vk, until});
}

void Input::set_key_sender_for_test(KeySender fn) {
    std::lock_guard<std::mutex> l(mu_);
    key_sender_ = fn;
    key_injections_.clear();
    active_vks_.clear();
}

static bool is_game_foreground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static bool is_extended_vk(uint16_t vk) {
    switch (vk) {
    case VK_INSERT:
    case VK_DELETE:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_LEFT:
    case VK_RIGHT:
    case VK_UP:
    case VK_DOWN:
    case VK_RCONTROL:
    case VK_RMENU:
    case VK_DIVIDE:
        return true;
    default:
        return false;
    }
}

static void send_vk(uint16_t vk, bool down, Input::KeySender custom) {
    if (custom) {
        custom(vk, down);
        return;
    }
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = WORD(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (is_extended_vk(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &in, sizeof in);
}

void Input::hold_lt(double seconds) {
    std::lock_guard<std::mutex> l(mu_);
    lt_until_ = seconds > 0 ? now_s() + seconds : 0;
}

void Input::probe_lt(int value) {
    std::lock_guard<std::mutex> l(mu_);
    lt_probe_ = value;
}

static SHORT stick(int v, bool invert) {
    int s = v >= 128 ? (v - 128) * 32767 / 127 : (v - 128) * 32768 / 128;
    if (invert) s = -s;
    return SHORT(clampv(s, -32768, 32767));
}

void Input::publish(const InputState& s, int game_rt, bool connected) {
    XINPUT_GAMEPAD g{};
    auto map = [&](uint32_t m, WORD x) { if (s.buttons & m) g.wButtons |= x; };
    map(CROSS, XINPUT_GAMEPAD_A);
    map(CIRCLE, XINPUT_GAMEPAD_B);
    map(SQUARE, XINPUT_GAMEPAD_X);
    map(TRIANGLE, XINPUT_GAMEPAD_Y);
    map(L1, XINPUT_GAMEPAD_LEFT_SHOULDER);
    map(R1, XINPUT_GAMEPAD_RIGHT_SHOULDER);
    map(CREATE, XINPUT_GAMEPAD_BACK);
    map(OPTIONS, XINPUT_GAMEPAD_START);
    map(L3, XINPUT_GAMEPAD_LEFT_THUMB);
    map(R3, XINPUT_GAMEPAD_RIGHT_THUMB);
    map(DPAD_UP, XINPUT_GAMEPAD_DPAD_UP);
    map(DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN);
    map(DPAD_LEFT, XINPUT_GAMEPAD_DPAD_LEFT);
    map(DPAD_RIGHT, XINPUT_GAMEPAD_DPAD_RIGHT);
    g.bLeftTrigger = BYTE(s.l2);
    g.bRightTrigger = BYTE(game_rt >= 0 ? game_rt : s.r2);
    g.sThumbLX = stick(s.lx, false);
    g.sThumbLY = stick(s.ly, true);
    raw_rx_ = s.rx;
    raw_ry_ = s.ry;
    g.sThumbRX = stick(s.rx, false);
    g.sThumbRY = stick(s.ry, true);
    // gyro rides on the right stick: it adds to your stick instead of fighting it (and the game ignores
    // scripted camera pitch while aiming)
    if (world().gyro_enabled.load()) {
        if (float gx = gyro_rx_.load(); gx != 0)
            g.sThumbRX = SHORT(clampv(int(g.sThumbRX) + int(gx * 32767.0f), -32768, 32767));
        if (float gy = gyro_ry_.load(); gy != 0)
            g.sThumbRY = SHORT(clampv(int(g.sThumbRY) + int(gy * 32767.0f), -32768, 32767));
    }
    double t = now_s();
    const bool fg = is_game_foreground();
    std::vector<uint16_t> to_press, to_release;
    KeySender sender = nullptr;
    {
        std::lock_guard<std::mutex> l(mu_);
        const bool tp_down = (s.buttons & TOUCHPAD) != 0;
        const bool mute_down = (s.buttons & MUTE) != 0;
        const bool paddle_l_down = (s.buttons & PADDLE_L) != 0;
        const bool paddle_r_down = (s.buttons & PADDLE_R) != 0;
        const bool fn_l_down = (s.buttons & FN_L) != 0;
        const bool fn_r_down = (s.buttons & FN_R) != 0;
        std::vector<uint16_t> desired_vks;
        auto add_vk = [&](uint16_t vk) {
            if (vk && std::find(desired_vks.begin(), desired_vks.end(), vk) == desired_vks.end())
                desired_vks.push_back(vk);
        };
        const bool allow_keys = connected && (key_sender_ != nullptr || fg);
        auto apply_held_action = [&](const TouchActionCfg& cfg, bool down, bool prev) {
            if (cfg.buttons) {
                if (cfg.hold_s >= 0.5) {
                    if (down && !prev) injections_.push_back({cfg.buttons, t + cfg.hold_s});
                } else if (down) {
                    g.wButtons |= cfg.buttons;
                }
            }
            if (allow_keys && cfg.vk) {
                if (cfg.hold_s >= 0.5) {
                    if (down && !prev) {
                        bool merged = false;
                        for (auto& inj : key_injections_) {
                            if (inj.vk == cfg.vk) {
                                inj.until = std::max(inj.until, t + cfg.hold_s);
                                merged = true;
                                break;
                            }
                        }
                        if (!merged) key_injections_.push_back({cfg.vk, t + cfg.hold_s});
                    }
                } else if (down) {
                    add_vk(cfg.vk);
                }
            }
        };
        apply_held_action(touch_click_, tp_down, prev_touchpad_btn_);
        apply_held_action(mute_btn_, mute_down, prev_mute_btn_);
        apply_held_action(edge_paddle_l_, paddle_l_down, prev_edge_paddle_l_);
        apply_held_action(edge_paddle_r_, paddle_r_down, prev_edge_paddle_r_);
        apply_held_action(edge_fn_l_, fn_l_down, prev_edge_fn_l_);
        apply_held_action(edge_fn_r_, fn_r_down, prev_edge_fn_r_);
        if (allow_keys) {
            for (auto it = key_injections_.begin(); it != key_injections_.end();) {
                if (t < it->until) {
                    add_vk(it->vk);
                    ++it;
                } else {
                    it = key_injections_.erase(it);
                }
            }
        } else {
            key_injections_.clear();
        }
        for (uint16_t vk : active_vks_)
            if (std::find(desired_vks.begin(), desired_vks.end(), vk) == desired_vks.end()) to_release.push_back(vk);
        for (uint16_t vk : desired_vks)
            if (std::find(active_vks_.begin(), active_vks_.end(), vk) == active_vks_.end()) to_press.push_back(vk);
        active_vks_ = std::move(desired_vks);
        sender = key_sender_;
        prev_touchpad_btn_ = tp_down;
        prev_mute_btn_ = mute_down;
        prev_edge_paddle_l_ = paddle_l_down;
        prev_edge_paddle_r_ = paddle_r_down;
        prev_edge_fn_l_ = fn_l_down;
        prev_edge_fn_r_ = fn_r_down;
        for (auto it = injections_.begin(); it != injections_.end();) {
            if (t < it->until) { g.wButtons |= it->button; ++it; }
            else it = injections_.erase(it);
        }
        if (t < lt_until_) g.bLeftTrigger = 255;          // the mod is holding L2 (focus for a greeting)
        if (lt_probe_ >= 0) g.bLeftTrigger = BYTE(lt_probe_);   // aim threshold measurement (world.cpp, F11)
        connected_ = connected;
        if (std::memcmp(&g, &state_.Gamepad, sizeof g) != 0) {
            state_.Gamepad = g;
            state_.dwPacketNumber = ++packet_;
        }
    }
    if (!to_release.empty() || !to_press.empty()) {
        std::lock_guard<std::mutex> kl(send_vk_mu_);
        for (uint16_t vk : to_release) send_vk(vk, false, sender);
        for (uint16_t vk : to_press) send_vk(vk, true, sender);
    }
}

DWORD Input::get_state(DWORD idx, XINPUT_STATE* out) {
    if (!out) return ERROR_BAD_ARGUMENTS;
    {
        std::lock_guard<std::mutex> l(mu_);
        if (connected_) {
            if (idx == 0) {
                *out = state_;
                if (state_.Gamepad.bRightTrigger >= 128) rt_press_read_t_ = now_s();   // debug: the game saw R2 pressed
                return ERROR_SUCCESS;
            }
            if (hide_other_.load()) return ERROR_DEVICE_NOT_CONNECTED;
        }
    }
    return real_get_ ? real_get_(idx, out) : ERROR_DEVICE_NOT_CONNECTED;   // passthrough outside mu_
}

DWORD Input::set_state(DWORD idx, XINPUT_VIBRATION* v) {
    if (!v) return ERROR_BAD_ARGUMENTS;
    bool ours;
    {
        std::lock_guard<std::mutex> l(mu_);
        ours = connected_;
    }
    if (ours) {
        if (idx == 0) {
            rumble_low_ = v->wLeftMotorSpeed / 65535.0f;
            rumble_high_ = v->wRightMotorSpeed / 65535.0f;
            return ERROR_SUCCESS;
        }
        if (hide_other_.load()) return ERROR_DEVICE_NOT_CONNECTED;
    }
    return real_set_ ? real_set_(idx, v) : ERROR_DEVICE_NOT_CONNECTED;
}

// Swipes (one finger, quick, long enough) and a two-finger tap become button presses.
void Input::track_touch(const InputState& s) {
    const bool any = s.touch[0].active || s.touch[1].active;
    const bool both = s.touch[0].active && s.touch[1].active;
    const TouchPoint* primary = nullptr;
    if (touching_) {
        for (int i = 0; i < 2; ++i)
            if (s.touch[i].active && s.touch[i].id == touch_id_) primary = &s.touch[i];
    } else if (any) {
        primary = s.touch[0].active ? &s.touch[0] : &s.touch[1];
        touching_ = true;
        touch_id_ = primary->id;
        sx_ = lx_ = primary->x;
        sy_ = ly_ = primary->y;
        touch_t_ = s.t;
        two_ = both;
        touch_clicked_ = (s.buttons & TOUCHPAD) != 0;
    }
    if (touching_) {
        if (both) two_ = true;
        if (s.buttons & TOUCHPAD) touch_clicked_ = true;
        if (primary) {
            lx_ = primary->x;
            ly_ = primary->y;
        }
        if (!any) {
            const bool clicked = touch_clicked_;
            touching_ = false;
            touch_clicked_ = false;
            touch_id_ = -1;
            if (clicked) return;
            double dt = s.t - touch_t_;
            int dx = lx_ - sx_, dy = ly_ - sy_;
            TouchActionCfg two_btn, sw[4];
            {
                std::lock_guard<std::mutex> l(mu_);
                two_btn = two_finger_;
                for (int i = 0; i < 4; ++i) sw[i] = swipe_[i];
            }
            auto fire = [&](const TouchActionCfg& act) {
                if (act.buttons) inject(act.buttons, act.hold_s);
                if (act.vk) inject_key(act.vk, act.hold_s);
            };
            if (two_ && dt < 0.35 && std::abs(dx) < 150 && std::abs(dy) < 150) {
                fire(two_btn);
            } else if (!two_ && dt < 0.75) {
                if (std::abs(dy) > 260 && std::abs(dy) > std::abs(dx)) {
                    fire(sw[dy < 0 ? 0 : 1]);
                } else if (std::abs(dx) > 380) {
                    fire(sw[dx < 0 ? 2 : 3]);
                }
            }
        }
    }
}

void Input::reset_gyro_state() {
    for (int i = 0; i < 3; ++i) {
        bias_[i] = 0.0f;
        still_ref_[i] = 0.0f;
    }
    still_ref_ok_ = false;
    still_time_ = 0.0f;
    smooth_yaw_ = smooth_pitch_ = 0.0f;
    aim_fade_ = 0.0f;
    aim_since_ = -1.0;
    gyro_t_ = 0.0;
    gyro_rx_ = 0.0f;
    gyro_ry_ = 0.0f;
}

// Gyro aim: a fine-tuning aid on top of the right stick, only while free-aiming (never during the game's
// lock-on). Uses gravity-projected player-space yaw and dt-scaled smoothing/bias learning so USB (250 Hz)
// and Bluetooth (~60 Hz) feel identical.
void Input::track_gyro(const InputState& s, bool aiming, bool can_gyro) {
    GyroCfg gc;
    {
        std::lock_guard<std::mutex> l(mu_);
        gc = gyro_cfg_;
    }
    const bool active = (gc.mode == 2 && can_gyro) || (gc.mode == 1 && aiming);
    if (!active) {
        aim_since_ = -1;
        aim_fade_ = 0;
        gyro_rx_ = 0;
        gyro_ry_ = 0;
        smooth_yaw_ = smooth_pitch_ = 0;
    }
    double dt = gyro_t_ > 0 ? s.t - gyro_t_ : 0;
    gyro_t_ = s.t;
    if (dt <= 0 || dt > 0.05) return;
    float r[3];
    for (int i = 0; i < 3; ++i) r[i] = float(s.gyro[i]) / 16.4f;   // deg/s
    // Learn bias only during true, variance-bounded stillness (never snap on a single moving sample or slow hand motion).
    constexpr float kMaxBias = 5.0f;
    constexpr float kStillBand = 1.2f;
    const bool plausible = std::fabs(r[0]) <= kMaxBias && std::fabs(r[1]) <= kMaxBias && std::fabs(r[2]) <= kMaxBias;
    const bool steady = plausible && still_ref_ok_ &&
                        std::fabs(r[0] - still_ref_[0]) <= kStillBand &&
                        std::fabs(r[1] - still_ref_[1]) <= kStillBand &&
                        std::fabs(r[2] - still_ref_[2]) <= kStillBand;
    if (steady) {
        still_time_ += float(dt);
        const float need = active ? 1.2f : 0.6f;
        if (still_time_ >= need && (!active || (gc.mode == 2 && !aiming))) {
            float alpha = 1.0f - std::exp(-float(dt) / 1.0f);   // slow 1.0 s EMA: never chases hand movement
            for (int i = 0; i < 3; ++i)
                bias_[i] = clampv(bias_[i] + (r[i] - bias_[i]) * alpha, -kMaxBias, kMaxBias);
        }
    } else {
        still_time_ = 0.0f;
        if (plausible) {
            for (int i = 0; i < 3; ++i) still_ref_[i] = r[i];
            still_ref_ok_ = true;
        } else {
            still_ref_ok_ = false;
        }
    }
    if (!active) return;
    if (aim_since_ < 0) aim_since_ = s.t;
    if (s.t - aim_since_ < 0.35) return;
    aim_fade_ = std::min(1.0f, aim_fade_ + float(dt) / 0.2f);

    float gx = r[0] - bias_[0], gy = r[1] - bias_[1], gz = r[2] - bias_[2];
    // Player-space yaw: project gyro onto normalized gravity vector (accel y/z) so reclined posture stays level
    float yaw = gy, pitch = gx;
    float ax = float(s.accel[0]), ay = float(s.accel[1]), az = float(s.accel[2]);
    float alen = std::sqrt(ax * ax + ay * ay + az * az);
    if (alen > 2000.0f) {
        float ny = ay / alen, nz = az / alen;
        float horiz = std::sqrt(ny * ny + nz * nz);
        if (horiz > 0.3f) yaw = (gy * ny + gz * nz) / horiz;
    }
    // dt-independent soft tiered smoothing: tiny tremors smoothed (tau = 32 ms), deliberate turns pass straight through
    float th = gc.smooth_th;
    float ema = 1.0f - std::exp(-float(dt) / 0.032f);
    auto split = [&](float v, float& sm) {
        float direct = clampv((std::fabs(v) - th * 0.5f) / (th * 0.5f), 0.0f, 1.0f);
        sm += (v * (1.0f - direct) - sm) * ema;
        return v * direct + sm;
    };
    auto deadzone = [](float v, float dz) {
        float a = std::fabs(v);
        return a <= dz ? 0.0f : std::copysign(a - dz, v);
    };
    float y = deadzone(split(yaw, smooth_yaw_), 0.8f);
    float pch = deadzone(split(pitch, smooth_pitch_), 0.8f);

    float sens = gc.sensitivity * aim_fade_;
    auto to_stick = [&](float rate) {
        float v = std::min(1.0f, std::fabs(rate) / gc.stick_rate);
        return v < 1e-3f ? 0.0f : std::copysign(gc.stick_dz + (1.0f - gc.stick_dz) * v, rate);
    };
    bool stick_busy = std::abs(int(s.rx) - 128) > 20 || std::abs(int(s.ry) - 128) > 20;
    world().gyro_stick_busy = stick_busy;
    if (gc.stick_out) {
        gyro_rx_ = to_stick(-y * sens * gc.invert_x);
        gyro_ry_ = to_stick(pch * sens * gc.vert_ratio * gc.invert_y);
    } else {
        gyro_rx_ = 0;
        gyro_ry_ = 0;
        if (!stick_busy) world().add_gyro(y * float(dt) * sens * gc.invert_x, pch * float(dt) * sens * gc.vert_ratio * gc.invert_y);
    }
    if (s.t - gyro_log_t_ > 0.5) {
        gyro_log_t_ = s.t;
        LOGD("gyro: raw %+.1f %+.1f %+.1f deg/s, bias %+.1f %+.1f %+.1f -> yaw %+.1f pitch %+.1f -> stick x %+.2f y %+.2f",
             r[0], r[1], r[2], bias_[0], bias_[1], bias_[2], y, pch, gyro_rx_.load(), gyro_ry_.load());
    }
}

}  // namespace dsr2
