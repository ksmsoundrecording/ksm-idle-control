// Offline tests: binding reader with made-up button states, the rpm governor against a simulated engine, and the
// real profile on this machine. Run through test.ps1.
#include "../ksm_idle_control.cpp"

static int g_fail;
static void Check(const char* what, bool ok) { printf("  %-4s %s\n", ok ? "ok" : "FAIL", what); if (!ok) g_fail++; }

static ctl::InputState S() { ctl::InputState s; s.Clear(); return s; }

// press counts per action while holding a state for ms milliseconds
struct Rig {
    unsigned long long t = 100000;
    void Load(const char* sii) { ctl::Controls c; c.Load(sii); UseControls(c, S()); Drain(); }
    void Drain() { for (int i = 0; i < 3; i++) g_presses[i] = 0; }
    void Hold(const ctl::InputState& s, int ms) { for (int k = 0; k < ms; k += 10) { StepActions(s, t); t += 10; } }
    int Count(int a) { int n = g_presses[a]; g_presses[a] = 0; return n; }
    int Tap(const ctl::InputState& s, int action) { Drain(); Hold(s, 100); Hold(S(), 700); return Count(action); }
};

#define HEAD "config_lines[0]: \"device keyboard `sys.keyboard`\"\nconfig_lines[1]: \"device mouse `fusion.mouse`\"\n" \
    "config_lines[2]: \"device joy `di8.'{00000000-1111-2222-3333-444444444444}|{00000000-0000-0000-0000-504944564944}'`\"\n" \
    "config_lines[3]: \"device joy2 `xinput.xinput_gamepad_1`\"\n" \
    "config_lines[4]: \"mix any_shift `keyboard.lshift?0 | keyboard.rshift?0`\"\nconfig_lines[5]: \"mix shift_only `any_shift & (! any_ctrl)`\"\n" \
    "config_lines[6]: \"mix any_ctrl `keyboard.lctrl?0 | keyboard.rctrl?0`\"\nconfig_lines[7]: \"mix no_modifier `(! any_shift) & (! any_ctrl)`\"\n"
#define MIXES(up, down, off) HEAD "config_lines[9]: \"mix cruiectrlinc `" up "`\"\nconfig_lines[10]: \"mix cruiectrldec `" down "`\"\nconfig_lines[11]: \"mix cruiectrl `" off "`\"\n"

static void BindingTests() {
    Rig r;
    puts("keyboard keys as Windows sees them");
    HKL us = GetKeyboardLayout(0);
    Check("letters, arrows, numpad, right modifiers", VkForScan(0x2E, us) == 'C' && VkForScan(0xC8, us) == VK_UP && VkForScan(0x4E, us) == VK_ADD &&
          VkForScan(0x48, us) == VK_NUMPAD8 && VkForScan(0x36, us) == VK_RSHIFT && VkForScan(0x9D, us) == VK_RCONTROL && VkForScan(0x3B, us) == VK_F1);
    puts("wheel buttons");
    r.Load(MIXES("unbound?0 | joy.b27?0 | semantical.cruiectrlinc?0", "unbound?0 | joy.b26?0 | semantical.cruiectrldec?0", "keyboard.c?0 | joy.b25?0 | semantical.cruiectrl?0"));
    auto s = S(); s.joy[0].button[26] = 0x80; Check("button 27 = cruise +", r.Tap(s, kUp) == 1);
    s = S(); s.joy[0].button[25] = 0x80; Check("button 26 = cruise -", r.Tap(s, kDown) == 1);
    s = S(); s.key[0x2E] = 0x80; Check("keyboard C = on/off", r.Tap(s, kOff) == 1);
    s = S(); s.joy[0].button[26] = 0x80; r.Drain(); r.Hold(s, 3000); Check("held 3 s: at 0, 0.7, 1.7 and 2.7 s", r.Count(kUp) == 4); r.Hold(S(), 100);

    puts("keyboard, with combinations");
    r.Load(MIXES("modifier(shift_only, keyboard.uarrow?0)", "modifier(shift_only, keyboard.darrow?0)", "modifier(no_modifier, keyboard.numenter?0)"));
    s = S(); s.key[0xC8] = 0x80; Check("arrow without shift does nothing", r.Tap(s, kUp) == 0);
    s.key[0x2A] = 0x80; Check("shift + arrow up = cruise +", r.Tap(s, kUp) == 1);
    s = S(); s.key[0xD0] = 0x80; s.key[0x36] = 0x80; Check("right shift + arrow down = cruise -", r.Tap(s, kDown) == 1);
    r.Load(MIXES("keyboard.numplus?0", "keyboard.numminus?0", "keyboard.x56?0"));
    s = S(); s.key[0x4E] = 0x80; Check("numpad plus", r.Tap(s, kUp) == 1);
    s = S(); s.key[0x4A] = 0x80; Check("numpad minus", r.Tap(s, kDown) == 1);
    s = S(); s.key[0x56] = 0x80; Check("unnamed key x56", r.Tap(s, kOff) == 1);

    puts("gamepad, d-pad, mouse");
    r.Load(MIXES("joy2.pov1_up?0", "joy2.pov1_down?0", "joy2.b3?0"));
    s = S(); s.joy[1].pov[0] = 0; Check("d-pad up", r.Tap(s, kUp) == 1);
    s = S(); s.joy[1].pov[0] = 18000; Check("d-pad down", r.Tap(s, kDown) == 1);
    s = S(); s.joy[1].button[2] = 0x80; Check("gamepad button 3", r.Tap(s, kOff) == 1);
    r.Load(MIXES("mouse.wheel_up?0", "mouse.wheel_down?0", "mouse.button_middle?0"));
    s = S(); s.wheel = 1; Check("mouse wheel up", r.Tap(s, kUp) >= 1);
    s = S(); s.wheel = -1; Check("mouse wheel down", r.Tap(s, kDown) >= 1);

    puts("long and short press");
    r.Load(MIXES("short_press(joy.b1?0)", "long_press(joy.b1?0)", "unbound?0"));
    s = S(); s.joy[0].button[0] = 0x80;
    r.Drain(); r.Hold(s, 150); r.Hold(S(), 100); Check("short press = cruise + only", r.Count(kUp) == 1 && r.Count(kDown) == 0);
    r.Drain(); r.Hold(s, 800); r.Hold(S(), 100); Check("long press = cruise - only", r.Count(kUp) == 0 && r.Count(kDown) == 1);

    puts("nothing bound");
    r.Load(MIXES("unbound?0 | semantical.cruiectrlinc?0", "unbound?0 | semantical.cruiectrldec?0", "keyboard.c?0"));
    Check("player is warned", g_noButtons == 1);
}

