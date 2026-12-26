// KSM's idle control - set the engine rpm at standstill with the cruise control buttons, like on a real truck.
//
//   cruise +      engage, or raise the rpm by one step (hold to repeat)
//   cruise -      lower by one step; back at idle = off
//   cruise on/off off
//   also off      brake, clutch, gear out of neutral, truck moving, engine off, pause
//
// The rpm is held with a virtual throttle (SCS input SDK, semantical "aforward") which the game ADDS to the pedal, so
// the pedal keeps working on top of it. Nothing in the game is patched or read from its memory: the plugin only uses
// the official SDK, so it does not depend on a game version. Buttons: whatever the player bound to the cruise control
// in the game (controls.sii of the active profile) - keyboard, mouse, wheel, button box or gamepad.
// Settings and log are in %APPDATA%\KSMIdleControl.
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dinput.h>
#include <xinput.h>
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <set>
#include "bindings.h"
#include "scssdk_telemetry.h"
#include "scssdk_input.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "eurotrucks2/scssdk_telemetry_eut2.h"
#include "eurotrucks2/scssdk_input_eut2.h"
#include "common/scssdk_telemetry_truck_common_channels.h"

#pragma comment(linker, "/EXPORT:scs_telemetry_init")
#pragma comment(linker, "/EXPORT:scs_telemetry_shutdown")
#pragma comment(linker, "/EXPORT:scs_input_init")
#pragma comment(linker, "/EXPORT:scs_input_shutdown")

#define PLUGIN_VERSION "1.0.0"

static HMODULE g_self;
static std::wstring g_data;                             // %APPDATA%\KSMIdleControl\ (with trailing backslash)
static std::wstring g_gameName = L"Euro Truck Simulator 2";
static scs_log_t g_gameLog;
static volatile LONG g_noButtons;                       // nothing bound to cruise +/- : tell the player in the game log

static void Log(const char* fmt, ...) {
    char msg[768];
    va_list a; va_start(a, fmt); vsnprintf(msg, sizeof(msg), fmt, a); va_end(a);
    FILE* f = _wfsopen((g_data + L"idle_control.log").c_str(), L"a", _SH_DENYNO);
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d %s\n", t.wHour, t.wMinute, t.wSecond, msg);
    fclose(f);
}

static void SetDataDir() {
    PWSTR roaming = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) g_data = std::wstring(roaming) + L"\\KSMIdleControl\\";
    CoTaskMemFree(roaming);
    CreateDirectoryW(g_data.c_str(), nullptr);
}

// ------------------------------------------------------------------ settings
struct Settings { float step = 50, maxRpm = 2000, ramp = 50, repeatMs = 1000, kp = 0.0008f, ki = 0.0012f, ff = 1.0f, revTop = 2200, csv = 0; };
static Settings g_set;

static void LoadSettings() {
    std::wstring path = g_data + L"settings.ini";
    FILE* f = _wfsopen(path.c_str(), L"r", _SH_DENYNO);
    if (!f) {
        f = _wfsopen(path.c_str(), L"w", _SH_DENYNO);
        if (f) {
            fputs("# KSM's idle control - changes apply within 2 seconds, also while the game runs\n"
                  "# step      rpm per press\nstep=50\n"
                  "# max_rpm   highest rpm you can set\nmax_rpm=2000\n"
                  "# ramp      how fast the engine goes to the new value (rpm per second)\nramp=50\n"
                  "# repeat_ms time between steps while you hold the button\nrepeat_ms=1000\n", f);
            fclose(f);
        }
        return;
    }
    char line[160], key[64]; float v;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf_s(line, " %63[a-z_] = %f", key, (unsigned)sizeof(key), &v) != 2) continue;
        if (!strcmp(key, "step") && v >= 10 && v <= 500) g_set.step = v;
        else if (!strcmp(key, "max_rpm") && v >= 600 && v <= 3000) g_set.maxRpm = v;
        else if (!strcmp(key, "ramp") && v >= 5) g_set.ramp = v;
        else if (!strcmp(key, "repeat_ms") && v >= 50) g_set.repeatMs = v;
        else if (!strcmp(key, "kp") && v >= 0) g_set.kp = v;
        else if (!strcmp(key, "ki") && v >= 0) g_set.ki = v;
        else if (!strcmp(key, "ff") && v >= 0) g_set.ff = v;
        else if (!strcmp(key, "rev_top") && v >= 1000) g_set.revTop = v;
        else if (!strcmp(key, "csv")) g_set.csv = v;
    }
    fclose(f);
}

