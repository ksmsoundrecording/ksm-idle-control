<img src="docs/emblem.png" width="120" align="right" alt="KSM's idle control">

# KSM's idle control

Set the engine speed while standing still in **Euro Truck Simulator 2** with your cruise control buttons, like the idle speed control on a real truck.

*Nederlands: zie [README.txt](README.txt) voor de handleiding in het Nederlands en Engels.*

| Button | What happens |
| --- | --- |
| Cruise + | rpm up in steps of 50; hold to keep going |
| Cruise − | rpm down; back at idle switches it off |
| Cruise on/off, brake, clutch, a gear, driving off | off at once |

It follows whatever you bound to cruise control in the game: wheel, button box, keyboard, mouse or gamepad, also combinations. Settings: `%APPDATA%\KSMIdleControl\settings.ini`.

## How it works

- A plugin built on the official **SCS SDK** only. Nothing in the game is patched or read from its memory.
- It registers an input device that feeds `aforward` (the game adds this to your pedal) and holds the rpm with a small PI controller, using the telemetry channels for rpm, speed, brake, clutch, gear and engine state.
- [bindings.h](bindings.h) reads `controls.sii` of the active profile and evaluates the cruise control expressions. Keyboard and mouse are only looked at through the Windows key state, never opened as devices.

## Building

You need Windows, Visual Studio with the C++ tools and the [SCS SDK](https://modding.scssoft.com/wiki/Documentation/Engine/SDK/Telemetry) (tested with 1.14).

```powershell
powershell -ExecutionPolicy Bypass -File .\build_installer.ps1
```

This draws the icons, builds the plugin, runs the offline tests and packs `out\KSM_Idle_Control_Setup.exe`. The SDK is expected in `Downloads\scs_sdk_1_14`; otherwise set the `SCS_SDK` environment variable. For only the plugin and tests: `build_plugin.ps1 -Test`.

## Status

Made for ETS2 1.62. An earlier build was used in the game with a wheel; the 1.0.0 build has so far been tested offline only. Keyboard, mouse and gamepad bindings have not been tried in the game yet, and the order of gamepad buttons is an assumption. Not tested with TruckersMP or American Truck Simulator. Reports are welcome.

## Licence

MIT, see [LICENSE](LICENSE). The KSM Soundrecording logo is **not** part of this repository and not covered by the licence; without it the build writes "KSM" in plain type.
