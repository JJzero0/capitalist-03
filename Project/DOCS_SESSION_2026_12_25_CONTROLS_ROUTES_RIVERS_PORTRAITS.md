# CAPITALIST 03 — Session Documentation (2026-12-24 / 2026-12-25)

Focused UX, navigation, river-generation, and portrait-HUD updates built on Godot 4.7 Stable (Jenova Compatible) + C++17 GDExtension.

---

## 1. Unified 3D Camera & Grid Controls

All 3D views now share the same mouse/keyboard layout:

| Action | Control |
| --- | --- |
| Select / toggle multi-select | **Left-click** (no `Ctrl` needed) |
| Rectangle add/resize (City View only) | **Shift + Left-click** (grid-aligned, always additive) |
| Clear selection | **`Esc`** |
| Orbit / rotate | **Right-drag** (old Right-drag pan removed) |
| Zoom | **Middle-drag** (exponential) or **Mouse Wheel** |
| Pan | **WASD / Arrow keys** |

**Files updated:**
- [OrbitCamera.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd) — Shared by Globe & Planet Editor; Right-drag orbits, Middle-drag zooms altitude exponentially, Left-click toggles immediately; old drag-threshold vars removed.
- [RegionTerrainPreview.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrainPreview.gd) — Right-drag orbits, Middle-drag zooms (`1000..1000000`), `dragging` reset on `focus_exited`, Left-click selects (double-click opens City View).
- [CityTerrainView.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/City/CityTerrainView.gd) — Right-drag orbits, Middle-drag zooms (`100..80000`), `dragging` reset on `focus_exited`.
- [GlobeWindow.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn) — Updated `HintLabel`.

---

## 2. City View Multi-Selection & Viewport Stability

- **States:** Plain Left-click adds/toggles a `10m × 10m` cell in the selection mask (`selection_mesh`, `FORMAT_L8` texture with `filter_nearest`, translucent sky-blue fill + perimeter border only) and marks the latest cell as active (`selected_cell_mesh`, pulsing white outline) and anchor.
- **Additive rectangle selection:** `Shift + Left-click` computes the grid-aligned rectangle between the anchor and clicked cell while preserving previously committed cells (so you can select multiple disjoint rectangles).
- **Clear:** `Esc` calls `clear_cell_selection()`.
- **Viewport jump fix:** Long selection status strings no longer resize the 3D SubViewport (`size_flags_horizontal = SIZE_EXPAND_FILL`, `clip_text = true`, `OVERRUN_TRIM_ELLIPSIS`, `tooltip_text` on `status` and `help`).

---

## 3. Brighter Globe L2 Triangle Grid

- Grid overlay color updated from `Color(0.55, 0.20, 0.70, 0.28)` to `Color(0.80, 0.48, 0.96, 0.62)` in:
  - [GlobeWindow.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd)
  - [PlanetEditor.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Menus/PlanetEditor.gd)
  - [PlanetRendererScript.cpp](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/globe/PlanetRendererScript.cpp)
- In GDScript, `set_grid_visible(...)` is called before overriding `mat.albedo_color` so it applies immediately even without a C++ rebuild.

---

## 4. Globe Multi-Selection, 12-Neighbor Nav Graph & 3 Routes

### Header-only C++17 Navigation Graph
- New file: [GlobeNavGraph.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/globe/GlobeNavGraph.h) (zero Godot dependencies).
- **Binary disk cache:** `"GNAV"`, `kCacheVersion = 2u`, `kBakeSubdiv = 16` (`153` samples/tri), `kEdgeSamples = 32`, stored at `user://nav_cache/<body_name>_<tris>_<sea_q>_s16.gnav`.
- **Per-triangle `NavTriangle` data:**
  - `neighbors[3]` + `neighbor_edge[3]`
  - `edge_flags` (bits `0..2` water, `3..5` land)
  - 6-bit internal connectivity (`water_conn_bits`, `land_conn_bits` for edge pairs `AB`, `BC`, `CA` — even tiny strips allow passage)
  - 3-tier widest-path `water_depth_tier[3]` (`0 = N/A`, `1 = Shallow`, `2 = Shelf`, `3 = Deep`) — honest 3-tier limit for an 8-bit bump map
  - `terrain_index` (`0..255`, from land-only slope jumps) & `land_fraction` (`0..255`)
  - v2 river fields: `mean_elev`, canonical `edge_notch_t[3]` (oriented `min(v0,v1) -> max(v0,v1)`), `flow_parent`, `flow_accum`, `river_tier`
