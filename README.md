# CAPITALIST 03

A systems-driven economic, financial, and political simulation built on **Godot 4.7 Stable (Jenova Compatible H7)** and **C++17 / C++20 (Jenova GDExtension)** — where balance sheets, tables, planetary maps, and forensic audits are the primary interface.

> **Status:** Public snapshot (`2026-12-29`, **v0.0.7b** — 100k-year nested-wave planetary climate engine, Planet Editor 100k sawtooth scrubber with golden window, per-session climate noise seed & startup pre-bake cache, Save v2 (Planetary) with legacy save flagging, and zero-DLL C++20 parallel optimizations).
>
> **Interactive Architecture Mindmap:** https://jjzero0.github.io/capitalist-03/

## License

Copyright (C) 2026 JJzero0

- **Source code** (C++, CUDA, SIMD, GDScript, Python, shaders, Godot project files): **GNU Affero General Public License v3.0 (`AGPL-3.0-only`)** — see [`LICENSE`](LICENSE).
- **Written documentation, research dossiers, and archive notes** (`*.md`, `*.txt` essays and guides): **Creative Commons Attribution-ShareAlike 4.0 International (`CC BY-SA 4.0`)** — see [`LICENSE-DOCS`](LICENSE-DOCS).
- **Third-party portrait assets** (`Project/assets/portraits/`): Remain under their original **CC0 1.0 Universal** / **MIT** terms — see [`Project/assets/portraits/LICENSE_LORELEI.txt`](Project/assets/portraits/LICENSE_LORELEI.txt).
- **Branding & other non-code assets** (e.g. `Project/assets/Clock_background.png`, the `CAPITALIST 03` name and branding): All rights reserved unless otherwise stated.
- **Commercial / alternate licensing:** Commercial use under AGPLv3 is allowed as long as all copyleft/source-release obligations are met. For closed-source commercial licensing, contact the author (`JJzero0`).

---

## Core Design Pillars

- **Exact double-entry accounting:** Real money is stored and settled in 64-bit integer cents (`int64_t`) with strict conservation ($\sum \Delta \text{cash\_cents} = 0$) and 128-bit overflow-safe multi-leg weighted splits.
- **Three layers of reality:**
  1. *Measured / Physical Reality* — actual inventories, production, and cash.
  2. *Reported / Accounting Reality* — filed balance sheets, quota reports, and delayed or falsified ledgers.
  3. *Political / Perceived Reality* — credit ratings, suspicion, disguises, and rumor-propagated belief.
- **Multi-scale planetary pipeline:** SpaceEngine `.sc` catalog ingestion $\rightarrow$ geodesic L2 icosphere globe (~100 km triangular regions, nested-wave 100k-year climate & 12-neighbor nav) $\rightarrow$ 1000-subdivision eroded triangular region terrain & rivers $\rightarrow$ 10 km city tiles $\rightarrow$ 10 m urban parcel grid.
- **Data-oriented performance:** Zero-DLL C++20 thread-pool parallelization (`ParallelFor.h`), shared session pre-bake cache (`PlanetBakeCache.h`), GPU RGBA8 climate overlays, O(1) geodesic picking, plus commodity-major SoA/AVX2/CUDA/D3D11/Vulkan prototypes.

---

## Repository Contents