// ------------------------------------------------------------------ where the game keeps its files
static std::wstring GameHome() {
    std::wstring base;
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i + 1 < argc; i++) if (!_wcsicmp(argv[i], L"-homedir")) base = argv[i + 1];
    if (argv) LocalFree(argv);
    if (base.empty()) {
        PWSTR docs = nullptr;                                     // also right when Documents is moved, e.g. to OneDrive
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) base = docs;
        CoTaskMemFree(docs);
    }
    return base + L"\\" + g_gameName + L"\\";
}

static bool FileTime(const std::wstring& p, FILETIME* t) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return false;
    *t = a.ftLastWriteTime; return true;
}

// follows game.log.txt for the profile the player picked
struct ProfileWatch {
    long long offset = 0; std::string name, type;
    void Poll(const std::wstring& home) {
        FILE* f = _wfsopen((home + L"game.log.txt").c_str(), L"rb", _SH_DENYNO);
        if (!f) return;
        _fseeki64(f, 0, SEEK_END); long long size = _ftelli64(f);
        if (size < offset) offset = 0;
        _fseeki64(f, offset, SEEK_SET);
        static char line[4096];
        ULONGLONG until = GetTickCount64() + 200;               // never stall on a huge log: go on next time
        while (fgets(line, sizeof(line), f)) {
            if (char* p = strstr(line, "New profile selected: '")) { p += 23; char* e = strrchr(p, '\''); if (e) name.assign(p, e); }
            else if (char* q = strstr(line, "Profile type: ")) { type = q + 14; while (!type.empty() && (type.back() == '\n' || type.back() == '\r')) type.pop_back(); }
            if (GetTickCount64() > until) break;
        }
        offset = _ftelli64(f);
        fclose(f);
    }
};