// ---------------------------------------------------------------- governor
static float engine = 550, axis;
static float Run(float pedal, int ms) {
    for (int t = 0; t < ms; t += 16) {
        for (int call = 0; call < 100; call++) {                      // drain the callback like the game does
            scs_input_event_t e = {};
            if (InputEvent(&e, SCS_INPUT_EVENT_CALLBACK_FLAG_first_in_frame, nullptr) != SCS_RESULT_ok) break;
            axis = e.value_float.value;
        }
        float thr = axis + pedal; if (thr > 1) thr = 1;
        engine += (550 + thr * 1650 - engine) * 0.016f / 0.35f;
        g_rpm = engine;
        Sleep(16);
    }
    return g_rpm;
}
static bool Near(float a, float b) { return fabsf(a - b) < 8; }

static void GovernorTests() {
    puts("rpm governor (simulated engine, faster ramp than default)");
    g_paused = false; g_engine = true; g_rpm = engine; g_set.ramp = 300;
    Run(0, 1000);
    g_presses[kUp] = 1; Check("press: 600 rpm", Near(Run(0, 2000), 600));
    g_presses[kUp] = 5; { float v = Run(0, 4500); printf("       rpm %.0f target %.0f\n", v, g_target); Check("5 presses: 850 rpm", Near(v, 850)); }
    Check("pedal still revs on top", Run(0.8f, 1500) > 1600);
    Check("pedal released: back to 850", Near(Run(0, 3000), 850));
    g_presses[kDown] = 2; Check("2 down: 750 rpm", Near(Run(0, 2500), 750));
    g_brake = 0.5f; Run(0, 1500); g_brake = 0; Check("brake switches off", !g_holding && Near(Run(0, 500), 550));
    g_presses[kUp] = 3; Run(0, 2000); g_clutch = 1; g_gear = 1; Run(0, 100); g_clutch = 0; g_gear = 0; Check("shifting with clutch: off, not locked", !g_holding && !g_autoGearbox);
    Run(0, 1000); g_presses[kUp] = 2; Run(0, 300); g_gear = 1; Run(0, 100); g_gear = 0; Check("gearbox shifts by itself: locked off", g_autoGearbox && !g_holding);
    g_presses[kUp] = 1; Run(0, 300); Check("stays off", !g_holding);
    g_engine = false; Run(0, 200); g_engine = true; Run(0, 800); g_presses[kUp] = 1; Run(0, 300); Check("engine restart unlocks", g_holding);
    g_speed = 2; Run(0, 200); g_speed = 0; Check("driving off switches off", !g_holding);
    g_paused = true; g_presses[kUp] = 1; Run(0, 200); g_paused = false; Check("presses in menus are ignored", !g_holding);
}

int main() {
    g_self = GetModuleHandleA(nullptr);
    wchar_t tmp[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, tmp); g_data = std::wstring(tmp) + L"\\";
    DeleteFileW((g_data + L"idle_control.log").c_str()); DeleteFileW((g_data + L"settings.ini").c_str());
    LoadSettings(); LoadSettings();

    BindingTests();
    GovernorTests();

    puts("profile on this computer");
    std::wstring home = GameHome(); ProfileWatch pw; for (int i = 0; i < 100; i++) pw.Poll(home);
    std::wstring path = FindControls(home, pw);
    printf("  home     %ls\n  profile  '%s' (%s)\n  controls %ls\n", home.c_str(), pw.name.c_str(), pw.type.c_str(), path.c_str());
    if (path.empty()) puts("  skip no controls.sii here");
    else {
        ctl::Controls c; c.Load(ReadAll(path)); UseControls(c, S());
        Check("cruise +/- are bound", ctl::Controls::UsesHardware(*g_act[kUp].node) && ctl::Controls::UsesHardware(*g_act[kDown].node));
    }
    printf("%s (%d failed)\n", g_fail ? "TESTS FAILED" : "ALL TESTS PASSED", g_fail);
    return g_fail ? 1 : 0;
}
