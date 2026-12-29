# Capitalist 03 — Version 0.0.6.2 Project Archive Notes

Snapshot date: `2026-12-29`
Previous archive: [VERSION_0.0.6.1_PROJECT_ARCHIVE.md](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/VERSION_0.0.6.1_PROJECT_ARCHIVE.md)
Latest live mindmap (`v0.0.7` timeline draft): [v0.0.7_Capitalist_Architecture_Mindmap.html](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/BLUE_SKY_2026_12_14/v0.0.7_Capitalist_Architecture_Mindmap.html)

## What Changed in v0.0.6.2

Pre-`v0.0.7` polish & backend cleanup release:

1. **Era-First Starting Menu Tabs** (`MainMenu.tscn`, `MainMenu.gd`, `SessionConfig.gd`):
   - `World & Date` is now **Tab 0** with default date **`01/01/12025`** (`12025 HE = 2025 CE`, matching `Calendar.h`).
   - `YOU` is now **Tab 1**.
   - `VersionLabel` bumped to **`Version 0.0.6.2`**.
2. **Scale-Free `STARTING CAPITAL (100 → 1)` Selector** (`CapitalRangeSlider.gd`, `CharacterEditor.gd`, `CharacterHudCard.gd`):
   - Replaced hardcoded `Balance` in Character Metadata with **`Fully Random`** + 4 toggleable tier bands (**`Billionaire 100–70`**, **`Millionaire 69–40`**, **`Middle Class 39–20`**, **`Poor 19–1`**) + reversed dual-handle range slider (**`100` on left → `1` on right**).
   - Samples by **real population probability weights** inside the selected range (`Poor ~80% · Mid ~19% · Mill ~1% · Bill <0.01%`), includes live `2025` log estimate & **`Test Roll`**, strictly `>= 0` (no negative wealth).
   - Metadata JSON stores `capital_mode`, `capital_min`, `capital_max` (legacy `balance_cents` presets still load safely).
3. **Delete Confirmation Popups** (`CharacterEditor.gd`):
   - Added **"Confirm Delete"** (`Delete` / `Cancel`) popups before deleting either Character Metadata (`.json`) or Appearance (`.txt`) files.
4. **Warning Cleanup (0 warnings, 0 behavior change)**:
   - `CapitalRangeSlider.gd` (removed unused `span`), `CharacterEditor.gd` (removed shadowing `PortraitCatalog` preload), `CharacterHudCard.gd` & `CityTerrainView.gd` (`@warning_ignore("integer_division")`).
5. **Proper Backend River-Portal Ownership (No Globe Window Coupling)**:
   - `SimulationTypes.h`: added `SavedRiverPortal`, `river_portals_baked`, `river_portals` on `RegionData`.
   - `PlanetRuntime.h` / `.cpp` & `PlanetRendererScript.cpp`: bakes border river portals straight onto `RegionData` on `activate_triangle_region()` / `activate_selected_region()`.
   - `Persistence.h`: serializes & reloads `river_portals_baked` + `river_portals` (backward-compatible).
   - `session_main.cpp`: added `resolve_region_portals()` preferring baked backend portals across all region/city river endpoints.
   - `GlobeWindow.gd`, `RegionTerrainPreview.gd`, `CityTerrainView.gd`: removed `planet_node` references & double-rebuild retry hack.
6. **Larger 3D Windows (`1420×900`)**:
   - Updated Globe (`session_main.cpp` hardcoded `900×600` fixed + `GlobeWindow.tscn`), Region (`RegionTerrainPreview.gd`), and City (`CityTerrainView.gd`) to **`1420×900`** (Globe positioned at `(215, 52)` between portrait card and Clock).
7. **Roadmap (`Project/TODO_IDEAS.txt`) & Mindmap**:
   - Logged **`v0.0.7 — GODSEYE Macro Globe Simulation`** (per-L2-triangle self-playing world sim).
   - Live GitHub Pages mindmap updated with the horizontal `Human Timeline · Holocene Era (HE)` strip (`Pretty Mode` / `True Scale`, `0–13000 HE` filter, Earth population estimates, unified `v0.0.x` dropdown replacing `Version Diff`).

## Verification
- Godot 4.7 headless: `verify_capital_range_and_tabs.gd` (**27/27 passed, `EXIT=0`**), `--check-only` on `GlobeWindow.gd` (`0`), `RegionTerrainPreview.gd` (`0`), `CityTerrainView.gd` (`0`).
- MSVC `/O2 /std:c++17`: `PlanetRuntime.cpp` (`0`), `Persistence.h` (`0`).
- Rebuild note: click **Rebuild Project** once in Godot 4.7 (`Open-Editor-4.7.bat`) to pick up the `session_main.cpp` / `SimulationTypes.h` / `PlanetRuntime` / `Persistence.h` / `PlanetRendererScript.cpp` changes.