// controls.sii of the active profile, else the one written last
static std::wstring FindControls(const std::wstring& home, const ProfileWatch& profile) {
    FILETIME t;
    if (!profile.name.empty()) {
        std::wstring hex; for (unsigned char c : profile.name) { wchar_t b[3]; swprintf_s(b, L"%02X", c); hex += b; }
        std::wstring local = home + L"profiles\\" + hex + L"\\controls.sii", cloud = home + L"steam_profiles\\" + hex + L"\\controls.sii";
        bool isLocal = profile.type.find("local") != std::string::npos;
        if (FileTime(isLocal ? local : cloud, &t)) return isLocal ? local : cloud;
        if (FileTime(isLocal ? cloud : local, &t)) return isLocal ? cloud : local;
    }
    std::wstring best; FILETIME bt = {};
    for (const wchar_t* sub : { L"profiles\\", L"steam_profiles\\" }) {
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((home + sub + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            std::wstring p = home + sub + fd.cFileName + L"\\controls.sii";
            if (FileTime(p, &t) && CompareFileTime(&t, &bt) > 0) { bt = t; best = p; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return best;
}

static std::string ReadAll(const std::wstring& path) {
    std::string s; FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);
    if (!f) return s;
    char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && s.size() < 4000000) s.append(buf, n);
    fclose(f);
    return s;
}

// ------------------------------------------------------------------ the three cruise control actions
enum Action { kUp = 0, kDown = 1, kOff = 2 };
static const char* kMix[3] = { "cruiectrlinc", "cruiectrldec", "cruiectrl" };   // (sic) the game spells it this way
static const char* kLabel[3] = { "cruise +", "cruise -", "cruise on/off" };
static volatile LONG g_presses[3];
static volatile LONG g_stop;
static HANDLE g_thread;

struct ActionState { std::unique_ptr<ctl::Node> node; bool prev = false; ULONGLONG next = 0; };
static ActionState g_act[3];
static int g_pressLog;

static void UseControls(const ctl::Controls& c, const ctl::InputState& now) {
    bool any = false;
    for (int i = 0; i < 3; i++) {
        g_act[i].node = c.Compile(kMix[i]);
        g_act[i].prev = ctl::Eval(*g_act[i].node, now, GetTickCount64()) > 0.5f;   // held while loading: no press
        g_act[i].next = ~0ULL;
        auto it = c.mixes.find(kMix[i]);
        Log("%s: %s", kLabel[i], it == c.mixes.end() ? "(not found)" : it->second.c_str());
        if (i != kOff && ctl::Controls::UsesHardware(*g_act[i].node)) any = true;
    }
    if (!any) Log("Nothing is bound to cruise control + / - in the game. Bind them under Options > Keys & Buttons.");
    InterlockedExchange(&g_noButtons, any ? 0 : 1);
}

static void StepActions(const ctl::InputState& s, ULONGLONG now) {
    for (int i = 0; i < 3; i++) {
        ActionState& a = g_act[i];
        if (!a.node) continue;
        bool down = ctl::Eval(*a.node, s, now) > 0.5f;
        if (down && !a.prev) {
            InterlockedIncrement(&g_presses[i]);
            a.next = now + 700;
            if (g_pressLog < 40) { g_pressLog++; Log("pressed: %s", kLabel[i]); }
        } else if (down && i != kOff && now >= a.next) {
            InterlockedIncrement(&g_presses[i]);
            a.next = now + (ULONGLONG)g_set.repeatMs;
        }
        a.prev = down;
    }
}

// ------------------------------------------------------------------ keyboard, mouse, wheels, gamepads (own thread)
// Keyboard and mouse are only looked at (Windows key state), never opened as devices: a second DirectInput keyboard or
// mouse inside the game's process could take the input away from the game.

// Windows virtual key for a DirectInput scan code (the game's key names are physical key positions)
static UINT VkForScan(int dik, HKL layout) {
    switch (dik) {
    case 71: return VK_NUMPAD7; case 72: return VK_NUMPAD8; case 73: return VK_NUMPAD9; case 75: return VK_NUMPAD4; case 76: return VK_NUMPAD5;
    case 77: return VK_NUMPAD6; case 79: return VK_NUMPAD1; case 80: return VK_NUMPAD2; case 81: return VK_NUMPAD3; case 82: return VK_NUMPAD0;
    case 83: return VK_DECIMAL; case 55: return VK_MULTIPLY; case 74: return VK_SUBTRACT; case 78: return VK_ADD; case 181: return VK_DIVIDE;
    case 69: return VK_NUMLOCK; case 183: return VK_SNAPSHOT; case 197: return VK_PAUSE; case 156: return VK_RETURN;
    }
    return MapVirtualKeyExW(dik < 128 ? dik : 0xE000 | (dik & 0x7F), MAPVK_VSC_TO_VK_EX, layout);
}

static volatile LONG g_wheelNotches;
static LRESULT CALLBACK WheelHook(int code, WPARAM w, LPARAM l) {         // only installed when the wheel is bound
    if (code == HC_ACTION && w == WM_MOUSEWHEEL) InterlockedExchange(&g_wheelNotches, (short)HIWORD(((MSLLHOOKSTRUCT*)l)->mouseData) > 0 ? 1 : -1);
    return CallNextHookEx(nullptr, code, w, l);
}

struct Readers {
    IDirectInput8W* di = nullptr; HWND wnd = nullptr;
    IDirectInputDevice8W* joy[ctl::kJoys] = {};
    bool xinput[ctl::kJoys] = {};
    std::set<int> keys;                                   // scan codes that occur in the cruise control bindings
    bool wantMouse = false, wantWheel = false; HHOOK hook = nullptr;

    IDirectInputDevice8W* Open(const GUID& g) {
        IDirectInputDevice8W* d = nullptr;
        if (!di || FAILED(di->CreateDevice(g, &d, nullptr))) return nullptr;
        d->SetDataFormat(&c_dfDIJoystick2);
        d->SetCooperativeLevel(wnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE);     // alongside the game, never instead of it
        d->Acquire();
        return d;
    }
    static void Close(IDirectInputDevice8W*& d) { if (d) { d->Unacquire(); d->Release(); d = nullptr; } }
    bool OpenAll(const ctl::Controls& c) {                                      // false: a wheel is not plugged in (yet)
        bool complete = true;
        for (int i = 0; i < ctl::kJoys; i++) { Close(joy[i]); xinput[i] = false; }
        for (auto& d : c.devices) {
            int j = ctl::JoySlot(d.slot);
            if (j < 0) continue;
            if (d.kind == "xinput") { xinput[j] = true; continue; }
            if (d.kind != "di8") continue;
            size_t a = d.id.find('{'), b = d.id.find('}');
            if (a == std::string::npos || b == std::string::npos) continue;
            std::wstring w(d.id.begin() + a, d.id.begin() + b + 1); GUID g;
            if (CLSIDFromString(w.c_str(), &g) != S_OK) continue;
            joy[j] = Open(g);
            if (!joy[j]) complete = false;
        }
        return complete;
    }
    void Watch(const ctl::Node& n) {
        if (n.op == ctl::KEY) keys.insert(n.a);
        if (n.op == ctl::MOUSEB) wantMouse = true;
        if (n.op == ctl::WHEEL) wantWheel = true;
        for (auto& k : n.kid) Watch(*k);
    }
    void UpdateHook() {
        if (wantWheel && !hook) hook = SetWindowsHookExW(WH_MOUSE_LL, WheelHook, g_self, 0);
        if (!wantWheel && hook) { UnhookWindowsHookEx(hook); hook = nullptr; }
    }
    void Read(ctl::InputState& s) {
        s.Clear();
        HWND front = GetForegroundWindow();
        DWORD pid = 0, thread = GetWindowThreadProcessId(front, &pid);
        LONG notch = InterlockedExchange(&g_wheelNotches, 0);
        if (pid == GetCurrentProcessId()) {                                     // typing in another program does nothing
            HKL layout = GetKeyboardLayout(thread);
            for (int dik : keys) { UINT vk = VkForScan(dik, layout); if (vk && (GetAsyncKeyState(vk) & 0x8000)) s.key[dik] = 0x80; }
            if (wantMouse) {
                const int buttons[3] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON };
                for (int i = 0; i < 3; i++) if (GetAsyncKeyState(buttons[i]) & 0x8000) s.mouse[i] = 0x80;
            }
            s.wheel = notch;
        }
        for (int i = 0; i < ctl::kJoys; i++) {
            DIJOYSTATE2 j;
            if (!joy[i]) continue;
            joy[i]->Poll();
            if (FAILED(joy[i]->GetDeviceState(sizeof(j), &j))) { joy[i]->Acquire(); continue; }
            memcpy(s.joy[i].button, j.rgbButtons, sizeof(s.joy[i].button));
            for (int p = 0; p < 4; p++) s.joy[i].pov[p] = j.rgdwPOV[p];
            const LONG axes[8] = { j.lX, j.lY, j.lZ, j.lRx, j.lRy, j.lRz, j.rglSlider[0], j.rglSlider[1] };
            for (int k = 0; k < 8; k++) s.joy[i].axis[k] = (axes[k] - 32767.5f) / 32767.5f;
        }
        for (int i = 0; i < ctl::kJoys; i++) {
            if (!xinput[i]) continue;
            for (DWORD user = 0; user < 4; user++) {                            // any connected gamepad counts
                XINPUT_STATE x;
                if (XInputGetState(user, &x) != ERROR_SUCCESS) continue;
                static const WORD order[10] = { XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_LEFT_SHOULDER,
                    XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_START, XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB };
                WORD w = x.Gamepad.wButtons;
                for (int b = 0; b < 10; b++) if (w & order[b]) s.joy[i].button[b] = 0x80;
                bool up = (w & XINPUT_GAMEPAD_DPAD_UP) != 0, down = (w & XINPUT_GAMEPAD_DPAD_DOWN) != 0,
                     left = (w & XINPUT_GAMEPAD_DPAD_LEFT) != 0, right = (w & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
                if (up || down || left || right)
                    s.joy[i].pov[0] = up ? (right ? 4500 : left ? 31500 : 0) : down ? (right ? 13500 : left ? 22500 : 18000) : right ? 9000 : 27000;
                if (x.Gamepad.bLeftTrigger > 128) s.joy[i].axis[8] = 1;
                if (x.Gamepad.bRightTrigger > 128) s.joy[i].axis[9] = 1;
            }
        }
    }
    void CloseAll() { for (auto& j : joy) Close(j); wantWheel = false; UpdateHook(); }
};

static DWORD WINAPI ButtonThread(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = g_self; wc.lpszClassName = L"ksm_idle_control_input";
    RegisterClassW(&wc);
    Readers r;
    r.wnd = CreateWindowExW(0, wc.lpszClassName, L"ksm idle control", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, g_self, nullptr);
    HRESULT hr = DirectInput8Create(g_self, DIRECTINPUT_VERSION, IID_IDirectInput8W, (void**)&r.di, nullptr);
    if (FAILED(hr) || !r.wnd) Log("DirectInput is not available (0x%08lx)", hr);

    std::wstring home = GameHome(), loaded; FILETIME loadedAt = {};
    ProfileWatch profile; ctl::Controls controls; bool complete = true;
    ULONGLONG nextCheck = 0, nextRetry = 0;
    static ctl::InputState s;
    while (!g_stop && r.wnd) {
        ULONGLONG now = GetTickCount64();
        if (now >= nextCheck) {
            nextCheck = now + 2000;
            profile.Poll(home);
            std::wstring path = FindControls(home, profile);
            FILETIME when = {}; FileTime(path, &when);
            if (!path.empty() && (path != loaded || CompareFileTime(&when, &loadedAt) != 0)) {
                loaded = path; loadedAt = when;
                controls.Load(ReadAll(path));
                Log("bindings of profile '%s'", profile.name.empty() ? "(last used)" : profile.name.c_str());
                complete = r.OpenAll(controls);
                nextRetry = now + 10000;
                r.keys.clear(); r.wantMouse = r.wantWheel = false;
                for (int i = 0; i < 3; i++) r.Watch(*controls.Compile(kMix[i]));
                r.UpdateHook();
                r.Read(s);
                UseControls(controls, s);
            } else if (!complete && now >= nextRetry) {
                nextRetry = now + 10000;
                complete = r.OpenAll(controls);
                if (complete) Log("all controllers connected");
            }
        }
        r.Read(s);
        StepActions(s, now);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);           // answers the wheel hook at once
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    }
    r.CloseAll();
    if (r.di) r.di->Release();
    if (r.wnd) DestroyWindow(r.wnd);
    UnregisterClassW(wc.lpszClassName, g_self);
    CoUninitialize();
    return 0;
}

// ------------------------------------------------------------------ truck state (game thread)
static float g_rpm, g_speed, g_brake, g_clutch;
static int g_gear;
static bool g_engine, g_paused = true;

static SCSAPI_VOID OnFloat(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) { if (v) *(float*)ctx = v->value_float.value; }
static SCSAPI_VOID OnS32(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) { if (v) *(int*)ctx = v->value_s32.value; }
static SCSAPI_VOID OnBool(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) { if (v) *(bool*)ctx = v->value_bool.value != 0; }
static SCSAPI_VOID OnPause(const scs_event_t event, const void* const, const scs_context_t) { g_paused = event == SCS_TELEMETRY_EVENT_paused; }

// ------------------------------------------------------------------ rpm governor (game thread, once per frame)
static bool g_holding, g_autoGearbox;
static float g_target, g_rampRpm, g_integ, g_idle = 900;
static double g_clock, g_engagedAt;
static FILE* g_csv;
static int g_csvLines;

static void Release(const char* why) {
    if (g_holding) Log("off (%s)", why);
    g_holding = false; g_integ = 0;
    if (g_csv) fflush(g_csv);
}

static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static float Govern() {
    static LARGE_INTEGER freq, last; static double sinceReload;
    if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last); }
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float dt = (float)((double)(now.QuadPart - last.QuadPart) / freq.QuadPart); last = now;
    if (dt > 0.1f) dt = 0.1f;
    g_clock += dt;
    if ((sinceReload += dt) > 2) { sinceReload = 0; LoadSettings(); }

    LONG up = InterlockedExchange(&g_presses[kUp], 0), down = InterlockedExchange(&g_presses[kDown], 0), off = InterlockedExchange(&g_presses[kOff], 0);
    if (g_noButtons && g_gameLog) { g_gameLog(SCS_LOG_TYPE_warning, "[KSM idle control] nothing is bound to cruise control + / - ; bind them under Options > Keys & Buttons"); g_noButtons = 0; }

    if (!g_engine) { g_idle = 900; g_autoGearbox = false; }                   // learn again for the next engine / truck
    // an automatic gearbox that selects a gear by itself as soon as there is throttle would drive off: stop, and stay off
    if (g_holding && g_gear != 0 && g_clutch < 0.05f && g_clock - g_engagedAt < 2.0) {
        g_autoGearbox = true;
        Log("the gearbox engaged a gear by itself: idle control stays off until the engine is restarted");
    }
    const char* no = g_paused ? "pause" : !g_engine || g_rpm < 300 ? "engine off" : fabsf(g_speed) > 0.3f ? "truck moving" :
                     g_gear != 0 ? "gear engaged" : g_brake > 0.05f ? "brake" : g_clutch > 0.05f ? "clutch" : g_autoGearbox ? "automatic gearbox" : nullptr;
    if (no) { Release(no); return 0; }
    if (!g_holding && g_rpm >= 450 && g_rpm < g_idle) g_idle = g_rpm;

    if (off) Release("cruise button");
    if (up > 0) {
        if (!g_holding) {
            g_holding = true; g_integ = 0; g_rampRpm = g_rpm; g_engagedAt = g_clock;
            g_target = floorf(g_rpm / g_set.step + 0.5f) * g_set.step;
        }
        g_target = Clamp(g_target + up * g_set.step, g_idle, g_set.maxRpm);
        Log("target %.0f rpm (idle %.0f, now %.0f)", g_target, g_idle, g_rpm);
    }
    if (down > 0 && g_holding) {
        g_target -= down * g_set.step;
        if (g_target < g_idle + g_set.step * 0.5f) Release("back at idle");
        else Log("target %.0f rpm", g_target);
    }
    if (!g_holding) return 0;

    float move = g_set.ramp * dt;
    g_rampRpm += Clamp(g_target - g_rampRpm, -move, move);
    float err = g_rampRpm - g_rpm;
    float base = g_set.ff * Clamp((g_rampRpm - g_idle) / (g_set.revTop - g_idle), 0, 1);
    float raw = base + g_set.kp * err + g_integ;
    // no wind-up: not while saturated, and not while the pedal is revving far above the target
    if (err > -200 && !(raw >= 1 && err > 0) && !(raw <= 0 && err < 0)) g_integ = Clamp(g_integ + g_set.ki * err * dt, -0.6f, 0.9f);
    float u = Clamp(base + g_set.kp * err + g_integ, 0, 1);

    if (g_set.csv > 0.5f && !g_csv) {
        g_csv = _wfsopen((g_data + L"rpm.csv").c_str(), L"w", _SH_DENYNO);
        if (g_csv) fputs("t,target,ramp,rpm,throttle\n", g_csv);
    }
    if (g_csv && g_csvLines < 40000) { fprintf(g_csv, "%.3f,%.0f,%.0f,%.0f,%.4f\n", g_clock, g_target, g_rampRpm, g_rpm, u); g_csvLines++; }
    return u;
}