- **Terrain multiplier:** `land_cost_multiplier() = 1.0 + (terrain_index / 255.0) * 1.5` (`1.0× → 2.5×`).
  - *Minor note:* the struct comment on line 79 of `GlobeNavGraph.h` still mentions `3.5x` from an earlier tuning pass; the active formula on line 113 is `1.0× → 2.5×`.
- **12 touching neighbors (strict triangle-by-triangle, no shortcuts):**
  - 3 shared-edge + up to 9 corner-only vertex-sharing neighbors built in memory via a CSR vertex-to-triangle table.
  - Corner steps walk the cyclic vertex ring CW/CCW and require full edge + 6-bit internal connectivity across intermediate triangles (prevents jumping Suez/Panama or narrow land bridges) and average `land_cost_multiplier()` across the traversed triangles.
- **3 route types** (`1:10` surface ratio, no transfer penalty yet):
  1. **Air / Straight** (yellow-white, great-circle slerp, lift `48.0`)
  2. **Water-Maximized** (cyan, `water = 1×dist`, `land = 10×land_mult×dist`, lift `56.0`)
  3. **Land-Maximized** (orange, `land = 1×land_mult×dist`, `water = 10×dist`, lift `64.0`)

### Exports & UI Wiring
- [PlanetRendererScript.cpp](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/globe/PlanetRendererScript.cpp):
  - Exports `compute_globe_routes(PackedInt32Array)`, `get_triangle_nav_info(int)`, `get_region_river_portals(int, int)`, and `get_global_river_lines(int)`.
  - Invalidates nav graph on `load_planet_from_folder` and `commit_sea_level`.
  - Fixed Godot 4.7 `C2593` ambiguous `operator +` by wrapping string literals in `String(...)`.
- [OrbitCamera.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd): ordered multi-select (`visual_selected_triangle_ids` + `active_triangle_id`, white active vs grey history), `Esc` clears, renders the 3 route lines (Air-only fallback if C++ method missing).
- [GlobeWindow.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd) & [GlobeWindow.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn): added clipped `RouteSummaryLabel`, clipped `SelectedRegionLabel`, `Rivers: OFF/ON` toggle (`ToggleRiversButton`), nav info suffix (`Land %`, `Terrain`, `Sea` depth tier), and passes `planet_node` into opened `RegionTerrainPreview`.

### Deferred Route Backlog
Logged in [TODO_IDEAS.txt](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/TODO_IDEAS.txt): dredging costs per depth tier, canals (`{ edge_pair, width_m, depth_tier, length_km }`), port transfer load/unload penalties, and Route 4 ("Rational" cargo vs passenger).

---

## 5. Pure-Heightmap Neighbor-Aware River System (Globe → Region → City)

No real-world river datasets are used — everything is generated from the heightmap so it works on any planet.

### Global Layer (`GlobeNavGraph.h`)
- Priority-Flood + flow accumulation (`compute_global_rivers()`) across L2 triangles with canonical valley notches `edge_notch_t[3]`.
- `flow_to_river_tier()`:
  - **Tier 1 — Creek / Stream:** `flow >= 4`
  - **Tier 2 — River:** `flow >= 18`
  - **Tier 3 — Major River:** `flow >= 70`

### Region Layer ([RegionRivers.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionRivers.h) + [session_main.cpp](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/UI_session_specific/session_main.cpp))
- Header-only C++17 `build_region_rivers()`.
- Seeds local Priority-Flood from ocean samples and **outgoing `EdgePortals`**, injects upstream flow at **incoming `EdgePortals`**, and spawns local tributary creeks.
- Applies gentle deterministic slope-aware meandering (`amp_m`: `280 / 520 / 900 m` × `flatness`), tapered to `0` at endpoints via `sin(t * pi)` so border portals stay pinned.
- **Shoreline clip fix (pending Jenova Rebuild):** river mouths linearly interpolate onto exact `h == sea_level` instead of extending into the ocean.
- Exported from `session_main.cpp` as `get_region_rivers(int region_index, double height_range_m, Array raw_portals)`.
- [RegionTerrainPreview.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrainPreview.gd) adds `planet_node`, `Show rivers` checkbox, renders zoomed-out visibility ribbons (`160 / 380 / 750 m`), and passes `planet_node` into opened `CityTerrainView`.
  - *Note:* opening Region View via `MAPS → REGION` table instead of the Globe leaves `planet_node = null` (runs with `portals = []` and still drains to ocean/lowest border).

