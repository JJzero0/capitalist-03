# AGENT ORIENTATION & MASTER PROJECT CONTEXT (`CAPITALIST 03`)

> **Purpose of This File**: Read this file FIRST at the start of any new conversation! It contains the complete architectural map of `CAPITALIST 03`, the user's hardware & compiler paths, user preferences/constraints, and a full index of all verified C++17 / SIMD / NVIDIA RTX 4060 CUDA / Godot 4 deliverables in `NEW_FOR_REVIEW_2026_10_24/`.

---

## 1. User Hardware, Compiler & Environment Quick-Reference

- **CPU**: `AMD Ryzen 9 7940HS w/ Radeon 780M Graphics` (Zen 4, 8 Cores / 16 Threads, `32 KB` L1d/core, `1 MB` L2/core = `8 MB` L2 total, `16 MB` Shared L3 Cache; supports **AVX2, FMA3, AVX-512**).
- **Dedicated GPU (Primary Acceleration Target)**: **`NVIDIA GeForce RTX 4060 Laptop GPU`**
  - Architecture: **Ada Lovelace (`AD107`, Compute Capability `sm_89`)**, Driver `591.74`
  - Cores: **24 Streaming Multiprocessors (SMs) = 3,072 FP32 CUDA Cores** (`Warp Size = 32`, Boost `3,105 MHz`)
  - **On-Die L2 Cache**: **`32 MB` Hardware L2 Cache** (2.0x larger than the CPU's `16 MB` L3 cache! A `24 MB` SoA working set for $N = 1,048,576$ agents fits **100% inside the RTX 4060's L2 cache**).
  - VRAM: `8,188 MB` GDDR6 (`128-bit` bus, `8,001 MHz`, `256 GB/s` external / `> 1 TB/s` L2 internal).
  - **Zero-SDK CUDA Driver API**: `C:\Windows\System32\nvcuda.dll` is installed and can be loaded dynamically via `LoadLibraryA("nvcuda.dll")` + inline PTX (`cuModuleLoadDataEx`) from standard MSVC `.cpp` files without needing `nvcc`!
- **MSVC C++17 / AVX2 / OpenMP Compiler Command**:
  ```bat
  call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
  cl /nologo /O2 /arch:AVX2 /openmp /std:c++17 /EHsc your_file.cpp
  ```
- **Standing User Constraints**:
  1. **NEVER touch any construction, architecture, or mosque-related files/folders.**
  2. **Quarantined Temperature Work (`trash_keeping_just_in_case/`)**: All prior temperature-map/insolation files were intentionally stripped and quarantined in `trash_keeping_just_in_case/` to be rebuilt from scratch later. **Do NOT read or reference anything inside `trash_keeping_just_in_case/` unless the user explicitly asks you to.**
  3. Keep experimental or newly proposed deliverables organized so the user can clearly inspect what is new before merging into `Project/`.
  4. **Financial Accounting Rule**: Always store and settle actual money in **exact 64-bit integer cents (`int64_t`)** with strict double-entry conservation ($\sum \Delta \text{cash\_cents} = 0$). Use `float32` SIMD/GPU arrays for subjective AI utility, reservation prices, and demand/supply curves.

---

## 2. Architecture of `CAPITALIST 03` (`<repo-root>\`)

### A. `Early Design/` — Design Philosophy, Lore & HTML Prototypes
- **Core Game Identity**: A systems-driven economic, financial, and political simulation where **tables, balance sheets, maps, and audits are the primary interface** (inspired by *Victoria 2/3*, *Aurora 4X*, *Shadow Empire*, *Patrician III*, and *Wall Street Raider*).
- **Three Layers of Reality (`Early Design/Game aspect ideas/Game Design.txt`)**:
  1. **Measured / Physical Reality**: Actual warehouse inventories, actual factory output, actual cash in cents.
  2. **Reported / Accounting Reality**: Numbers filed on balance sheets and Directorate quota reports (subject to accounting lag, creative bookkeeping, or falsification).
  3. **Political / Perceived Reality**: Credit ratings, state trust, inspector suspicion, and market sentiment.