// The game calls this until it gets not_found. It must NEVER get "ok" twice in a row (that froze the game in a test
// build): at most one event, then not_found, and only when the value changed.
static float g_sent = -1;
static bool g_justReported;

static SCSAPI_RESULT InputEvent(scs_input_event_t* const e, const scs_u32_t flags, const scs_context_t) {
    if (g_justReported) { g_justReported = false; return SCS_RESULT_not_found; }
    if (flags & SCS_INPUT_EVENT_CALLBACK_FLAG_first_after_activation) g_sent = -1;
    float u = floorf(Govern() * 500 + 0.5f) / 500;
    if (u == g_sent) return SCS_RESULT_not_found;
    g_sent = u; g_justReported = true;
    e->input_index = 0;
    e->value_float.value = u;
    return SCS_RESULT_ok;
}

// ------------------------------------------------------------------ SDK entry points
static void SetGame(const char* id) { g_gameName = id && !strcmp(id, "ats") ? L"American Truck Simulator" : L"Euro Truck Simulator 2"; }

SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params) {
    if (version != SCS_TELEMETRY_VERSION_1_01 && version != SCS_TELEMETRY_VERSION_1_00) return SCS_RESULT_unsupported;
    const scs_telemetry_init_params_v101_t* p = static_cast<const scs_telemetry_init_params_v101_t*>(params);
    g_gameLog = p->common.log;
    SetDataDir();
    SetGame(p->common.game_id);
    p->register_for_event(SCS_TELEMETRY_EVENT_paused, OnPause, nullptr);
    p->register_for_event(SCS_TELEMETRY_EVENT_started, OnPause, nullptr);
    const struct { const char* name; scs_value_type_t type; scs_telemetry_channel_callback_t cb; void* store; } channels[] = {
        { SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm, SCS_VALUE_TYPE_float, OnFloat, &g_rpm },
        { SCS_TELEMETRY_TRUCK_CHANNEL_speed, SCS_VALUE_TYPE_float, OnFloat, &g_speed },
        { SCS_TELEMETRY_TRUCK_CHANNEL_input_brake, SCS_VALUE_TYPE_float, OnFloat, &g_brake },
        { SCS_TELEMETRY_TRUCK_CHANNEL_input_clutch, SCS_VALUE_TYPE_float, OnFloat, &g_clutch },
        { SCS_TELEMETRY_TRUCK_CHANNEL_engine_gear, SCS_VALUE_TYPE_s32, OnS32, &g_gear },
        { SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled, SCS_VALUE_TYPE_bool, OnBool, &g_engine },
    };
    for (auto& c : channels)
        if (p->register_for_channel(c.name, SCS_U32_NIL, c.type, SCS_TELEMETRY_CHANNEL_FLAG_none, c.cb, c.store) != SCS_RESULT_ok) {
            Log("telemetry channel %s not available", c.name);
            return SCS_RESULT_generic_error;
        }
    p->common.log(SCS_LOG_TYPE_message, "[KSM idle control] " PLUGIN_VERSION " loaded");
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void) { g_gameLog = nullptr; }