### Top-Level Architecture & Milestone Archives
- [`AGENT_ORIENTATION_AND_PROJECT_CONTEXT.md`](AGENT_ORIENTATION_AND_PROJECT_CONTEXT.md) — Architectural map, hardware target notes, and module index.
- [`VERSION_0.0.1_PROJECT_ARCHIVE.md`](VERSION_0.0.1_PROJECT_ARCHIVE.md) — Milestone archive notes for v0.0.1 (2026-08-30).
- [`VERSION_0.0.2_PROJECT_ARCHIVE.md`](VERSION_0.0.2_PROJECT_ARCHIVE.md) — Milestone archive notes for v0.0.2 (2026-10-25).
- [`VERSION_0.0.4_PROJECT_ARCHIVE.md`](VERSION_0.0.4_PROJECT_ARCHIVE.md) — Migration to Godot 4.7 Stable Jenova Compatible H7 (`0.3.9.9 Beta`) + official release & Chadot links.
- [`VERSION_0.0.5_PROJECT_ARCHIVE.md`](VERSION_0.0.5_PROJECT_ARCHIVE.md) — 12-neighbor globe navigation, 3-layer heightmap rivers, 10 m eroded terrain engine, glossy water shader, and primitive city trees.
- [`VERSION_0.0.6_PROJECT_ARCHIVE.md`](VERSION_0.0.6_PROJECT_ARCHIVE.md) — Tabbed Starting Menu (`YOU` tab), Appearance (`.txt`) vs Metadata (`.json`), GODSEYE Observer & live descent.
- [`VERSION_0.0.6.1_PROJECT_ARCHIVE.md`](VERSION_0.0.6.1_PROJECT_ARCHIVE.md) — Chalkboard-green & clock-wood UI theme.
- [`VERSION_0.0.6.2_PROJECT_ARCHIVE.md`](VERSION_0.0.6.2_PROJECT_ARCHIVE.md) — World-first tabs, `100 → 1` capital slider, delete confirmations, backend river portals, and `1420×900` 3D windows.
- [`VERSION_0.0.7a_PROJECT_ARCHIVE.md`](VERSION_0.0.7a_PROJECT_ARCHIVE.md) — Pure optimization pass: zero-DLL C++20 `ParallelFor.h`, indexed globe mesh, GPU RGBA8 climate texture, O(1) geodesic picking, fast JSON, shader & GDScript speedups.
- [`VERSION_0.0.7b_PROJECT_ARCHIVE.md`](VERSION_0.0.7b_PROJECT_ARCHIVE.md) — Generic 100k-year nested-wave `PlanetClimateProfile`, Planet Editor 100k sawtooth strip & golden window, New Game climate seed + dice icon, session startup pre-bake cache, and Save v2 (`v2 (Planetary)`) with legacy `OLD v1` flagging.

