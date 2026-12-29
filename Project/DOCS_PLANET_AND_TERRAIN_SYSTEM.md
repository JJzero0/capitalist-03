# CAPITALIST 03 - Planetary, Regional & City Simulation Systems

*Last Updated: December 29, 2026 (v0.0.7b)*

## Overview
This document covers the end-to-end simulation geometry and visualization architecture, from global icosphere ingestion down to 10-meter urban grid cells.

---

## 1. Directory Structure

```text
Project/
├── assets/
│   └── 0.6 atm/                        # Campaign planet assets (*.sc, surface_bump.png)
├── src/
│   ├── core/
│   │   └── ParallelFor.h                # Zero-DLL C++20 std::thread parallel helpers (Jenova-safe)
│   ├── globe/
│   │   ├── GlobeClimate.h               # Generic ~100k-yr nested-wave PlanetClimateProfile & overlays
│   │   ├── GlobeNavGraph.h              # 12-neighbor CSR nav graph, 3 routes & river skeleton (.gnav)
│   │   ├── PlanetBakeCache.h            # Shared pre-bake cache (session startup -> instant Globe)
│   │   ├── PlanetRendererScript.cpp     # Indexed icosphere mesh, O(1) picking & GPU RGBA8 climate overlay
│   │   ├── PlanetRuntime.h / .cpp       # Planetary state, L2 selection, sea-level & climate seed guards
│   │   └── SCBodyReader.h               # SpaceEngine .sc catalog parser
│   ├── Region/
│   │   ├── RegionTerrain.h              # 1000-subdivision triangle terrain mesh generator
│   │   ├── RegionCityGrid.h             # 10 km city tile coordinate frame & edge alignment
│   │   ├── RegionTableData.h            # Data structures for simulation region transfer
│   │   └── RegionTerrainPreview.gd      # 3D Region inspection viewport
│   └── City/
│       └── CityTerrainView.gd           # 10m cell urban grid view & tangent plane projection
└── UI/
    ├── Components/Maps_scenes/
    │   └── Globe_scenes/                # GlobeWindow.tscn, Globe_3D_view.tscn, OrbitCamera.gd
    ├── Shaders/
    │   └── planet_surface.gdshader      # Elevation-banded terrain & ocean shader
    └── UI_session_specific/
        ├── session_main.cpp             # Session lifecycle, automated folder scanner & property exports
        └── Session_main.tscn            # Root session control node with Inspector properties
```

---

## 2. Dynamic Planet Folder Ingestion