- **1932 Sector 12 Campaign ("Expedition Group 7")**:
  - Hierarchical planetary scale (`Early Design/Scaling.txt`): Planet (`40,000 km`) $\rightarrow$ L0 (`2,000 km`) $\rightarrow$ L1 (`500 km`) $\rightarrow$ **L2 Region Triangle (`100 km` side)** $\rightarrow$ **4x4 City Grid** (`3` full `10x10 km` inner squares + `7` clipped `5x5 km` edge tiles = `10` buildable city slots).
- **Existing HTML Prototypes (`Early Design/Simulations/`)**:
  - `economy_sim_prototype.html` (Bounded-rationality `AgentCapacity` offer sampling)
  - `Paleto demonstrator.html` (Pareto wealth distribution & Yard-Sale condensation explorer)
  - ` triangle_subdivision_demo.html` & `grid_on_triangle.html` (Icosphere / L2 triangle subdivision)

### B. `Project/` — Godot 4 + C++17 GDExtension Codebase
- **`Project/src/simulation/`**:
  - [`SimulationTypes.h`](Project/src/simulation/SimulationTypes.h): Defines `EntityId`, `RegionId`, `PlanetId`, `CityId`, `DepositId`, `TransactionOrderId`, `BankId`, `MapId`, and structs `Entity`, `Region`, `City`, `Deposit`, `TransactionLeg`, `TransactionOrder`, `BankConfig`.
  - [`Calendar.h`](Project/src/simulation/Calendar.h): Proleptic Gregorian calendar (`CalendarDate`) where campaign start is Unix timestamp `-61375624918` (`30/01/0025`). *Note: Because pre-1970 Unix timestamps are negative, always check `maturity_unix_time > created_unix_time` rather than `> 0`!*
  - [`Bank.h`](Project/src/simulation/Bank.h) & [`Bank.cpp`](Project/src/simulation/Bank.cpp): Daily compound/simple deposit interest math (`accrue_daily_deposit()`).
  - [`Simulation.h`](Project/src/simulation/Simulation.h) & [`Simulation.cpp`](Project/src/simulation/Simulation.cpp): World state container and `advance_game_day()`.
  - [`TableData.h`](Project/src/simulation/TableData.h) & [`TableData.cpp`](Project/src/simulation/TableData.cpp): Schema-driven C++ table row builder (`TableSheet`, `TableColumn`, `CellValue`) exposed to Godot UI (`Project/UI/Components/Table.gd` & `LineEditFormulaParser.gd`).
- **`Project/src/globe/`** (Planetary Icosphere & Catalog Ingestion):
  - [`PlanetRendererScript.cpp`](Project/src/globe/PlanetRendererScript.cpp): Procedural icosphere geometry generator with dual-mode texture loader (`ResourceLoader` for `res://` and direct OS `Image::load()` + `ImageTexture` for external OS folders).
  - [`PlanetRuntime.h`](Project/src/globe/PlanetRuntime.h) & `PlanetRuntime.cpp`: Planetary state machine, L2 triangle selection/activation, and mandatory sea level commitment locking.
  - [`SCBodyReader.h`](Project/src/globe/SCBodyReader.h): SpaceEngine `.sc` catalog parser.
- **`Project/src/Region/`** (100 km Triangular Region Terrain & 10 km City Packing):
  - [`RegionTerrain.h`](Project/src/Region/RegionTerrain.h): 1000-subdivision triangular planar terrain mesh generator.
  - [`RegionCityGrid.h`](Project/src/Region/RegionCityGrid.h): City tile packing with base edge alignment (3 inner $10\text{ km} \times 10\text{ km}$ + 7 clipped $5\text{ km} \times 5\text{ km}$ edge tiles = 10 buildable city slots).
  - [`RegionTerrainPreview.gd`](Project/src/Region/RegionTerrainPreview.gd): 3D Region viewer with ground-projected WASD panning, `0` centering, and topmost subwindow input isolation.
- **`Project/src/City/`** (City Tile Terrain & 10m Urban Parcel Grid):
  - [`CityTerrainView.gd`](Project/src/City/CityTerrainView.gd): 3D city terrain viewer with real-time 3D physics cell picking ($10\text{ m} \times 10\text{ m}$ parcels) and an unshaded, screen-space anti-aliased spatial shader overlay (`grid_mesh`) with thin, faint 10m lines and 100m major block lines.
