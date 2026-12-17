# Keybind Inspector SKSE (`keybind-inspector-skse`)

Multi-source Skyrim SE/AE keybind conflict inspector SKSE plugin and reusable C++ core library (`keybind-core`).

Copyright (C) 2026 momoyuki — Licensed under GNU GPL v3.0 or later (`GPL-3.0-or-later`).

## Why this project exists

Modded Skyrim setups easily accumulate dozens of hotkeys across Vanilla `ControlMap`, SkyUI MCMs, MCM Helper, SKSE Menu Framework, and loose SKSE plugin configs. Binding a mod hotkey onto an active game control (such as **`F5` QuickSave**) or another mod's hotkey can cause frozen controls, dual-firing actions, or broken saves.

**Scope (Phase A — Read-only Inspector & Conflict Prevention API):**
- Inspects keybinds and conflicts across sources without mutating other mods' config files.
- Supports a single DLL across **Skyrim SE 1.5.97, AE 1.6.x (including 1.6.1170), and 1.7.x** via `CommonLibSSE-NG` (`v17.0.0`).
- Provides a **Tiered Shared-Core Architecture**:
  - `keybind-core` (pure C++23 static library, unit-tested independently via CTest) can be embedded for passive, zero-hook conflict checking (e.g. in **SlaveTats UI**).
  - `KeybindInspector.dll` (standalone SKSE mod) adds deep runtime scanners (Papyrus `RegisterForKey` hooks, on-demand Classic SkyUI MCM scanning, `RE::ControlMap`) and exposes a stable C/SKSE Messaging API (`include/KeybindInspectorAPI.h`) so compatible mods can auto-upgrade to full conflict checking.

## Roadmap

- **PR-A1 (`keybind-core` + API Contract):** Key normalization (`DXScanCode <-> Win32 VK <-> Name`), ANSI keyboard layout map, multi-tier `ConflictAnalyzer` (including `F5` QuickSave protection & `Plain` vs `Modifier+Key` detection), `FreeKeyFinder`, `KeybindInspectorAPI.h`, and minimal CommonLibSSE-NG plugin skeleton. *(Current)*
- **PR-A2 (Passive Config Scanners):** `McmHelperScanner`, `SmfConfigScanner`, `KnownModProfileScanner`, and `GenericConfigScanner` with blocklists.
- **PR-A3 (Skyrim Runtime Scanners & API Server):** `ControlMapScanner`, `McmHelperRuntimeResolver`, `PapyrusKeyHook`, on-demand `ClassicMcmScanner` with timeout watchdog, and `MessagingApiServer`.
- **PR-A4 (In-Game SKSE Menu Framework UI & Export):** 4-tab Inspector UI (`Conflicts`, `All Keybinds`, `Free Keys`, `Settings & Scan`) and `.txt`/`.json` report export.

## Building & Testing

### Linux / Core-Only Unit Tests (Debug & Release)

```bash
cmake --preset core-debug
cmake --build build/core-debug
ctest --test-dir build/core-debug --output-on-failure

cmake --preset core-release
cmake --build build/core-release
ctest --test-dir build/core-release --output-on-failure
```

### Windows (Full `KeybindInspector.dll` + Core Tests)

Requirements:
- Visual Studio 2022 with *Desktop development with C++*
- CMake 3.21+ and Ninja
- vcpkg with `VCPKG_ROOT` set

```powershell
.\build.ps1 -Config debug
ctest --test-dir build/debug --output-on-failure

.\build.ps1 -Config release
ctest --test-dir build/release --output-on-failure
```

Output DLL: `build\release\KeybindInspector.dll` -> deploy to `<mod>\SKSE\Plugins\KeybindInspector.dll` in MO2 or Vortex.
