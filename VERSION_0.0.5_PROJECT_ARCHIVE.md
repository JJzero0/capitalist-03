# Capitalist 03 — Version 0.0.5 Project Archive Notes

Snapshot date: `2026-12-25`
Engine baseline: **Godot Engine Jenova Compatible 4.7 Stable** (`4.7.stable.jenova_core.30797b8b1`) + **Jenova Runtime `0.3.9.9 Beta` (Hotfix 7)** + C++17 GDExtension.

Previous archive: [VERSION_0.0.4_PROJECT_ARCHIVE.md](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/VERSION_0.0.4_PROJECT_ARCHIVE.md)
Updated architecture mindmap: [v3_Capitalist_Architecture_Mindmap.html](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/BLUE_SKY_2026_12_14/v3_Capitalist_Architecture_Mindmap.html)

---

## Summary of What Changed in v0.0.5

**Version 0.0.5** delivers a major upgrade across navigation, planetary hydrology, terrain realism, water rendering, City View foliage, and UI consistency:

1. **Unified 3D Camera & Grid Controls** across Globe, Planet Editor, Region View, and City View.
2. **City View Multi-Selection** (no-`Ctrl` toggle, additive `Shift` rectangle select, `Esc` clear, locked viewport width).
3. **Brighter Globe L2 Triangle Grid** overlay.
4. **12-Neighbor Globe Navigation Graph & 3 Route Types** (`GlobeNavGraph.h`, `.gnav` v2 disk cache).
5. **Pure-Heightmap Neighbor-Aware 3-Layer River System** (Globe → Region → City) with organic weaving Catmull-Rom splines, pinned `EdgePortals`, shoreline clipping, and crisp voxel-like `10 m` City View river cells (no floating blue tape).
6. **Unified 10 m Eroded Terrain Engine** (`RegionTerrainField.h`) with physical hydraulic erosion, stream-power gullies, thermal/talus relaxation, continuous 8-octave micro-terrain, river valley carving, and exact `1000×1000` City View data extraction (`0.000006 m` parity).
7. **Eroded Terrain & Natural Glossy Water Shader** (`eroded_terrain.gdshader`) with linear world-space normal maps, stratified cliffs, alluvial loam, flat glossy ocean & river water, domain-warped rotated fBm wavelets, Fresnel sky sheen, and coastal foam.
8. **Deterministic Primitive Tree Scattering** in City View (`MultiMeshInstance3D` cylinder trunks, cone pines, sphere broadleaf canopies) with smooth coastal taper and uniform full-tile distribution.
9. **In-Game Portrait HUD Card** (`CharacterHudCard.gd` / `.tscn`) mounted in `Session_main.tscn`.

---

## 1. Unified 3D Camera & Grid Controls

| Action | Control |
| --- | --- |
| Select / toggle multi-select | **Left-click** (no `Ctrl` needed) |
| Rectangle add/resize (City View only) | **Shift + Left-click** (grid-aligned, always additive) |
| Clear selection | **`Esc`** |
| Orbit / rotate | **Right-drag** (old Right-drag pan removed) |
| Zoom | **Middle-drag** (exponential) or **Mouse Wheel** |
| Pan | **WASD / Arrow keys** (`Shift` boosts speed) |
| Re-center | **`0`** |

Files: `OrbitCamera.gd`, `RegionTerrainPreview.gd`, `CityTerrainView.gd`, `GlobeWindow.tscn`.

---

## 2. City View Multi-Selection & Viewport Stability

- Plain **Left-click** toggles individual `10 m × 10 m` cells in the selection mask (`FORMAT_L8` texture, `filter_nearest`, sky-blue fill + perimeter border). Active cell shows a pulsing white outline and becomes the anchor.
- **`Shift + Left-click`** adds the grid-aligned rectangle between anchor and clicked cell without erasing prior disjoint selections.
- **`Esc`** clears selection via `clear_cell_selection()`.
- Clipped status/help labels (`SIZE_EXPAND_FILL`, `OVERRUN_TRIM_ELLIPSIS`, `tooltip_text`) prevent long strings from jumping the `SubViewport` size.

---

## 3. Globe L2 Grid, 12-Neighbor Nav Graph & 3 Routes