- **`Project/UI/Components/Maps_scenes/Globe_scenes/`**:
  - [`GlobeWindow.tscn`](Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn) & `GlobeWindow.gd`: Master 3D planetary globe window with sea level datum sliders, confirmation modals, and HUD.
  - [`OrbitCamera.gd`](Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd): Dynamic radius-dependent camera zoom, drag-stickiness safety guards, and modal event suppression.

---

## 3. Complete Index of `NEW_FOR_REVIEW_2026_10_24/` (All Compiled & Verified)

All new deliverables live in [`<repo-root>\NEW_FOR_REVIEW_2026_10_24\`](NEW_FOR_REVIEW_2026_10_24/):

### Folder `01_Money_Date_And_Formula_System/` (Work Package 1 from `TODO_IDEAS.txt`)
- [`MoneyAndDateSystem.h`](NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/MoneyAndDateSystem.h): Exact integer-cent formatter (`$1200.50`), strict decimal parser (`.3` $\rightarrow$ `30c`, `,03` $\rightarrow$ `3c`, rejects `12.345`), recursive-descent `MoneyExpressionEvaluator` (`($100.25 + $49.75) * 2` $\rightarrow$ `30000c`), and `dd/mm/yyyy` date formatter.
- [`UIFormattingAndFormula.gd`](NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/UIFormattingAndFormula.gd): Drop-in GDScript replacement for `LineEditFormulaParser.gd`.
- [`test_money_and_date.cpp`](NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/test_money_and_date.cpp) (`test_money_and_date.exe`): **28/28 assertions passed**.

### Folder `02_Daily_Simulation_And_Solvency_Engine/` (Completes all `Simulation::advance_game_day()` TODOs)
- [`DailySimulationEngine.h`](NEW_FOR_REVIEW_2026_10_24/02_Daily_Simulation_And_Solvency_Engine/DailySimulationEngine.h):
  - 128-bit overflow-safe (`_umul128`/`_udiv128`) multi-leg weighted transactions with deterministic highest-weight remainder assignment and order-independent batch execution.
  - Double-entry bank deposit funding, daily interest payout from bank reserves, and maturity principal return.
  - **1-Day Solvency Gate & Mandatory Day-2 Bankruptcy** (`SolvencyTracker`).
- [`test_daily_simulation.cpp`](NEW_FOR_REVIEW_2026_10_24/02_Daily_Simulation_And_Solvency_Engine/test_daily_simulation.cpp) (`test_daily_simulation.exe`): **23/23 assertions passed** (0 cents double-entry drift).

### Folder `03_Region_Rename_And_Table_Readers/` (Work Package 2 from `TODO_IDEAS.txt`)
- [`RegionIdentityAndRename.h`](NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/RegionIdentityAndRename.h): Persistent `RegionId`/`PlanetId`, `region-<triangle_id>` defaults, `rename_region()` with audit history (`RegionRenameRecord`), and duplicate-aware `find_regions_by_name()`.
- [`CompleteTableRowReadersAndPersistence.h`](NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/CompleteTableRowReadersAndPersistence.h) & [`TableEditableCellsUpgrade.gd`](NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/TableEditableCellsUpgrade.gd).
- [`test_region_rename_and_identity.cpp`](NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/test_region_rename_and_identity.cpp) (`test_region_rename_and_identity.exe`): **15/15 assertions passed**.

### Folder `04_Interactive_Sim_Sandboxes/`
- [`Sector12_Expedition_Group7_Simulator.html`](NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/Sector12_Expedition_Group7_Simulator.html): Playable 1932 Sector 12 prototype (L2 Triangle $\rightarrow$ 4x4 City Grid, Measured vs. Reported vs. Political Reality, Inspector Audits, live formula bar).
- [`DoubleEntry_50AI_Macro_Laboratory.html`](NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/DoubleEntry_50AI_Macro_Laboratory.html): 50-agent + 3-bank macro-economy proving 0 cents double-entry drift, live Lorenz curve, Gini/Pareto tracker, and 1-Day Solvency Gate.
- [`Earth_Orbital_Temperature_Globe.html`](NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/Earth_Orbital_Temperature_Globe.html): Interactive 3D / 2D Globe Simulator with option selector between **Landscape** (ocean depth + continental relief) and **Temperature** (red = hot, blue = cold) calculated purely from Keplerian distance ($1/r^2$) and axial tilt ($23.44^\circ$) insolation.

### Folder `06_Orbital_Mechanics_And_Planet_Lighting/`
- [`planet_temperature_surface.gdshader`](NEW_FOR_REVIEW_2026_10_24/06_Orbital_Mechanics_And_Planet_Lighting/planet_temperature_surface.gdshader) (and in `Project/UI/Shaders/`): Godot 4 spatial shader with enum `view_mode` (`Landscape:0`, `Temperature:1`, `Blended:2`), real-time solar zenith angle calculation, and thermodynamic color mapping.
- [`README_ORBITAL_TEMPERATURE.md`](NEW_FOR_REVIEW_2026_10_24/06_Orbital_Mechanics_And_Planet_Lighting/README_ORBITAL_TEMPERATURE.md): Complete astrometric derivation and physics guide.

### Folder `05_Mini_Economy_Math_SoA_And_SIMD/` (Mathematical Economics, SoA + AVX2 SIMD & NVIDIA RTX 4060 GPU Acceleration)
- [`MiniEconomySoA_SIMD.h`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/MiniEconomySoA_SIMD.h): Commodity-Major planar SoA (`EconomySoA`) + 6 branchless AVX2/FMA3 SIMD economic kernels (Stone-Geary + Satiation reservation prices, branchless excess demand/supply, 16-step Walrasian bisection + exact cent settlement, daily production/consumption/spoilage, Edgeworth Box geometric-mean-MRS bilateral barter $p = \sqrt{\text{MRS}_i \cdot \text{MRS}_j}$, and single-pass Shapley-Shubik trading posts).
- [`benchmark_mini_economy_simd.cpp`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_mini_economy_simd.cpp) (`benchmark_mini_economy_simd.exe`): **6/6 assertions passed**, `11.15x` AVX2 Walrasian speedup & `188.91x` Shapley-Shubik speedup on Ryzen 9 7940HS.
- **[`benchmark_nvidia_cuda_rtx4060.cpp`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_nvidia_cuda_rtx4060.cpp) (`benchmark_nvidia_cuda_rtx4060.exe`)**: Zero-SDK Native NVIDIA CUDA Driver API (`nvcuda.dll` + inline PTX `sm_80`/`sm_89`) benchmark on the user's **NVIDIA GeForce RTX 4060 Laptop GPU (`32 MB` L2 cache)**:
  - Evaluates $N = 1,048,576$ agents' Stone-Geary reservation prices in **`16.88 us`** (**`67.71x` faster than 1-thread AVX2** and **`13.62x` faster than 16-thread OpenMP AVX2**).
  - Clears $N = 1,048,576$ agents via Fused Warp-Shuffle Shapley-Shubik (`fused_shapley_shubik_ptx` using `shfl.sync.bfly.b32`) in **`45.04 us`** (`P* = 1852.55c` vs CPU Bisection's `1853c` in `5.64 ms` — **`125.28x` faster**!).
  - Executes a full GPU-Resident Economy Tick (Reservation + 32-Price Parallel Walrasian Grid + Trade Settlement + Production + Subsistence + Spoilage) for $1,048,576$ agents in **`1.32–1.44 ms`**.
- [`benchmark_gpu_compute_d3d11.cpp`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_gpu_compute_d3d11.cpp) (`benchmark_gpu_compute_d3d11.exe`): Direct3D 11 `cs_5_0` compute shader benchmark on RTX 4060.
- [`economy_compute_godot4.glsl`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/economy_compute_godot4.glsl) & [`Godot4_GPUEconomyRunner.gd`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/Godot4_GPUEconomyRunner.gd): Godot 4 Vulkan Compute Shader (`subgroupAdd`) & GDScript `RenderingDevice` runner.
- [`Interactive_Apples_To_Macro_Visualizer.html`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/Interactive_Apples_To_Macro_Visualizer.html): 4-tab interactive math & SIMD/GPU laboratory.
- **3 Comprehensive Research & Architecture Guides**:
  1. [`01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md)
  2. [`02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md)
  3. [`03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md)

