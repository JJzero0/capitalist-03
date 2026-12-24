# Capitalist 03 - Version 0.0.2 Project Archive Notes

Snapshot date: 2026-10-25

Workspace root at time of snapshot:

`<repo-root>`

Archive target:

`<local-archives>\capitalist-03-v0.0.2-20261025`

Git state at time of inspection:

- Current branch: `master`
- Current HEAD: `c69e5aa Add project files.`
- Version 0.0.2 represents the milestone following v0.0.1 (2026-08-30), capturing the complete implementation and consolidation of the multi-tier planetary simulation geometry pipeline (Globe L2 Geodesic $\rightarrow$ 1000-subdivision Region Terrain $\rightarrow$ 10 km City Tiles $\rightarrow$ 10-meter Urban Parcel Grid), dynamic SpaceEngine planet ingestion, sea level commitment rules, camera & topmost window isolation, and high-performance SoA/SIMD/CUDA macroeconomic kernels.
- The filesystem archive intentionally excludes `.git`, `.tmp.driveupload`, `editor_data/cache`, and `.vs` build caches because they are VCS internals and transient editor/compiler intermediate files.

---

## 1. One Paragraph AI Summary

`capitalist-03` Version 0.0.2 establishes the unified, multi-tier planetary, regional, and urban visual simulation pipeline integrated with Godot 4.6 and Jenova C++20. From planetary orbit down to individual 10-meter city lots, the system now features universal dual-mode planet ingestion (supporting external SpaceEngine folders via `ResourceLoader` and direct OS `ImageTexture`), an L2 geodesic triangular icosphere (~100 km equilateral regions) with radius-dependent adaptive camera zooming, a mandatory sea level commitment gate to eliminate financial drift from post-settlement flooding, an elevation-banded visual biome shader with ultra-thin golden beaches and lush coastal lowlands, a 1000-subdivision triangular region terrain generator with 4x4 hex-clipped city tile packing (10 buildable city slots per region), and a real-time 3D city terrain viewer. The city view features 3D physics raycasting cell selection down to $10\text{m} \times 10\text{m}$ parcels ($1,000 \times 1,000$ cells per 10 km tile) rendered with an unshaded, screen-space anti-aliased spatial shader displaying thin, faint 10m lines with subtle 100m major block accents and zero CPU generation overhead. All views enforce strict topmost-window input isolation for ground-projected WASD panning and `0` centering, with comprehensive drag-safety guards in `OrbitCamera.gd`.

---

## 2. Core Systems & Deliverables in Version 0.0.2

### A. Universal Dynamic Planet Ingestion
- **Automated Directory Scanner** ([`session_main.cpp`](Project/UI/UI_session_specific/session_main.cpp)): Scans any project or external OS folder for SpaceEngine `.sc` catalog files and `*bump*.png` heightmaps.
- **Dual-Mode Image Loading**: Transparently switches between Godot's `ResourceLoader` for project paths (`res://assets/...`) and direct OS filesystem loading (`Image::load()` + `ImageTexture::create_from_image()`) for external folders (e.g., `<PLANET_DATA_DIR>\Earth\`).
- **Inspector Configurable**: `PlanetFolder` and `PlanetBodyName` exposed directly on the root `SessionMain` inspector node, with default campaign fallback to `"res://assets/0.6 atm"` and body `"A2"`.
- **Runtime API**: Accessible at runtime via `session.call("load_planet_from_folder", path, body_name)`.

### B. Planetary Globe View (L2 Geodesic Icosphere)
- **C++ Geometry Engine** ([`PlanetRendererScript.cpp`](Project/src/globe/PlanetRendererScript.cpp)): Generates an icosahedron subdivided to frequency $F = 110$ (~242,000 triangles on planet A2, radius 9089 km, ~100 km average edge length).
- **Radius-Dependent Dynamic Camera Zoom** ([`OrbitCamera.gd`](Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd)):
  - Dynamic minimum altitude: $min\_distance = R + \max(15.0, R \times 0.005)$ km, allowing the camera to hover just above the terrain for planets of any radius.
  - Dynamic maximum altitude: $max\_distance = \max(100000.0, R \times 12.0)$ km with auto-expanding far clipping plane.
  - Altitude-scaled exponential mouse wheel zoom.
  - Reset camera view and distance centered on the planet by pressing `0` (top row or numpad).
- **Drag Stickiness & Modal Safety Fixes**:
  - Explicit `dragging = false` and `suppress_release_click = true` upon double-clicking to activate a region.
  - Physical button assertion in `InputEventMouseMotion`: Immediately cancels drag if `Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT)` is false or if the window is not topmost.
  - HUD panel bounds checking prevents clicks on top/bottom panels from starting camera orbit.
  - Explicit and deferred calls to `_stop_camera_drag()` on confirmation or cancellation of activation and commit dialogs.