- Brighter L2 triangle grid overlay: `Color(0.80, 0.48, 0.96, 0.62)` in `GlobeWindow.gd`, `PlanetEditor.gd`, and `PlanetRendererScript.cpp`.
- New header-only C++17 **[GlobeNavGraph.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/globe/GlobeNavGraph.h)** (zero Godot dependencies):
  - Disk cache: `"GNAV"`, `kCacheVersion = 2u`, `kBakeSubdiv = 16`, `kEdgeSamples = 32` at `user://nav_cache/<body_name>_<tris>_<sea_q>_s16.gnav`.
  - Per-triangle data: 3 edge neighbors, `edge_flags`, 6-bit internal connectivity (`water_conn_bits`, `land_conn_bits`), 3-tier `water_depth_tier` (`Shallow / Shelf / Deep`), `terrain_index` (`0..255`), `land_fraction` (`0..255`), `mean_elev`, canonical `edge_notch_t[3]`, `flow_parent`, `flow_accum`, `river_tier`.
  - Active terrain cost multiplier: `1.0 + (terrain_index / 255.0) * 1.5` (`1.0× → 2.5×`).
  - **12 touching neighbors** (3 shared-edge + up to 9 corner-only via CSR vertex-to-triangle table, strict edge + internal connectivity walking prevents jumping narrow land bridges like Suez/Panama).
  - **3 routes** (`1:10` surface ratio):
    1. **Air / Straight** (yellow-white, great-circle slerp, lift `48.0`)
    2. **Water-Maximized** (cyan, `water = 1×`, `land = 10×land_mult`, lift `56.0`)
    3. **Land-Maximized** (orange, `land = 1×land_mult`, `water = 10×`, lift `64.0`)
  - Exported from `PlanetRendererScript.cpp`: `compute_globe_routes()`, `get_triangle_nav_info()`, `get_region_river_portals()`, `get_global_river_lines()`.
  - Deferred route backlog in `TODO_IDEAS.txt`: dredging costs, canals, port load/unload penalties, Route 4 ("Rational").

---

## 4. Pure-Heightmap Neighbor-Aware 3-Layer River System

No hardcoded real-world river datasets — generated purely from heightmaps for any planet.

### Global Layer (`GlobeNavGraph.h`)
- Priority-Flood outward from ocean/coastal triangles + flow accumulation (`compute_global_rivers()`).
- Canonical lowest valley notch `edge_notch_t[3]` oriented `min(v0, v1) -> max(v0, v1)` so adjacent triangles agree on the exact crossing point.
- Tiers: **Tier 1 Creek** (`flow >= 4`), **Tier 2 River** (`flow >= 18`), **Tier 3 Major River** (`flow >= 70`).

### Region Layer ([RegionRivers.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionRivers.h) + [session_main.cpp](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/UI_session_specific/session_main.cpp) + [RegionTerrainPreview.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrainPreview.gd))
- Local Priority-Flood seeded from ocean samples and **outgoing `EdgePortals`**; injects upstream flow at **incoming `EdgePortals`**.
- **Catmull-Rom spline subdivision** down to **~320 m step spacing** (even short 2-point coastal stubs).
- **4 incommensurate harmonic + warped 1D noise meandering** (`780 / 1200 / 1650 m` max amplitude × slope flatness) breaking up long diagonal stretches into natural varied S-curves.
- **Steep-shoulder endpoint taper** `sin(t·π)^0.62` pins every river strictly to neighbor `EdgePortals` and exact shoreline mouths (`h == sea_level`, zero ocean stubs/bulges).
- **`get_region_rivers_seated()`** reseats subdivided spline points onto the eroded terrain height (`+18 / +24 / +32 m` lift) so rivers stop dipping beneath ridges.
- Continuous **mitered ribbon strips** in Region View with smooth upstream-to-downstream width tapering and cerulean-aqua color harmonizing with the ocean.