### [`BLUE_SKY_2026_12_14/`](BLUE_SKY_2026_12_14/) — Research Dossiers, Audits, Mindmaps & Prototypes
- **`v0.0.7b_Capitalist_Architecture_Mindmap.html`** (and archived `v0.0.7`, `v4`, `v3` snapshots) — Interactive self-contained XMind-style architecture diagram (live on GitHub Pages at https://jjzero0.github.io/capitalist-03/).
- **`01_Codebase_Audit_And_Architecture_Notes/`** — Deep audit of `Project/` (`CODEBASE_HEALTH_AND_FOUR_WORLD_AUDIT.md`), four-world astrometry report, and C++20 SpaceEngine Cartesian state-vector Keplerian inverter (`SpaceEngineStateVectorReader.h` + tests).
- **`02_Epistemic_GODSEYE_Disguise_And_Social_Engine/`** — Three-tier epistemic social/disguise engine (`EpistemicSocialEngine.h`), CLI simulation, and generated chronicle/benchmarks.
- **`03_Million_Parcel_Real_Estate_And_CUDA_Land_Engine/`** — Sparse parcel engine (`SparseParcelEngine.h`) and CUDA benchmark source.
- **`08_Reading_Anthology_Stuff_To_Tell_You_Later/`** — Research essays:
  - [`01_ARCHAEOLOGY_OF_FIRST_GRANARIES_TOKENS_AND_PROTO_LEDGER_MONEY.md`](BLUE_SKY_2026_12_14/08_Reading_Anthology_Stuff_To_Tell_You_Later/01_ARCHAEOLOGY_OF_FIRST_GRANARIES_TOKENS_AND_PROTO_LEDGER_MONEY.md)
  - [`02_EPISTEMIC_AI_SECRETS_AND_INTRIGUE_IN_DEEP_SIMULATION_GAMES.md`](BLUE_SKY_2026_12_14/08_Reading_Anthology_Stuff_To_Tell_You_Later/02_EPISTEMIC_AI_SECRETS_AND_INTRIGUE_IN_DEEP_SIMULATION_GAMES.md)

### [`NEW_FOR_REVIEW_2026_10_24/`](NEW_FOR_REVIEW_2026_10_24/) — Verified C++/SIMD/GPU Modules & Technical Guides
- **`01_Money_Date_And_Formula_System/`** — Exact integer-cent formatter, strict decimal parser, recursive-descent formula evaluator, `dd/mm/yyyy` calendar utilities, GDScript drop-in, and tests.
- **`02_Daily_Simulation_And_Solvency_Engine/`** — 128-bit weighted multi-leg transactions, double-entry deposit accrual, 1-day solvency gate / day-2 bankruptcy, and tests.
- **`03_Region_Rename_And_Table_Readers/`** — Persistent region identity, rename audit log, table row readers, and editable table GDScript upgrade.
- **`05_Mini_Economy_Math_SoA_And_SIMD/`** —
  - [`01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/01_MATHEMATICAL_ECONOMICS_ENCYCLOPEDIA.md)
  - [`02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/02_SOA_AND_SIMD_ARCHITECTURE_GUIDE.md)
  - [`03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md`](NEW_FOR_REVIEW_2026_10_24/05_Mini_Economy_Math_SoA_And_SIMD/03_GAME_ECONOMY_CASE_STUDIES_AND_GPU_GUIDE.md)
  - `MiniEconomySoA_SIMD.h`, AVX2 benchmark, CUDA Driver API benchmark, D3D11 compute benchmark, Godot 4 Vulkan compute shader (`economy_compute_godot4.glsl`), and runner.
- **`06_Planet_Reader_And_Astrometry/`** — SpaceEngine `.sc` reader & astrometry script (`planet_reader.py`).
- **`07_Planet_Viewer_Godot/`** — Standalone Godot 4 planet viewer scene, camera, HUD, and tests.

### [`Project/`](Project/) — Godot 4.7 + Jenova C++ Source
- `project.godot`, `DOCS_PLANET_AND_TERRAIN_SYSTEM.md`, `TODO_IDEAS.txt`, Visual Studio / Jenova project files.
- `src/` — Core threading (`core/ParallelFor.h`), simulation core (`SimulationTypes.h`, `Calendar.h`, `Bank.*`, `Simulation.*`, `Persistence.h`, `SafeJson.h`), planetary globe (`GlobeClimate.h`, `GlobeNavGraph.h`, `PlanetBakeCache.h`, `PlanetRendererScript.cpp`, `PlanetRuntime.*`, `SCBodyReader.h`), region terrain & city grid packing (`Region/`), city parcel view (`City/`), and table UI backend (`ui/`).
- `UI/` — Menus (`MainMenu`, `PlanetEditor`, `CharacterEditor`, `load_list_box`), campaign/tutorial (`NeolithicEra`), components (`Table`, `Clock`, `Portrait`, `GlobeWindow`, `ClimateCycleStrip`, `OrbitCamera`), and shaders (`planet_surface.gdshader`, `eroded_terrain.gdshader`, `UniversalEdgePostProcess.gdshader`).
- `assets/portraits/` — CC0 1.0 *"Lorelei"* portrait parts by Lisa Wischofsky (schema derived from `@dicebear/lorelei`, MIT; see [`LICENSE_LORELEI.txt`](Project/assets/portraits/LICENSE_LORELEI.txt)).
- `assets/Clock_background.png` — UI texture referenced by `Clock.tscn`.

---

## What Is Excluded from This Snapshot
To keep this repository clean, lightweight, and readable:
- Engine binary (`godot.windows.editor.x86_64.exe`), compiled `.exe`/`.obj`/`.pdb` outputs, and `.vs/` / `.godot/` / `.jenova/` / `Jenova/` / `Symbols/` caches.
- Large planetary texture packs (`Project/assets/0.6 atm/`, ~1.25 GB). Point `PlanetFolder` at your local SpaceEngine export directory to load textures at runtime.
- Temporary sync/cache directories (`.tmp.driveupload/`, `editor_data/`), quarantined scratch folders, and standalone HTML sandbox builds.
- Local machine paths in docs/source were replaced with `<repo-root>` / `<PLANET_DATA_DIR>` placeholders, and `file:///` links were converted to relative repository links.