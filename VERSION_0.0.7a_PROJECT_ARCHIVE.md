# Capitalist 03 — Version 0.0.7a Project Archive Notes

Snapshot date: `2026-12-29`
Previous archive: [VERSION_0.0.6.2_PROJECT_ARCHIVE.md](VERSION_0.0.6.2_PROJECT_ARCHIVE.md)
Latest live mindmap (`v0.0.7` timeline draft): [v0.0.7_Capitalist_Architecture_Mindmap.html](BLUE_SKY_2026_12_14/v0.0.7_Capitalist_Architecture_Mindmap.html)

## What Changed in v0.0.7a (Pure Optimization Release — Zero New Features)

No gameplay mechanics, UI controls, visual styles, save formats, or public APIs were added or altered. Every optimization preserves deterministic results and exact parity with `v0.0.6.2`.

### 1. C++ Globe Geometry, Picking, Navigation & Climate Engines
- **Zero-DLL C++20 Parallel Execution Helper** ([ParallelFor.h](Project/src/core/ParallelFor.h)):
  - Added header-only `parallel_for_range` and `parallel_for_dynamic` built purely on standard C++20 `<thread>` / `<atomic>`, joining all worker threads before returning (zero `VCOMP140.DLL` dependency — `KERNEL32.dll`-only PE imports, 100% safe for Jenova hot-reload `FreeLibrary`).
- **Icosphere Generation & O(1) Geodesic Picking** ([PlanetRuntime.h](Project/src/globe/PlanetRuntime.h), [PlanetRuntime.cpp](Project/src/globe/PlanetRuntime.cpp)):
  - Flattened `make_icosphere_grid` vertex ID buffers and bypassed `unordered_map` hash lookups for interior face vertices (~97% of grid vertices), preserving exact vertex/triangle ordering.
  - Added `find_nearest_l2_triangle()`, an O(1) icosahedron face-cone + 5×5 local `(i, j)` neighborhood search with exact brute-force parity (verified 0/1,100 mismatches across 52k and 242k triangle globes).
  - Hoisted reciprocals and removed redundant `normalize()` calls in `sample_region_candidate()`.
- **Globe Renderer, Indexed Mesh, Deduplicated Grid & GPU-Texture Climate Overlay** ([PlanetRendererScript.cpp](Project/src/globe/PlanetRendererScript.cpp)):
  - Switched the main planet sphere mesh to **indexed `PRIMITIVE_TRIANGLES`** (~122k vertices instead of ~726k on A2, duplicating only UV antimeridian seam vertices) and **deduplicated wireframe edges** (`u < v`, halving wireframe line count from 726k to 363k) using direct `ptrw()` writes.
  - Replaced per-frame 20.3 MB climate `ArrayMesh` rebuilds with a static one-time overlay mesh + ~1 MB `FORMAT_RGBA8` `ImageTexture` updated in-place via `tex->update(img)` and `texelFetch` unshaded shader.
  - Added `FastBumpSampler` (direct raw `PackedByteArray` pointer lookups for L8/LA8/RGB8/RGBA8 images) for thread-safe parallel nav baking and fast `build_region_candidate()` sampling.
  - Exported `pick_triangle_from_ray`, `get_lifted_triangle_mesh_verts` (returning `Dictionary`), and `get_lifted_triangle_wire_verts` (returning `Dictionary`) to eliminate 25 MB `surface_get_arrays(0)` copies from GDScript.
- **Navigation Graph Bake & A* Routing** ([GlobeNavGraph.h](Project/src/globe/GlobeNavGraph.h)):
  - Replaced `unordered_map` edge-matching in `bake()` with zero-allocation CSR adjacency, precomputed `unit_verts`, barycentric weights, and `edge_dist_km`, and parallelized triangle sampling via `ParallelFor.h` (with `allow_parallel` guard).
  - Added reusable A* heap (`pq_buf`), generation-stamped heuristic cache (`h_cache`/`h_gen`), lazy parallel `CornerCache` (eliminating per-pop vertex-ring walks and corner `acos` calls), and uniform-pure triangle state collapse (`tri_best_g`/`tri_closed_gen`) while preserving exact `entry_edge` reconstruction and `min_depth_tier`.
- **Climate Engine** ([GlobeClimate.h](Project/src/globe/GlobeClimate.h)):
  - Precomputed static trigonometric/power terms on `ClimateCell` during parallel `bake()` (with flat vector BFS replacing `std::queue`).
  - Added `PreparedEval`, `evaluate_cell_prepared()`, `overlay_color_prepared()`, and parallel `fill_overlay_rgba8()`.