### City Layer ([CityTerrainView.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/City/CityTerrainView.gd))
- **No floating "blue tape" ribbon mesh** in City View — polylines serve strictly as backend geometry to carve the 10 m terrain and rasterize the `river_tier_image` (`FORMAT_L8`).
- **Crisp voxel-like `10 m × 10 m` shader rivers** via `filter_nearest` `river_cell_tex` (merged with backend `cell_river_10m` bytes), toggled directly via `Show rivers` (`show_city_rivers`).
- **Thickened continuous widths** (matching C++ carving `half_w_m = 14 / 28 / 65 m` so even creeks never pinch/break diagonally):
  - **Creek (Tier 1):** `28 m` wide (~3 cells), carve depth `11 m`
  - **River (Tier 2):** `56 m` wide (~5–6 cells), carve depth `22 m`
  - **Major River (Tier 3):** `130 m` wide (~13 cells), carve depth `40 m`
- Per-cell helpers: `get_cell_river_tier(cx, cy)`, `get_river_tier_name(tier)`, `count_selected_river_cells()`, plus `river_tier` & `river_name` in `get_cell_sample()`.

---

## 5. Unified 10 m Eroded Terrain Engine

- New header-only C++17 **[RegionTerrainField.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrainField.h)**:
  - Represents the full **`10 m` resolution** underlying terrain field (~**10,000 cells** along the longest edge of a 100 km triangle) without eagerly allocating an 86M-triangle static mesh.
  - **Macro Base:** barycentric sample from `region.height_samples` anchored to committed `sea_level`.
  - **Physical Erosion Bake (`256×256` per region, cached by region/height/erosion/portal hash in `session_main.cpp`):**
    - Pass 0: light `3×3` land smoothing to erase faint C⁰ creases from the `32`-subdiv base triangle grid.
    - Pass 1: Priority-Flood + Stream-Power dendritic gully incision (`incise = 0.020`) + alluvial deposition.
    - Pass 2: **45,000-droplet** particle hydraulic erosion (real rills & sediment fans).
    - Pass 3: **4 thermal/talus relaxation passes** (natural scree aprons).
  - **Continuous 10 m Micro-Terrain:** deterministic 3D planet-space domain-warped, gradient-damped ridged/eroded fBm (8 octaves down to **~20 m wavelength / 10 m Nyquist**, `macro_amp_m = 28..368 m`) seamless across triangle borders.
  - **Spatial River Carving (`64×64` grid):** carves real U-shaped channels (`11 / 22 / 40 m`) + valley walls (`260 / 520 / 950 m` radius) straight into the heightfield.
- **[RegionTerrain.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrain.h):** `build_region_terrain_eroded()` outputs a `720`-div mesh + baked `512×512` linear world-space RGB normal map & RGBA8 erosion mask (`R=deposition`, `G=flow`, `B=slope`, `A=land_mask`). Fixed normal winding (`e2 × e1` pointing `+Y`).
- **[RegionCityGrid.h](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionCityGrid.h):** `build_city_tile_terrain_10m()` pulls the **exact `1000×1000` (10 km) or `500×500` (5 km) 10 m grid** (`cell_heights_m`, `cell_bump`, `cell_slope`, `cell_deposition`, `cell_flow`, `cell_river_tier`, plus full 10 m normal & erosion maps) from the cached `ErodedRegionField`, paired with a fast `200×200` render mesh.
- **[session_main.cpp](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/UI_session_specific/session_main.cpp):** exports `get_region_terrain_eroded()`, `get_region_rivers_seated()`, and `get_city_tile_10m_data()` while keeping legacy endpoints intact for graceful fallback.
- **[RegionTerrainPreview.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/Region/RegionTerrainPreview.gd):** added **Erosion** checkbox + strength SpinBox (`0.0..2.0`) and passes `erosion_strength` into City View.

---

## 6. Eroded Terrain & Natural Water Shader

- New shader: **[eroded_terrain.gdshader](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Shaders/eroded_terrain.gdshader)** (shared by Region View and City View).
  - **Critical fix:** removed `: source_color` from `normal_tex` so linear world-space normals are never gamma-decoded (~40° tilt bug fixed).
  - **Land geology:** alluvial sediment loam (`deposition`), slope-gated drainage/gully darkening (`flow` × `relief_mask` so flat plains have no dark streaks), stratified exposed cliff rock (`slope`), ridge scour highlight, damp riparian riverbanks.
  - **Natural glossy flat water (ocean + City voxel rivers):**
    - Flat `(0, 1, 0)` ocean normal completely hides underwater seabed triangles.
    - Replaced crossing 90° sine waves (egg-crate dark spots) with **domain-warped, 37°-rotated fBm wavelets + one gentle wind-swell** (non-animated, auto-scaled for Region vs City).
    - Glossy water sheen (`roughness = 0.28 / 0.22`, `specular = 0.48 / 0.55`) + **Fresnel sky reflection** + soft **coastal foam shimmer**.

