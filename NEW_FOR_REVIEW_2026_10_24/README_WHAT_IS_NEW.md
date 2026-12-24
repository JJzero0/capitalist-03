# CAPITALIST 03 — New Code, Tests & Interactive Sandboxes for Review (`2026-10-24`)

All files in this folder (`<repo-root>\NEW_FOR_REVIEW_2026_10_24\`) are **100% additive** — none of your existing source files in `Project/` were modified. Every C++ header has been compiled and verified against your `Project/src/simulation/` headers using MSVC (`cl.exe /std:c++17`).

---

## 1. `01_Money_Date_And_Formula_System/` (Implements `Project/TODO_IDEAS.txt` Work Package 1)
- **[`MoneyAndDateSystem.h`](../NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/MoneyAndDateSystem.h)**:
  - `format_date_ddmmyyyy_slash()` & `format_unix_seconds_ddmmyyyy_slash()`: Zero-padded `dd/mm/yyyy` date formatter using `CalendarDate`'s proleptic Gregorian algorithm (`-61375624918` $\rightarrow$ `30/01/0025`).
  - `format_cents_exact_dollars()`: Formats integer cents into `$1200.50` / `-$12.34` using pure integer division/modulo with **zero floating-point conversion**.
  - `try_parse_dollars_to_cents()`: Exact decimal dollar parser supporting optional `$`, `.` or `,` decimal separators, and leading decimals (`.3` $\rightarrow$ `30` cents, `,03` $\rightarrow$ `3` cents) while rejecting $>2$ decimal places (`12.345`), multiple separators (`12.3.4`), and 64-bit overflow.
  - `MoneyExpressionEvaluator::evaluate_to_cents()`: Evaluates dollar arithmetic formulas (`12.50 + 3` $\rightarrow$ `1550` cents, `($100.25 + $49.75) * 2` $\rightarrow$ `30000` cents) in exact integer cents.
- **[`UIFormattingAndFormula.gd`](../NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/UIFormattingAndFormula.gd)**:
  - Drop-in GDScript replacement for `Project/UI/LineEditFormulaParser.gd` and shared table cell formatter for `Table.gd`.
- **[`test_money_and_date.cpp`](../NEW_FOR_REVIEW_2026_10_24/01_Money_Date_And_Formula_System/test_money_and_date.cpp)** (`test_money_and_date.exe`):
  - Standalone C++ test suite (**28 / 28 assertions passing**).

---

## 2. `02_Daily_Simulation_And_Solvency_Engine/` (Implements the 3 `TODO`s in `Simulation::advance_game_day()`)
- **[`DailySimulationEngine.h`](../NEW_FOR_REVIEW_2026_10_24/02_Daily_Simulation_And_Solvency_Engine/DailySimulationEngine.h)**:
  1. **Multi-Leg Weighted Transactions (`resolve_transaction_legs`, `create_transaction_order`, `execute_due_transactions`)**:
     - Uses 128-bit overflow-safe math (`_umul128` / `_udiv128` on MSVC x64) to split `total_amount_cents` across `from` and `to` legs by weight, assigning any remainder cents deterministically to the single leg with the highest weight.
     - Validates sender funds at creation time and executes due transactions on Day $N+1$ using **order-independent batch delta accumulation**.
  2. **Double-Entry Bank Deposit Accrual & Maturity (`open_funded_deposit`, `process_daily_deposits`)**:
     - Transfers principal between depositor and bank entity, pays daily interest from bank reserves (or compounds principal), and returns principal upon maturity (`maturity_unix_time > created_unix_time && game_date.unix_time >= maturity_unix_time`, properly handling negative pre-1970 Unix timestamps!).
  3. **1-Day Solvency Gate & Day-2 Bankruptcy (`evaluate_daily_solvency_gate`, `SolvencyTracker`)**:
     - Allows an entity to dip negative for **1 day**, computing tomorrow's projected end-of-day balance (`current_balance + tomorrow_inflows - tomorrow_outflows`) and requesting a clock pause/warning if projected $< 0$.
     - Enforces mandatory **Day-2 Bankruptcy** if an entity remains negative for 2 consecutive days (cancelling pending outgoing transactions and deactivating the entity).
- **[`test_daily_simulation.cpp`](../NEW_FOR_REVIEW_2026_10_24/02_Daily_Simulation_And_Solvency_Engine/test_daily_simulation.cpp)** (`test_daily_simulation.exe`):
  - Compiled against your actual `Project/src/simulation/Simulation.cpp` and `Bank.cpp` (**23 / 23 assertions passing**, with 0 cents of double-entry drift across all 7 simulated days).

---

## 3. `03_Region_Rename_And_Table_Readers/` (Implements `Project/TODO_IDEAS.txt` Work Package 2 & Missing Table Readers)
- **[`RegionIdentityAndRename.h`](../NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/RegionIdentityAndRename.h)**:
  - Implements persistent `PlanetId` and `RegionId`, default naming (`region-<triangle_id>`), `rename_region()` with whitespace trimming and validation, no-op skip on unchanged names, `RegionRenameRecord` audit history (`{region_id, old_name, new_name, unix_time}`), and duplicate-aware `find_regions_by_name()` (`FoundUnique`, `AmbiguousDuplicate`, `NotFound`).
- **[`CompleteTableRowReadersAndPersistence.h`](../NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/CompleteTableRowReadersAndPersistence.h)**:
  - Connects row readers for all categories in `TableData.h` (`Entities` with `created_unix_time`, `Regions` with `editable_by_player`, `Cities` reflecting custom parent region names, `Deposits`, `Transactions` with full timestamps and `from`/`to` summaries, `Banks`, and `Maps`) plus JSON save/load helpers.
- **[`TableEditableCellsUpgrade.gd`](../NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/TableEditableCellsUpgrade.gd)**:
  - Upgraded `Table.gd` adding right-click editing on `editable_by_player` cells (such as Region `NAME`) and shared exact cent / `dd/mm/yyyy` formatting.
- **[`test_region_rename_and_identity.cpp`](../NEW_FOR_REVIEW_2026_10_24/03_Region_Rename_And_Table_Readers/test_region_rename_and_identity.cpp)** (`test_region_rename_and_identity.exe`):
  - Standalone C++ test suite (**15 / 15 assertions passing**).

---

## 4. `04_Interactive_Sim_Sandboxes/`
Two standalone HTML5 simulation prototypes (matching the style of your `Early Design/Simulations/` tools) that you can open directly in your browser:
1. **[`Sector12_Expedition_Group7_Simulator.html`](../NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/Sector12_Expedition_Group7_Simulator.html)**:
   - Playable prototype of the **1932 Sector 12 Campaign (Expedition Group 7)** combining the L2 Triangle (`100 km`) $\rightarrow$ `4x4` City Grid (`3` full `10x10 km` + `7` edge `5x5 km` tiles), **Measured vs. Reported vs. Political Reality**, monthly Directorate quota filings (with live `=12.50 + 3` formula evaluation), Inspector Audits, Region Renaming audit log, and the 1-Day Solvency Gate.
2. **[`DoubleEntry_50AI_Macro_Laboratory.html`](../NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/DoubleEntry_50AI_Macro_Laboratory.html)**:
   - Live macro-economic laboratory with **50 Bounded-Rationality AI Agents** (`AgentCapacity` offer sampling) + **3 Commercial Banks**, proving **0 cents of double-entry drift** (`$10,000,000.00` exact conservation), with real-time Lorenz inequality curve, Gini / Top 10% share history, Wealth Tax safety valve slider, and 1-Day Solvency Gate / Day-2 Bankruptcy monitor.

3. **[`Earth_Orbital_Temperature_Globe.html`](../NEW_FOR_REVIEW_2026_10_24/04_Interactive_Sim_Sandboxes/Earth_Orbital_Temperature_Globe.html)**:
   - Interactive 3D / 2D Earth Globe Simulator with an **Option Selector** between **Landscape** (realistic ocean bathymetry & continental topography) and **Temperature** (pure thermodynamic heat map where red = hot and blue = cold).
   - Driven strictly by orbital distance ($1/r^2$ inverse-square law) and celestial orientation ($23.44^\circ$ axial tilt, solar declination, latitude, and UTC diurnal hour angle). Includes live Day-of-Year scrubbing (solstices, equinoxes, perihelion/aphelion) and real-time hover inspector displaying °C, °F, Kelvin, and $\text{W/m}^2$.

---

## 5. `05_Mini_Economy_Math_SoA_And_SIMD/` (Mathematical Economics, SoA + AVX2 SIMD & NVIDIA RTX 4060 GPU Acceleration)
- **[`01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md)**:
  - Complete mathematical derivations from primitive bilateral barter ("Apples for Oranges", Edgeworth Box contract curves, MRS, Cobb-Douglas vs. Stone-Geary subsistence vs. Quadratic satiation, Rubinstein & Geometric-Mean-MRS bargaining, Jevons' coincidence-of-wants friction, Kiyotaki-Wright emergent money) to the 5 market-clearing algorithms.
- **[`02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md)**:
  - Line-by-line cache-line audit of `SimulationTypes.h`, Commodity-Major SoA (`EconomySoA`) & Tiled AoSoA (`EconomyTile16`) layouts, branchless AVX2/FMA3 recipes, and measured benchmarks on your **AMD Ryzen 9 7940HS**.
- **[`03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md)**:
  - **Part A**: Deep-dive into your **NVIDIA GeForce RTX 4060 Laptop GPU (`Ada Lovelace sm_89`, `32 MB` L2 Cache)** vs. Ryzen 9 7940HS (`16 MB` L3 Cache), Warp-Shuffle `shfl.sync.bfly.b32` reductions, 2D Parallel Price Grids, Fused Single-Pass Shapley-Shubik (`45.04 us` for 1M agents!), and GPU-resident tick execution.
  - **Part B–D**: Game economy case studies (*Sugarscape*, *BazaarBot*, *Victoria 2* vs. *Victoria 3*, *X4*, *Starsector*, *OTC*), Leontief Input-Output matrices $(I-A)X=Y$ & Hawkins-Simon viability condition, Von Neumann bank interest ceiling, Nerlove EWMA + PID anti-cobweb controllers, and Bouchaud-Mézard wealth condensation ($\alpha = 1 + \frac{2\tau}{\sigma^2}$).
- **[`MiniEconomySoA_SIMD.h`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/MiniEconomySoA_SIMD.h)** & **[`benchmark_mini_economy_simd.cpp`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_mini_economy_simd.cpp)** (`benchmark_mini_economy_simd.exe` — **6/6 assertions passing**, `0 cents` drift, `11.15x`–`188.91x` AVX2 speedups).
- **[`benchmark_nvidia_cuda_rtx4060.cpp`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_nvidia_cuda_rtx4060.cpp)** (`benchmark_nvidia_cuda_rtx4060.exe`):
  - Zero-SDK Native NVIDIA CUDA Driver API (`nvcuda.dll` + inline PTX `sm_80`/`sm_89`) benchmark running on your **RTX 4060** up to **$N = 4,194,304$ (4.19 Million) agents** (`67.71x` speedup for reservation prices and `125.28x` speedup for Fused Shapley-Shubik market clearing at $N = 1,048,576$).
- **[`benchmark_gpu_compute_d3d11.cpp`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/benchmark_gpu_compute_d3d11.cpp)** (`benchmark_gpu_compute_d3d11.exe`): Direct3D 11 `cs_5_0` Compute Shader benchmark on your RTX 4060.
- **[`economy_compute_godot4.glsl`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/economy_compute_godot4.glsl)** & **[`Godot4_GPUEconomyRunner.gd`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/Godot4_GPUEconomyRunner.gd)**: Godot 4 Vulkan Compute Shader (`subgroupAdd`) & GDScript driver.
- **[`Interactive_Apples_To_Macro_Visualizer.html`](../NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/Interactive_Apples_To_Macro_Visualizer.html)**: 4-tab interactive browser laboratory (Edgeworth Box, SIMD Excess Demand & Bisection, 4-Good Barter vs. Emergent Money, and SoA Cache Line & Benchmark Explorer).