### C. Sea Level Commitment Rule & Elevation Biome Palette
- **Commitment Rule** ([`PlanetRuntime.cpp`](Project/src/globe/PlanetRuntime.cpp)):
  - Sea level datum must be explicitly committed before activating any region on the globe.
  - Locks the datum once active regions exist to prevent post-settlement flooding or financial drift.
- **Harmonized Color Palette** (shared across `planet_surface.gdshader`, `RegionTerrainPreview.gd`, and `CityTerrainView.gd`):
  - **Deep Ocean**: `#091833` ($h < 0.60 \times \text{sea\_lvl}$)
  - **Mid Ocean**: `#17528c` ($0.60 \times \text{sea\_lvl} \le h < \text{sea\_lvl}$)
  - **Coastal Shelf / Aqua**: `#40b8d9` (near waterline)
  - **Thin Golden Shoreline**: Ultra-thin sandy strip ($h - \text{sea\_lvl} \le 0.0035$)
  - **Warm Lowlands**: `#608e33` yellowish-green ($0.0035 < h - \text{sea\_lvl} \le 0.06$)
  - **Plains / Prairie**: `#709e47` ($0.06 < h - \text{sea\_lvl} \le 0.28$)
  - **Foothills / Savanna**: `#ad9452` ($0.28 < h - \text{sea\_lvl} \le 0.55$)
  - **Highlands**: `#7a5233` ($0.55 < h - \text{sea\_lvl} \le 0.82$)
  - **Alpine Slate**: `#61616b` ($0.82 < h - \text{sea\_lvl} \le 0.94$)
  - **Glacial Snow Peaks**: `#f2f7ff` ($h - \text{sea\_lvl} > 0.94$)

### D. Region Terrain View & City Grid Packing
- **1000-Subdivision Planar Mesh** ([`RegionTerrain.h`](Project/src/Region/RegionTerrain.h)): C++ procedural mesh generator producing ~500,000 triangles per ~100 km region triangle with bilinear bump height sampling.
- **City Packing Alignment** ([`RegionCityGrid.h`](Project/src/Region/RegionCityGrid.h)): 4x4 grid packing aligned to a chosen base edge (3 full $10\text{ km} \times 10\text{ km}$ inner tiles + 7 clipped $5\text{ km} \times 5\text{ km}$ edge tiles = 10 buildable city slots).
- **Navigation Controls** ([`RegionTerrainPreview.gd`](Project/src/Region/RegionTerrainPreview.gd)):
  - Ground-projected camera panning via WASD and arrow keys, with $2.5\times$ speed boost on `Shift`.
  - Right-click / middle-click drag panning.
  - Pressing `0` re-centers on the selected city tile, or toggles between tile and region center.
  - Strict `is_topmost_window()` check confining navigation to the topmost active subwindow.

### E. City Terrain View & 10m Urban Parcel Grid
- **3D City Terrain Viewing** ([`CityTerrainView.gd`](Project/src/City/CityTerrainView.gd)):
  - Real-time 3D physics raycasting against the terrain mesh resolves individual $10\text{ m} \times 10\text{ m}$ parcels ($1,000 \times 1,000$ cells per 10 km tile).
  - Selected cell pulsing highlight and hover preview quad.
- **Thin Faint 10m Grid Shader**:
  - Unshaded anti-aliased spatial shader overlay (`grid_mesh`) sharing the terrain geometry with 0 ms CPU generation overhead.
  - Screen-space derivative anti-aliasing (`fwidth`) ensures lines remain strictly 1 screen pixel wide across all altitudes without Moire noise.
  - **10m Minor Grid**: Thin faint cyan lines (`Color(0.35, 0.60, 0.85, 0.22)`).
  - **100m Major Grid**: Subtle accented lines (`Color(0.40, 0.70, 0.98, 0.38)`) outlining 100m city blocks.
  - High-altitude distance attenuation smoothly fades 10m lines when zooming out.
  - Cell interiors are discarded (`discard`) with normal vertex offset to eliminate z-fighting.
- **Navigation & Topmost Scoping**:
  - Panning via WASD, arrow keys, and right/middle-click drag.
  - Pressing `0` re-centers directly on the city tile center.
  - Enforces `is_topmost_window()` to prevent WASD input leakage to underlying windows.