### City Layer ([CityTerrainView.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/City/CityTerrainView.gd))
- Liang–Barsky clips Region river polylines into `[0, tile_size_m]²`, subdividing every `120 m` to hug local terrain.
- **Realistic City widths** (both ribbon and cell mask):
  - **Creek (Tier 1):** `10 m` wide (`+0.8 m` lift)
  - **River (Tier 2):** `30 m` wide (`+1.0 m` lift)
  - **Major River (Tier 3):** `90 m` wide (`+1.2 m` lift)
- **Per-cell river data:** `river_tier_image` (`FORMAT_L8`) + `river_byte_indices`, rasterized via `_rasterize_river_capsule()` (non-downgrading `max` tier).
- Helpers exposed: `get_cell_river_tier(cx, cy)`, `get_river_tier_name(tier)`, `count_selected_river_cells()`, and `river_tier` / `river_name` fields in `get_cell_sample()`, shown live in the status bar.

---

## 6. In-Game Portrait HUD Card

- New files:
  - [CharacterHudCard.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/CharacterHudCard.gd)
  - [CharacterHudCard.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/CharacterHudCard.tscn)
- Mounted in [Session_main.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/UI_session_specific/Session_main.tscn) (`160 × 278` upper-left at `(24, 36)`–`(184, 314)` below `fpsdisplay`).
- Reuses `PortraitView.tscn` (`140 × 180`), loads `user://characters/` presets (`CharacterPresetStore.gd`), displays name, `M/F · Fert` (`Sterile` / `Post-Op`), and `<` / `n/m` / `>` switcher. Exposes `set_character(preset)` and `refresh_presets()`.
- **Open design decision:** currently a static preset viewer — deciding how to make it "gameplayable" (e.g., wiring active character identity/cash/location and stamping face/name onto claimed `10m` City lots & ground-cell history, plus riverbank fertility/flood rules).

---

## 7. Verification Summary

- `scratch/test_globe_nav.cpp` (MSVC `/O2 /std:c++17`): **14/14 passed** (v2 + 12 neighbors + `2.5×` max terrain cost).
- `scratch/test_rivers.cpp` (MSVC `/O2 /std:c++17`): **10/10 passed** (`864/864` symmetric neighbor EdgePortals `t + t_nb == 1.0`, zero cycles, regional tier widening, coastal `no_ocean_stub` check).
- `scratch/test_city_river_cells.gd`: **all passed** (`RIVER_CELL_EXIT=0`).
- `scratch/test_city_selection.gd`: **9/9 passed** (no-Ctrl default multi-select + additive Shift-rect + `Esc` clear).
- `scratch/probe_layout.gd`: viewport locked at `1100×698` before/after long status text.
- `scratch/verify_char_hud_card.gd`: `VERIFY_EXIT=0` (loaded 2 presets, rendered `557 × 716` SVG texture).
- `--headless --check-only` passed on `RegionTerrainPreview.gd`, `CityTerrainView.gd`, `OrbitCamera.gd`, `GlobeWindow.gd`, and `PlanetEditor.gd`.

---

## 8. Pending Immediate Actions

1. Click **Rebuild Project** once in Godot 4.7 (`Open-Editor-4.7.bat`) to compile the `RegionRivers.h` shoreline-clip fix (no `.gnav` re-bake needed).
2. Visually confirm rivers end cleanly at the beach in **Region View** and **City View**, check `10 / 30 / 90 m` City widths + river cell status tags, and confirm `CharacterHudCard` placement.
3. Choose the next step for making **Portraits** gameplayable (City lot stamping + riverbank traits vs player HUD status/contextual entity swap).
4. Optional small cleanup: update the stale `3.5x` comment on `GlobeNavGraph.h:79` to `2.5x`, and pass `planet_node` when opening Region View from `MAPS → REGION`.