### 2. C++ Terrain Erosion, City 10m Grid, Session Bridge & Persistence
- **Eroded Terrain, Region Mesh, City 10m Tile & Rivers** ([RegionTerrainField.h](Project/src/Region/RegionTerrainField.h), [RegionTerrain.h](Project/src/Region/RegionTerrain.h), [RegionCityGrid.h](Project/src/Region/RegionCityGrid.h), [RegionRivers.h](Project/src/Region/RegionRivers.h)):
  - Added dedicated gradient-free `vnoise3d`, precomputed axis hash terms and barycentric coefficients, precomputed river-grid constants with squared-distance early rejection, removed duplicate `sample_base_bump_xy` evaluation, and pre-reserved Priority-Flood queues.
  - Parallelized 256×256 field init, deterministic 2-pass `build_region_terrain_eroded` vertex sampling & 512×512 normal/erosion baking, and both 1000×1000 passes in `build_city_tile_terrain_10m` via `ParallelFor.h`.
- **Session Bridge** ([session_main.cpp](Project/UI/UI_session_specific/session_main.cpp)):
  - Cached generated rivers inside `ErodedFieldCacheEntry` (avoiding duplicate `build_region_rivers()` calls), added `body_name` and `sea_level` to cache keys, bounded cache size (8 entries), and cleared cache on planet/session switches.
  - Precomputed exact elevation `colors` (parallelized via `ParallelFor.h` + `ptrw()`) and city grid `uvs` in C++, switched all `Packed*Array` population loops to `ptrw()`/`memcpy`, and removed dead unused `erosion_attrs`, `columns`, and leaking `table_windows` allocations.
- **Persistence, SafeJson, Calendar & SpaceEngine Reader** ([SafeJson.h](Project/src/simulation/SafeJson.h), [Persistence.h](Project/src/simulation/Persistence.h), [Calendar.h](Project/src/simulation/Calendar.h), [SCBodyReader.h](Project/src/globe/SCBodyReader.h)):
  - Switched `SafeJson` double serialization to C++20 `std::to_chars` (Ryu), chunked unescaped string scanning/appending, and increased initial string reserve.
  - Pre-reserved JSON arrays/objects and hash maps in `Persistence.h`, replaced `ostringstream << rdbuf()` file reads with single-buffer `seekg`/`read` in `Persistence.h` and `SCBodyReader.h`, and avoided line value-copies in `sc_extract_body_block`.
  - Replaced `O(days)` loop in `CalendarDate::advance_days` with O(1) arithmetic and collapsed 3× civil-date unpacking in `format_date_holocene` to a single unpack.

### 3. GDScript Viewers, Picking, Portraits & UI Loops
- **Globe Picking & Highlights** ([OrbitCamera.gd](Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd)): Routed clicks through C++ O(1) `pick_triangle_from_ray` and highlights through `get_lifted_triangle_mesh_verts`/`get_lifted_triangle_wire_verts`, updated fallback paths for indexed meshes, and skipped `is_topmost_window()` on idle mouse motion.
- **Region & City Terrain Viewers** ([RegionTerrainPreview.gd](Project/src/Region/RegionTerrainPreview.gd), [CityTerrainView.gd](Project/src/City/CityTerrainView.gd)):
  - Consumed C++-precomputed vertex `colors` and `uvs` directly (eliminating 210k-vertex GDScript loops).
  - Reused persistent `ImmediateMesh` and `StandardMaterial3D` instances for hover/selection outlines and deferred `is_topmost_window()` checks until movement keys are actually pressed.
  - Cached `river_mask_bytes` for O(1) river tier lookups, skipped hidden fallback river ribbon mesh builds when the terrain shader is active, maintained incremental `committed_bytes`/`committed_cell_count` (eliminating 1 MB image scans on every cell click), and optimized `rebuild_trees()` (hoisted constants, early rejection before noise/lerp, inlined hash arithmetic, direct Y-rotation basis).
- **UI & Portrait Subsystems**:
  - [LineEditFormulaParser.gd](Project/UI/LineEditFormulaParser.gd): Removed `O(N * depth)` deferred subtree recursion on every `SceneTree.node_added`.
  - [CapitalRangeSlider.gd](Project/UI/Components/Portrait/CapitalRangeSlider.gd): Precomputed 101-entry population weight and prefix-sum tables for O(1) tier odds and O(log N) weighted sampling.
  - [PortraitView.gd](Project/UI/Components/Portrait/PortraitView.gd) & [PortraitCatalog.gd](Project/UI/Components/Portrait/PortraitCatalog.gd): Added bounded static LRU texture cache (48 entries), same-SVG skip, and cached field max lookups.
  - [Table.gd](Project/UI/Components/Table.gd), [Generic_resize_draggable_window_script.gd](Project/UI/Components/Generic_resize_draggable_window_script.gd), [clock.gd](Project/UI/Components/clock.gd), [fpsdisplay.gd](Project/UI/fpsdisplay.gd): Disabled `_process` while idle/paused, eliminated double render on table category switch and deep row copies, and replaced `O(N)` `pop_front()` in FPS display with O(1) amortized ring trimming.

