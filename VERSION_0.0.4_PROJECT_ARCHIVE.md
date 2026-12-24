# Capitalist 03 — Version 0.0.4 Project Archive Notes

Snapshot date: `2026-12-24`

## What Changed in v0.0.4

**Version 0.0.4** migrates the editor and Jenova runtime from **Godot 4.6 custom build** (`4.6.stable.custom_build`) to **Godot Engine Jenova Compatible 4.7 Stable** (`4.7.stable.jenova_core.30797b8b1`) with **Jenova Runtime `0.3.9.9 Beta` (Hotfix 7)**.

Why this migration matters:
- Aligns the editor binary with the project's already-installed **`GodotSDK-4.7.0`** and **`CarbonToolkit-1.2.2`**, eliminating the `4.6` editor / `4.7` SDK mismatch hazard (`Method bind was not found` errors from `godot-cpp` 4.6 → 4.7 breaking changes).
- Prepares the project for **Jenova `0.4.0.0 LTS`**, which requires Godot 4.7 Stable as its minimum version.
- Stays on **Godot 4.7 Stable (MSVC)** rather than jumping to experimental **Chadot 4.8 R7**, which currently suffers from upstream Godot 4.8 FPS/sorting regressions (and is explicitly not recommended yet for production work by the Jenova developer).

---

## Migration Details

- **New editor binary (installed alongside preserved 4.6):**
  - `Godot.Jenova.Win64.exe` (`4.7.stable.jenova_core.30797b8b1`, `141.60 MB`)
  - `Godot.Jenova.Win64.Console.exe` (console launcher)
  - `Open-Editor-4.7.bat` & `Test-Game.bat`
- **Export template:** `editor_data/export_templates/4.7.stable/windows_release_x86_64.exe` (added alongside `4.6.stable`).
- **Project config (`Project/project.godot`):** `config/features` updated from `PackedStringArray("4.6")` to `PackedStringArray("4.7")`.
- **Jenova Runtime & SDK (`Project/Jenova/`):**
  - Added `Jenova.Runtime.gdextension`, `Jenova.Runtime.Win64.dll` (`v0.3.9.9 Beta` H7), `Jenova.Runtime.Win64.pdb`, and `Project/.godot/extension_list.cfg`.
  - Updated `JenovaSDK/` (`JenovaSDK.h` + `Jenova.SDK.x64.lib`) and `Templates/`.
  - Added `JenovaMSVCCompiler-Universal` (JMCB bridge) while **preserving** the local `JenovaMSVCCompiler-14.38.33130` toolchain package (standalone MSVC compiler packages are no longer hosted in the official Package Manager due to Microsoft licensing).
  - Kept `GodotSDK-4.7.0` (R2), `GodotSDK-Base`, `CarbonToolkit-1.2.2`, `SentinelVisualizer-1.2.0`, `SQLite-3.54.0`, and `NlohmannJson-3.12.0` intact.
  - Rotated `Project/.jenova/` to a clean empty cache so the first 4.7 build compiles fresh against `godotcpp_4.7.0_stable_official`.
- **Preserved 4.6 backups (nothing deleted/overwritten):**
  - `godot.windows.editor.x86_64.exe` (`4.6.stable.custom_build`) & `Open-Editor.bat`
  - `scratch/backup-4.6-before-4.7-migration/` (`project.godot`, `Open-Editor.bat`, `Jenova.Runtime.Packages.json`, `JenovaSDK/`, `Templates/`, `.jenova_4.6_backup/`)

---

## Headless Smoke Test Verification

Verified with `Godot.Jenova.Win64.Console.exe --headless --path Project --quit` (`EXIT_CODE: 0`):
- `Godot Engine Jenova Compatible v4.7.stable.jenova_core.30797b8b1 (2026-06-18 21:14:34 UTC)`
- `GDExtension Interface : godotcpp_4.7.0_stable_official (msvc-2022-v143)`
- `Jenova Runtime (0.3.9.9 Beta) Initialized Successfully.`
- `Blade Runtime 0.3.0 [alpha-release] Initialized.`
- `Jenova Package Manager / Template Manager / Editor Plugin Initialized.`
- Expected one-time warning after rotating `.jenova`: `Module Cache Cannot Be Found, Rebuild Project.`

**Next manual step:** Launch `Open-Editor-4.7.bat` and click **Rebuild Project** once so Jenova compiles `Jenova.Module.dll` against Godot 4.7.

---

## Official Releases & Reference Links

- **Godot 4.7 Stable Jenova Compatible H7 Starter Kit (Win64 MSVC)** *(used for this migration)*:
  https://github.com/Jenova-Framework/Jenova-Packages/releases/download/engine-pkgs/Godot-v4.7.Stable-Jenova-Compatible-v0.3.9.9-H7-Starter-Kit-MSVC-Win64.7z
- **Jenova Engine Packages Releases**:
  https://github.com/Jenova-Framework/Jenova-Packages/releases/tag/engine-pkgs
- **Godot Jenova Compatible 4.7 Stable Source**:
  https://github.com/TheAenema/godot-jenova/tree/godot-jnvc-4.7-stable
- **Jenova Runtime H8 Commit** *(minor GUI fixes after H7)*:
  https://github.com/Jenova-Framework/Jenova-Runtime/commit/be55285c53b87a7f19cbaa7ff3579a26533e66b4
- **Jenova Framework Documentation**:
  https://jenova-framework.github.io/docs/
  - Nested Extensions: https://jenova-framework.github.io/docs/pages/Advanced/Nested-Extensions
  - Cross Calling: https://jenova-framework.github.io/docs/pages/Basics/Node-Access/Cross-Calling/
  - Debugging: https://jenova-framework.github.io/docs/pages/Advanced/Debugging
- **Chadot Engine** *(experimental successor fork to Godot Jenova Compatible — watching for when it stabilizes back on 4.7)*:
  - Repository: https://github.com/Chadot-Engine/Chadot
  - Latest release (`4.8 R7`, includes built-in Jenova Core, DLSS 5 NR/SR, Jenova Fibers, native Nodle, ReLight, `Handicam3D`): https://github.com/Chadot-Engine/Chadot/releases/tag/chadot-4.8-r7
  - Authorized build hashes: https://chadot-engine.github.io/authorized-builds
- **This repository (`v0.0.4` snapshot):**
  - https://github.com/JJzero0/capitalist-03/releases/tag/v0.0.4
  - Previous snapshot (`v0.0.3`): https://github.com/JJzero0/capitalist-03/releases/tag/v0.0.3