SCSAPI_RESULT scs_input_init(const scs_u32_t version, const scs_input_init_params_t* const params) {
    if (version != SCS_INPUT_VERSION_1_00) return SCS_RESULT_unsupported;
    const scs_input_init_params_v100_t* p = static_cast<const scs_input_init_params_v100_t*>(params);
    SetGame(p->common.game_id);
    SetDataDir();

    static const scs_input_device_input_t inputs[] = { { "aforward", "Idle control throttle", SCS_VALUE_TYPE_float } };
    scs_input_device_t dev = {};
    dev.name = "ksm_idle_control";
    dev.display_name = "KSM idle control";
    dev.type = SCS_INPUT_DEVICE_TYPE_semantical;
    dev.input_count = 1;
    dev.inputs = inputs;
    dev.input_event_callback = InputEvent;
    if (p->register_device(&dev) != SCS_RESULT_ok) { Log("could not register the input device"); return SCS_RESULT_generic_error; }

    DeleteFileW((g_data + L"idle_control.log").c_str());
    LoadSettings();
    Log("KSM's idle control " PLUGIN_VERSION " started: step %.0f rpm, max %.0f rpm", g_set.step, g_set.maxRpm);
    g_stop = 0; g_pressLog = 0; g_sent = -1; g_justReported = false; g_csvLines = 0;
    g_thread = CreateThread(nullptr, 0, ButtonThread, nullptr, 0, nullptr);
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_input_shutdown(void) {
    g_stop = 1;
    if (g_thread) { WaitForSingleObject(g_thread, 3000); CloseHandle(g_thread); g_thread = nullptr; }
    Release("game closing");
    if (g_csv) { fclose(g_csv); g_csv = nullptr; }
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}