### 4. Shaders & Version Label
- [eroded_terrain.gdshader](Project/UI/Shaders/eroded_terrain.gdshader): Replaced 3× finite-difference water wave evaluations (48 hashes/px) with single-pass analytic-derivative `water_wave_height_grad()` (16 hashes/px) and eliminated duplicate `VIEW_MATRIX` normal transformation.
- [planet_surface.gdshader](Project/UI/Shaders/planet_surface.gdshader): Computed `land_mask` first to guard unused ocean/land color ramps and replaced constant divisions with reciprocal multiplies.
- [UniversalEdgePostProcess.gdshader](Project/UI/Shaders/UniversalEdgePostProcess.gdshader): Hoisted Gaussian denominator and trig direction vectors outside inner glow loop and used squared-distance rejection before `sqrt` + texture fetch.
- [MainMenu.tscn](Project/UI/Menus/MainMenu.tscn): Updated `VersionLabel` to **`Version 0.0.7a`**.

## Benchmark Summary (v0.0.6.2 Baseline → v0.0.7a)

Measured on AMD Ryzen 9 7940HS (MSVC `/O2 /MT /std:c++20`, `KERNEL32.dll`-only) and Godot 4.7 Jenova headless:

| Workload | v0.0.6.2 Baseline | v0.0.7a Optimized | Speedup | Parity Check |
|---|---:|---:|---:|---|
| Icosphere grid (`freq=51`, 52k tris) | 3.69 ms | 0.66 ms | **5.6×** | Exact vertex/tri count |
| Icosphere grid (`freq=110`, 242k tris) | 18.23 ms | 2.29 ms | **8.0×** | Manifold `363,000 == 363,000` |
| Globe picking (100 clicks on 242k tris) | 475.27 ms (`4.75 ms/click`) | 0.086 ms (`0.0009 ms/click`) | **5,526×** | `sum=12261529`, `0/1000` mismatches |
| NavGraph `bake()` (52k tris) | 740.08 ms | 77.60 ms | **9.5×** | Exact route parity |
| NavGraph A* (12 global routes) | 300.93 ms | 115.61 ms | **2.6×** | Exact `sum_km=177851.6` |
| Climate `bake()` (52k tris) | 98.58 ms | 7.26 ms | **13.6×** | Exact `checksum=395881.0773` |
| Climate overlay (4 modes × 52k tris) | 23.74 ms (CPU) + 20.3 MB mesh | 2.27 ms (`fill_overlay_rgba8`) | **10.5×** | `mismatch=0` (all 52,020 tris) |
| Region eroded mesh (`720/512`, 210k verts) | 191.07 ms | 30.47 ms | **6.3×** | Exact `y_sum=7139827.23` |
| Region eroded mesh (`300/256`, unit test) | 48.8 ms | 8.6 ms | **5.7×** | 20/20 passed, bit-identical |
| City 10m tile (`1000×1000` cells) | 408.67 ms | 50.03 ms | **8.2×** | `Region<->City` parity `0.000006 m` |
| Persistence (5k ents, 10 regs) | ser 8.74 ms / deser 14.92 ms | ser 3.96 ms / deser 6.91 ms | **2.2× / 2.2×** | `ok=1`, smaller JSON (528 KB) |
| `CapitalRangeSlider` (100 drag frames) | 17.71 ms | 0.42 ms | **42.2×** | Exact `sum=4010.01` |
| `CityTerrainView` tree scatter (10 km) | 415.91 ms | 223.68 ms | **1.86×** | Exact `trees=11935` |
| `CityTerrainView` cell selection (50 clicks) | 38.10 ms | 2.91 ms | **13.1×** | `incremental==brute` (`69==69`) |
| `PortraitView` SVG redraws (10 calls) | Full SVG re-raster | 0.02 ms (cached) | **>100×** | Cache hit on same & preset switches |

## Verification
- **MSVC `/O2 /MT /openmp /std:c++20`**:
  - Linked full GDExtension test DLL (`PlanetRendererScript.cpp` + `session_main.cpp` + `PlanetRuntime.cpp` + `Simulation.cpp` + `Bank.cpp` + `libGodot.x64.lib` + `Jenova.SDK.x64.lib`): verified `dumpbin /dependents` = **`KERNEL32.dll` only** (zero `VCOMP140.DLL`) and `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR)` succeeded (`err=0`).
  - `Project/scratch/test_eroded_terrain.cpp`: **20 passed, 0 failed** (including bit-identical parallel determinism check).
- **Godot 4.7 Jenova headless**:
  - `--check-only` on all 12 GDScript files: **12/12 `EXIT=0`**.
  - `res://scratch/test_city_trees_and_shaders.gd`: **ALL CITY TREE & 10M CHECKS PASSED** (`EXIT=0`).
  - All 3 modified `.gdshader` files loaded cleanly (`valid=true`).
- **Rebuild note**: Open Godot 4.7 via `Open-Editor-4.7.bat` and click **Rebuild Project** once so Jenova recompiles `Jenova.Module.dll` with the `0.0.7a` C++ changes.
