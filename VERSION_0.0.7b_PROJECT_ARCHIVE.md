# Capitalist 03 — Version 0.0.7b Project Archive Notes

Snapshot date: `2026-12-29`
Previous archive: [VERSION_0.0.7a_PROJECT_ARCHIVE.md](VERSION_0.0.7a_PROJECT_ARCHIVE.md) (pure optimization baseline)
Live architecture mindmap (`v0.0.7b`): [v0.0.7b_Capitalist_Architecture_Mindmap.html](BLUE_SKY_2026_12_14/v0.0.7b_Capitalist_Architecture_Mindmap.html) · https://jjzero0.github.io/capitalist-03/

## Overview

`v0.0.7b` builds directly on top of the `v0.0.7a` C++20/GDScript/shader optimization pass and delivers the **Planetary Climate, 100k-Year Orbital Cycle, Planet Editor Parity, Session Pre-Baking, and Save File v2 (Planetary)** milestone — derived strictly from **heightmap + SpaceEngine `.sc` files** (zero hardcoded Earth history tables).

---

## What Changed in v0.0.7b (including v0.0.7a Foundation)

### 1. Generic Nested-Wave `PlanetClimateProfile` ([GlobeClimate.h](Project/src/globe/GlobeClimate.h))
- Replaced the hardcoded Earth paleoclimate keyframe table and Africa-specific Sahara Gaussian box with a deterministic, planet-agnostic **nested-wave orbital climate model** derived solely from `.sc` astronomy + heightmap statistics:
  - **Master ~100k-yr Asymmetric Glacial Sawtooth** (`94–106 kyr` seeded): slow glacial descent (`0–72%`) → rapid deglaciation thaw (`72–83.5%`) → warm interglacial Golden Window (`83.5–95%`) → next cooling cycle. Playable `-2000..13000 HE` anchors cleanly across the late thaw & interglacial plateau (`12025 HE` datum at `0.0°C` / `0.0 m`).
  - **~41k-yr Obliquity (Tilt) Wave**: modulates effective axial tilt (`obliquity_delta_deg`) inside `PreparedEval`, sharpening/softening seasonal extremes and updating the `Swing` overlay dynamically across eras.
  - **~21k-yr Precession / Hemispheric Monsoon Wave**: replaces Africa-only coordinates with planet-agnostic `subtropical_belt_w` (`12°–30°` latitude in both hemispheres, damped by terrain monsoon barriers) so Northern or Southern subtropical deserts naturally bloom during warm precession peaks on *any* planet.
  - **Millennial Climate Ripples**: 4 incommensurate seeded harmonics creating unique droughts, warm optima, and cool oscillations per planet & session seed.
  - **Lagged Ice Volume → Sea Level LUT**: 800-step periodic thermal-lag integrator (`~2 kyr` lag) scaled physically by heightmap `ocean_share` (`water_scale`) and surface gravity (`elev_span_m`). Dry worlds like `A2` (`~8%` ocean) swing sea level only a few meters while ocean worlds like Earth swing ~`75–110 m`.
  - **Separate `external_forcing_c` Channel**: defaults to `0.0` (pure natural orbital cycle), ready for future in-game industrial/CO₂ forcing.
- Per-triangle climate overlays (`Temp`, `Moisture`, `Biome`, `Swing`) render via static overlay mesh + ~1 MB `FORMAT_RGBA8` `ImageTexture` (`texelFetch`), updated in parallel via [ParallelFor.h](Project/src/core/ParallelFor.h).
- Selected-triangle climate readouts (`get_triangle_climate_info_impl`) use `prepare_eval()` so HUD telemetry matches live overlays 1-for-1 on every planet and era.

### 2. Planet Editor — Full Globe Parity + 100k-Year Golden-Window Strip
- **[ClimateCycleStrip.gd](Project/UI/Components/Maps_scenes/Globe_scenes/ClimateCycleStrip.gd)** (new): Interactive custom-drawn 100k-year orbital sawtooth graph pulled live from C++ (`get_climate_cycle_curve`), showing the amber nested-wave ΔT curve, dashed pure sawtooth baseline, cyan lagged sea-level curve, red datum pin, and **green shaded `15k GOLDEN WINDOW` band** with click/drag scrubbing synced 2-way with the 100k-year `HSlider`.
- **[PlanetEditor.tscn](Project/UI/Menus/PlanetEditor.tscn)** & **[PlanetEditor.gd](Project/UI/Menus/PlanetEditor.gd)**:
  - Full feature parity with in-game Globe view: Climate mode buttons (`Off / Temp / Moisture / Biome / Swing`), 3-tier `Rivers: ON/OFF`, Season Day slider, 100k-year orbital cycle graph & slider (`Golden` & `Datum` quick-jump buttons), Climate Noise Seed preview input + vector dice button, Climate Legend, and click-to-inspect L2 triangle terrain/climate + Air/Water/Land route preview (with region activation kept disabled in the editor).
- **[OrbitCamera.gd](Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd)**: Added viewport bounds check + `EditorTopHUD` / `EditorBottomHUD` / `ClimatePanel` GUI guards so sidebar and HUD interactions never trigger globe picking or orbit dragging.