### F. Macro-Economy SoA, SIMD & NVIDIA CUDA Acceleration Subsystem (`NEW_FOR_REVIEW_2026_10_24/`)
- **Structure of Arrays (SoA)** ([`MiniEconomySoA_SIMD.h`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/MiniEconomySoA_SIMD.h)): Commodity-Major planar SoA with AVX2/FMA3 kernels (11.15x Walrasian speedup, 188.91x Shapley-Shubik speedup on AMD Ryzen 9 7940HS).
- **NVIDIA RTX 4060 CUDA Acceleration** ([`benchmark_nvidia_cuda_rtx4060.cpp`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_nvidia_cuda_rtx4060.cpp)):
  - Zero-SDK Native CUDA Driver API integration (`nvcuda.dll` + inline PTX `sm_89`).
  - Evaluates $N = 1,048,576$ agents' reservation prices in $16.88\ \mu\text{s}$ (67.7x faster than 1-thread AVX2).
  - Fused Warp-Shuffle Shapley-Shubik clearing in $45.04\ \mu\text{s}$ (125.3x faster than CPU bisection).
  - Full GPU-resident economy tick for $1,048,576$ agents in $1.32\text{--}1.44\text{ ms}$.

---

## 3. Directory Layout (Version 0.0.2)

```text
Project/
├── assets/
│   ├── 0.6 atm/                         # SpaceEngine A2 catalog (*.sc) & surface_bump.png
│   └── Clock_background.png             # UI clock texture
├── src/
│   ├── simulation/                      # Double-entry accounting simulation core
│   │   ├── Bank.h / .cpp                # Daily compound/simple interest
│   │   ├── Calendar.h                   # Proleptic Gregorian calendar
│   │   ├── IDGeneration.h               # Stable entity ID generation
│   │   ├── Persistence.h / SafeJson.h   # Save/load scaffolding
│   │   ├── Simulation.h / .cpp          # World state & advance_game_day()
│   │   ├── SimulationTypes.h            # Domain entity definitions
│   │   └── TableData.h / .cpp           # Schema-driven C++ table rows
│   ├── globe/                           # Planetary icosphere & catalog ingestion
│   │   ├── PlanetRendererScript.cpp     # C++ icosphere mesh generator & dual-mode texture loader
│   │   ├── PlanetRuntime.h / .cpp       # Planetary state, L2 selection & sea level lock
│   │   └── SCBodyReader.h               # SpaceEngine .sc catalog parser
│   ├── Region/                          # 100 km Triangular Region Terrain
│   │   ├── RegionTerrain.h              # 1000-subdivision triangular terrain mesh generator
│   │   ├── RegionCityGrid.h             # 10 km city tile coordinate frame & edge alignment
│   │   ├── RegionTableData.h            # Data structures for simulation region transfer
│   │   └── RegionTerrainPreview.gd      # 3D Region inspection viewport
│   ├── City/                            # City Tile & 10m Urban Parcel Grid
│   │   └── CityTerrainView.gd           # 10m parcel cell picking & screen-space derivative grid shader
│   └── ui/                              # UI helper structures
├── UI/
│   ├── Components/                      # Reusable UI widgets
│   │   ├── Clock.tscn / clock.gd        # Clock & calendar HUD
│   │   ├── Compass.tscn / Compass.gd    # 3D directional compass widget
│   │   ├── Table.tscn / Table.gd        # Data table component
│   │   ├── TwoValuePopup.tscn           # Modal numeric input dialog
│   │   ├── WarpWindow.tscn              # Time-warp configuration modal
│   │   └── Maps_scenes/Globe_scenes/    # Planetary globe UI
│   │       ├── GlobeWindow.tscn / .gd   # Master globe window with sea level datum sliders
│   │       ├── Globe_3D_view.tscn       # 3D globe viewport scene
│   │       ├── OrbitCamera.gd           # Dynamic radius zoom & drag-safety camera
│   │       └── StarField.gd             # Background starfield multi-mesh
│   ├── Shaders/
│   │   └── planet_surface.gdshader      # Elevation-banded terrain & ocean shader
│   ├── UI_session_specific/
│   │   ├── session_main.cpp             # Session lifecycle, automated folder scanner & exports
│   │   └── Session_main.tscn            # Root session control node with Inspector properties
│   └── background.tscn / background.gd  # Main application shell
├── DOCS_PLANET_AND_TERRAIN_SYSTEM.md    # In-depth planetary & terrain technical guide
├── Jenova.Framework.sln                 # Visual Studio 2022 C++ solution
└── project.godot                        # Godot 4.6 project configuration
```

---

## 4. Verification and Validation State

- **MSBuild (MSVC x64 C++20)**:
  `C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe` builds `Project\Jenova.Framework.sln` with **0 Errors**.
- **Godot Engine 4.6**:
  `godot.windows.editor.x86_64.exe --headless` verifies clean startup, syntax parsing, and shutdown with **Exit Code 0** (0 errors, 0 warnings).
- **Financial Conservation**:
  All simulation daily advances and transactions maintain strict integer-cent conservation ($\sum \Delta \text{cash\_cents} = 0$).