Planets can be loaded from anywhere inside the project (`res://assets/...`) or directly from external hard drive folders (e.g., `<PLANET_DATA_DIR>\Earth\`).

### Configuration Options
1. **Inspector Properties** (on `Session_main.tscn`):
   * `PlanetFolder`: Directory containing a `.sc` catalog and a `*bump*.png` heightmap.
   * `PlanetBodyName`: Object name inside the `.sc` file (e.g. `A2`, `Earth`).
2. **C++ Defaults** ([`session_main.cpp`](UI/UI_session_specific/session_main.cpp#L76-L77)):
   * `DefaultPlanetFolder`: `"res://assets/0.6 atm"`
   * `DefaultPlanetName`: `"A2"`
3. **Runtime GDScript Method**:
   ```gdscript
   session.call("load_planet_from_folder", "C:/path/to/planet", "BodyName")
   ```

### Universal Dual-Mode Image Loading
To support external directories without Godot `ResourceLoader` errors:
* Paths starting with `res://` or `user://` use `ResourceLoader::load()`.
* External OS filesystem paths use `Image::load()` and generate an `ImageTexture`.

---

## 3. Core Mechanics & Rules

1. **Sea Level Commitment Requirement**:
   * Sea level must be explicitly committed (`commit_sea_level()`) before any triangle can be activated as a region.
   * Prevents financial and geopolitical desynchronization from post-settlement flooding.
2. **Visual Biome Color Scheme**:
   * **Ocean**: $h \le \text{Sea Level}$ (`#1b3b5a`)
   * **Coastline (Sand)**: $\text{Sea Level} < h \le \text{Sea Level} + 0.0035$ (`#d1bc70`)
   * **Lowlands**: $\text{Sea Level} + 0.0035 < h \le 0.06$ (`#608e33` warm yellowish-green)
   * **Plains**: $0.06 < h \le 0.45$ (`#709e47`)
   * **Highlands / Peaks**: $h > 0.45$
3. **Grid Hierarchy**:
   * **Globe (L2)**: ~100 km equilateral triangles on a geodesic icosphere.
   * **Region**: 1000 divisions along the primary triangle edge (~100 m per division).
   * **City**: 10 km hex-clipped square tiles oriented to a chosen base edge.
   * **Urban Cells**: 10 m building and parcel grid on local tangent planes.

---

## 4. Camera & Navigation Controls

* **Planet Globe 3D View** ([`OrbitCamera.gd`](UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd)):
  * **Dynamic Radius-Dependent Zoom**:
    * Maximum zoom in (`min_distance`): Scaled dynamically to $R + \max(15.0, R \times 0.005)$ km so the camera hovers right above the surface for any celestial body size.
    * Maximum zoom out (`max_distance`): Scaled to $\max(100000.0, R \times 12.0)$ km with matching far clip plane.
    * Exponential adaptive wheel zoom: Step size scales smoothly with altitude above the surface.
    * Pressing `0` (number line or numpad) resets camera view and distance centered on the planet (scoped to topmost window).
  * **Drag Stickiness & Modal Dialog Safety**:
    * Double-click resets `dragging = false` and suppresses spurious click releases before opening the activation modal.
    * Instant physical button assertion: In `InputEventMouseMotion`, if left mouse button is not physically held or if window is not topmost, `dragging` is immediately forced to `false`.
    * HUD panel bounds check: Clicks over TopPanel or BottomPanel are ignored by orbit logic.
    * Dialog drag suppression: `_stop_camera_drag()` and deferred stops are invoked when confirming or cancelling activation and commit dialogs.
* **Region & City Views** ([`RegionTerrainPreview.gd`](src/Region/RegionTerrainPreview.gd) & [`CityTerrainView.gd`](src/City/CityTerrainView.gd)):
  * **Topmost Window Input Scoping**: Evaluates `get_viewport().get_embedded_subwindows()` and root viewport in z-order so WASD and arrow key panning only affect the currently active topmost window and consume input via `set_input_as_handled()`.
  * **WASD & Arrow Keys Navigation**: Smooth, ground-projected horizontal camera panning oriented to the camera's current viewing angle. Holding `Shift` boosts pan speed by $2.5\times$.
  * **Mouse Panning**: Right-click drag or Middle-click drag also smoothly pans the pivot.
  * **Re-Center on `0`**: Pressing `0` (top row `KEY_0` or numpad `KEY_KP_0`) immediately re-centralizes the camera on:
    * In Region view: Centers on the selected city tile, or on the region center $(0,0,0)$ if no tile is selected (or toggles between them).
    * In City view: Centers on the city tile's center point.

---

## 5. City View 10m Urban Cell Grid System

* **10m Parcel Resolution**:
  * City tiles ($10\text{ km} \times 10\text{ km}$ inner or $5\text{ km} \times 5\text{ km}$ edge) subdivide into $1,000 \times 1,000$ (or $500 \times 500$) individual $10\text{ m} \times 10\text{ m}$ parcels.
  * Physics raycasting against the terrain mesh resolves exact $(cx, cy)$ cell indices with analytical plane intersection fallback.
* **Pixel-Perfect Screen-Space Derivative Shader**:
  * Rendered via an unshaded spatial shader overlay on `grid_mesh` sharing the underlying terrain geometry with 0 ms CPU generation overhead.
  * Screen-space derivative anti-aliasing (`fwidth`) ensures lines remain strictly 1 screen pixel wide across all altitudes without Moire noise or shimmering.
  * **10m Minor Grid**: Thin, faint cyan line (`Color(0.35, 0.60, 0.85, 0.22)`) outlining each $10\text{ m}$ cell.
  * **100m Major Grid**: Subtle accented line (`Color(0.40, 0.70, 0.98, 0.38)`) marking $100\text{ m}$ city blocks.
  * **Distance Attenuation**: High-altitude fade smoothly attenuates 10m lines when zooming out while maintaining the faint 100m structure.
  * **Zero-Overdraw Discard**: Discards fragments on cell interiors and applies normal vertex offset to eliminate z-fighting with the underlying terrain.

---

## 6. Generic 100k-Year Climate Cycles, Session Pre-Baking & Save v2 (`v0.0.7b`)

* **Heightmap + `.sc` Only `PlanetClimateProfile`** (`Project/src/globe/GlobeClimate.h`):
  * Every planet (Earth, `A2`, tidally locked worlds, custom `.sc` imports) derives a deterministic ~100k-year asymmetric glacial sawtooth + ~41k-yr axial tilt modulation + ~21k-yr hemispheric subtropical monsoon/precession wave + 4 millennial ripple harmonics + lagged ice-volume sea-level LUT scaled by `ocean_share` and surface gravity.
  * Each New Game session supplies a **Climate Noise Seed** (with random dice button in `MainMenu`), deterministically varying the nested ripples & orbital periods per game session.
* **Planet Editor 100k-Year Workbench** (`PlanetEditor.tscn/.gd` + `ClimateCycleStrip.gd`):
  * Full Globe parity (Climate overlays, 3-tier Rivers, Season slider, click-to-inspect L2 climate/terrain & route preview) plus an interactive 100k-year sawtooth graph highlighting the green **15k Golden Window** (`-2000..13000 HE`) and live seed preview.
* **Session-Start Pre-Baking** (`PlanetBakeCache.h` + `session_main.cpp`):
  * Starting a New Game (`apply_session_config`) or loading a save (`initialize_session`) immediately pre-bakes the L2 icosphere grid, `.gnav` nav/river graph, and seeded `GlobeClimateField` into `shared_planet_bake_cache()`, so opening the Globe window reuses cached data immediately.
* **Save Format `v2 (Planetary)`** (`Persistence.h`, `SessionConfig.gd`, `load_list_box.gd`):
  * Writes `save_version: 3`, `game_save_version: 2`, `game_version: "0.0.7b"`, `climate_seed`, and orbital parameters; flags pre-v2 saves in amber (`OLD v1`) in the Load menu while supporting safe backward-compatible loading and auto-upgrade on save.

