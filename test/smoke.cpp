// Loads the built DLL the way the game does (fake SDK host), lets the button thread run and unloads it again.
#include <windows.h>
#include <cstdio>
#include "scssdk_telemetry.h"
#include "scssdk_input.h"

static SCSAPI_VOID GameLog(const scs_log_type_t, const scs_string_t m) { printf("  game log: %s\n", m); }
static SCSAPI_RESULT Ev(const scs_event_t, const scs_telemetry_event_callback_t, const scs_context_t) { return SCS_RESULT_ok; }
static SCSAPI_RESULT Ch(const scs_string_t, const scs_u32_t, const scs_value_type_t, const scs_u32_t, const scs_telemetry_channel_callback_t, const scs_context_t) { return SCS_RESULT_ok; }
static scs_input_event_callback_t g_cb;
static SCSAPI_RESULT Dev(const scs_input_device_t* const d) { g_cb = d->input_event_callback; printf("  device '%s', input '%s'\n", d->name, d->inputs[0].name); return SCS_RESULT_ok; }

int main(int argc, char**) {
    HMODULE dll = LoadLibraryW(L"..\\out\\ksm_idle_control.dll");
    if (!dll) { puts("FAIL load"); return 1; }
    auto ti = (decltype(&scs_telemetry_init))GetProcAddress(dll, "scs_telemetry_init");
    auto ts = (decltype(&scs_telemetry_shutdown))GetProcAddress(dll, "scs_telemetry_shutdown");
    auto ii = (decltype(&scs_input_init))GetProcAddress(dll, "scs_input_init");
    auto is = (decltype(&scs_input_shutdown))GetProcAddress(dll, "scs_input_shutdown");
    if (!ti || !ts || !ii || !is) { puts("FAIL exports"); return 1; }

    scs_telemetry_init_params_v101_t t = {};
    t.common.game_id = "eut2"; t.common.game_name = "Euro Truck Simulator 2"; t.common.log = GameLog;
    t.register_for_event = Ev; t.register_for_channel = Ch;
    scs_input_init_params_v100_t i = {};
    i.common.game_id = "eut2"; i.common.game_name = "Euro Truck Simulator 2"; i.common.log = GameLog;
    i.register_device = Dev;
    if (ti(SCS_TELEMETRY_VERSION_1_01, &t) != SCS_RESULT_ok || ii(SCS_INPUT_VERSION_1_00, &i) != SCS_RESULT_ok) { puts("FAIL init"); return 1; }
    Sleep(3000);
    int events = 0; scs_input_event_t e;
    for (int frame = 0; frame < 100; frame++) { for (int n = 0; n < 50 && g_cb(&e, SCS_INPUT_EVENT_CALLBACK_FLAG_first_in_frame, nullptr) == SCS_RESULT_ok; n++) events++; Sleep(10); }
    printf("  %d input event(s) in 100 paused frames\n", events);
    is(); ts(); FreeLibrary(dll);
    puts(events <= 1 ? "SMOKE OK" : "FAIL too many events");
    return events <= 1 ? 0 : 1;
}