### 3. New Game Climate Noise Seed + Pre-Baking at Session Startup
- **[MainMenu.tscn](Project/UI/Menus/MainMenu.tscn)** & **[MainMenu.gd](Project/UI/Menus/MainMenu.gd)**: Added **Climate Noise Seed** field + crisp vector **dice button** in the New Game *World & Date* tab (rolls a fresh 9-digit seed each session; accepts numeric or text seeds). Bumped `VersionLabel` to **`Version 0.0.7b`**.
- **[PlanetBakeCache.h](Project/src/globe/PlanetBakeCache.h)** (new), **[PlanetRuntime.h](Project/src/globe/PlanetRuntime.h)**, **[PlanetRuntime.cpp](Project/src/globe/PlanetRuntime.cpp)**: Pure-C++ shared singleton (`shared_planet_bake_cache()`, zero global Godot types) storing the baked `NavGraph` and `GlobeClimateField`.
- **[session_main.cpp](Project/UI/UI_session_specific/session_main.cpp)**, **[PlanetRendererScript.cpp](Project/src/globe/PlanetRendererScript.cpp)**, **[background.gd](Project/UI/background.gd)**:
  - `apply_session_config(...)` (New Game) and `initialize_session(...)` (Load Save) immediately pre-bake the planet's L2 icosphere grid, `.gnav` navigation/river graph, and seeded `GlobeClimateField` at session startup.
  - Opening `GlobeWindow` reuses the pre-baked cache directly (`commit_sea_level` skips invalidation when sea level is unchanged), eliminating redundant baking when opening the Globe.

### 4. In-Game Save Version `v2 (Planetary)` & Outdated Save Flagging
- **[Persistence.h](Project/src/simulation/Persistence.h)** & **[SimulationTypes.h](Project/src/simulation/SimulationTypes.h)**:
  - Writes `"save_version": 3`, `"game_save_version": 2`, `"game_save_label": "v2 (Planetary)"`, `"game_version": "0.0.7b"`, and persists `climate_seed` + full orbital astronomy (`orbital_period_days`, `orbital_eccentricity`, `is_tidally_locked`).
  - Older saves without `game_save_version` are identified as **`v1`**, load safely with default `climate_seed = 0`, and auto-upgrade to **`v2`** when saved.
- **[SessionConfig.gd](Project/src/ui/SessionConfig.gd)** & **[load_list_box.gd](Project/UI/Menus/load_list_box.gd)**:
  - Inspects save file headers and flags older saves in amber (`⚠ save_001   [OLD v1 · Earth]`) with tooltip + deferred bottom status banner, while current saves display `[v2 · Earth · Seed ...]`.

### 5. Bug Fixes & Hygiene Carried into v0.0.7b
- **Jenova 0.3.9.9 32-bit `int` Return ABI Fix** ([OrbitCamera.gd](Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd), [GlobeWindow.gd](Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd), [PlanetRendererScript.cpp](Project/src/globe/PlanetRendererScript.cpp), [session_main.cpp](Project/UI/UI_session_specific/session_main.cpp)):
  - Switched all Jenova-exported `int`-returning C++ methods to exact IEEE-754 `double` (avoiding corrupted upper 32 bits from Jenova's 32-bit `int` return thunk) and added `_decode_jenova_int32()` + active-region guard in GDScript so double-clicking an already-active Globe triangle opens Region View instead of re-prompting activation.
- **Zero-DLL Parallelism (`KERNEL32.dll`-only)** ([ParallelFor.h](Project/src/core/ParallelFor.h)): Removed all `#pragma omp` / `VCOMP140.DLL` dependencies so Jenova hot-reloads cleanly in Godot 4.7.
- **Warning & Console Cleanup**: Fixed `CONFUSABLE_LOCAL_DECLARATION` on `elev_ratio` in [CityTerrainView.gd](Project/src/City/CityTerrainView.gd), removed `[HUD GRID INFO]` console spam in [GlobeWindow.gd](Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd), and switched `SaveVersionBanner` attachment to `call_deferred` in [load_list_box.gd](Project/UI/Menus/load_list_box.gd).

---

## Verification
- **MSVC 14.38 (`/O2 /MT /std:c++20`)**: `PlanetRuntime.cpp`, `PlanetRendererScript.cpp`, `session_main.cpp`, `Simulation.cpp` compiled with `EXIT=0`, zero warnings, zero `#pragma omp`.
- **C++ Verification Tests**:
  - `PlanetClimateProfile` verified on **Earth**, **A2 (Dry High-Tilt)**, and **Kepler-X (Tidally Locked)** across `-10000..13000 HE`.
  - Save v2 & climate seed round-trip + legacy v1 load test: **ALL CHECKS PASSED (`fails=0`)**.
- **Godot 4.7 Jenova Headless**:
  - `--check-only` on all modified/new GDScript files (`SessionConfig.gd`, `MainMenu.gd`, `background.gd`, `load_list_box.gd`, `OrbitCamera.gd`, `GlobeWindow.gd`, `ClimateCycleStrip.gd`, `PlanetEditor.gd`, `CityTerrainView.gd`): **0 errors, 0 warnings**.
  - Headless E2E tests verified double-click active triangle → `open_region_view(idx)` and Load-menu `OLD v1` flagging on all 6 existing saves + clean `v2` recognition.
- **Rebuild note**: Click **Rebuild Project** once in Godot 4.7 (`Open-Editor-4.7.bat`) to compile `Jenova.Module.dll` with the `0.0.7b` C++ changes.