---

## 7. Deterministic Primitive Tree Scattering (City View)

- Implemented in **[CityTerrainView.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/City/CityTerrainView.gd)** using 3 `MultiMeshInstance3D`s (1 draw call each, capped at `18,000` trees):
  - **Trunks:** tapered `CylinderMesh` (bark brown).
  - **Conifers / Pines:** cone `CylinderMesh` (`top_radius = 0`), favored at higher/cooler elevations.
  - **Broadleaf:** `SphereMesh`, favored in valleys, plains, and damp riparian banks.
- **Coprime pseudo-random full-tile traversal** (`stride_cells = 3 / 4 / 5`) visits the whole tile evenly so trees **never** cut off in a straight line if the cap is reached.
- **Smooth coastal fade** (`smoothstep(0.0008, 0.014, elev_ratio)` + smaller shore trees `0.62× → 1.0×`), grove clustering noise, riparian/soil boosts, strict exclusions for water/rivers/steep cliffs/alpine zones, and jitter clamped inside each validated `10 m` cell.
- UI controls: **Trees** checkbox + **Density** SpinBox (`0.0..2.0`). Exposes `last_tree_positions`, `last_pine_count`, and `last_broadleaf_count`.

---

## 8. In-Game Portrait HUD Card

- New files: `CharacterHudCard.gd` / `CharacterHudCard.tscn`, mounted in `Session_main.tscn` (`160 × 278` upper-left below `fpsdisplay`).
- Reuses `PortraitView.tscn`, loads `user://characters/` presets, displays name, sex/fertility tag, and `<` / `n/m` / `>` switcher.

---

## 9. Verification Summary

| Check | Result |
| --- | --- |
| `scratch/test_globe_nav.cpp` (MSVC `/O2 /std:c++17`) | **14/14 passed** (v2 + 12 neighbors + `2.5×` max terrain cost) |
| `scratch/test_rivers.cpp` (MSVC `/O2 /std:c++17`) | **10/10 passed** (`864/864` symmetric portals, zero cycles, coastal clip) |
| `scratch/test_eroded_terrain.cpp` (MSVC `/O2 /std:c++17`) | **20/20 passed** (`bake_ms = 70.3 ms`, `1000×1000` tile `488.7 ms`, river carved `16.43 m`, Region↔City parity `0.000006 m`, `+Y` normals) |
| `scratch/test_city_trees_and_shaders.gd` (Godot 4.7 headless) | **All passed** (shader loads, `2657` trees = `1069` cone pines + `1588` sphere broadleaf, `0` excluded, `density=0` clears, `get_cell_sample()` reads 10 m arrays) |
| `scratch/test_city_river_cells.gd` & `test_city_selection.gd` | **All passed** (`RIVER_CELL_EXIT=0`, `9/9` selection) |
| `scratch/probe_layout.gd` & `verify_char_hud_card.gd` | **All passed** (viewport locked `1100×698`, `VERIFY_EXIT=0`) |
| `--headless --check-only` (`RegionTerrainPreview.gd`, `CityTerrainView.gd`, `OrbitCamera.gd`, `GlobeWindow.gd`, `PlanetEditor.gd`) | **All exit code 0** |

---

## 10. Pending / Next Notes

- Click **Rebuild Project** once in Godot 4.7 (`Open-Editor-4.7.bat`) whenever picking up the latest `RegionTerrainField.h` & `RegionRivers.h` tweaks (wider `28/56/130 m` C++ river carving, `3×3` base smoothing, boosted eroded relief, and irregular warped river meandering).
- Optional future cleanups / next features:
  - Pass `planet_node` when opening Region View from `MAPS → REGION` so neighbor portals load there too.
  - Update stale `3.5x` comment on `GlobeNavGraph.h:79` to `2.5x`.
  - Decide gameplay wiring for `CharacterHudCard` (active character identity/cash/location, City lot stamping, riverbank fertility/flood rules).
  - Route backlog: dredging costs, canals, port transfer penalties, Route 4 ("Rational").
