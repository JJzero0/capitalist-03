# CAPITALIST 03 — Deep Codebase Health Audit & Four-World Astrophysical Atlas

*Prepared during the 2026-12-14 Blue Sky R&D Expedition (`01_Codebase_Audit_And_Architecture_Notes/`)*  
*Note: Zero existing files in `Project/` were modified. All fixes below are isolated as exact file+line surgical patches alongside our compiled & verified C++20 reference header [`SpaceEngineStateVectorReader.h`](../../BLUE_SKY_2026_12_14/01_Codebase_Audit_And_Architecture_Notes/SpaceEngineStateVectorReader.h) (`26/26` assertions passing).*

---

## Part 1: Nine Concrete Bugs & Architectural Gaps Discovered in `Project/`

### 1. Save/Load Orbital & Tidal-Lock Amnesia (`Persistence.h` + `SessionConfig.gd`)
- **Where**:
  - [`SimulationTypes.h`](../../Project/src/simulation/SimulationTypes.h#L58-L61) added `orbital_period_days`, `orbital_eccentricity`, and `is_tidally_locked` to `PlanetConfig` on Oct 30.
  - [`Persistence.h`](../../Project/src/simulation/Persistence.h#L56-L123) (`planet_config_to_json()` and `json_to_planet_config()`, written Oct 25) **never serializes or deserializes those three fields**.
  - [`SessionConfig.gd`](../../Project/src/ui/SessionConfig.gd#L355-L403) (`sync_from_save_file()`) also omits `rotation_period_hours`, `orbital_period_days`, `orbital_eccentricity`, and `is_tidally_locked`.
- **Impact**: Saving and reloading a game on any non-Earth orbit or tidally locked world silently resets `is_tidally_locked = false`, `orbital_period_days = 365.25636`, and `orbital_eccentricity = 0.0167`.
- **Drop-in Fix for `Persistence.h`**:
  ```cpp
  // Inside planet_config_to_json():
  obj.set("orbital_period_days", json::Value::make_double(cfg.orbital_period_days));
  obj.set("orbital_eccentricity", json::Value::make_double(cfg.orbital_eccentricity));
  obj.set("is_tidally_locked", json::Value::make_bool(cfg.is_tidally_locked));

  // Inside json_to_planet_config():
  if (const auto* v = obj.find("orbital_period_days")) v->try_get_double(cfg.orbital_period_days);
  if (const auto* v = obj.find("orbital_eccentricity")) v->try_get_double(cfg.orbital_eccentricity);
  if (const auto* v = obj.find("is_tidally_locked")) v->try_get_bool(cfg.is_tidally_locked);
  ```

---

### 2. SpaceEngine `.sc` Cartesian State-Vector Blindspot (`SCBodyReader.h`)
- **Where**: [`SCBodyReader.h`](../../Project/src/globe/SCBodyReader.h#L385-L401) and [`PlanetRuntime.cpp`](../../Project/src/globe/PlanetRuntime.cpp#L327-L346).
- **Discovery**: Procedural SpaceEngine `.sc` exports (`0.6 atm` `A2`, `18 atm` `Planet 3`, `139 atm` `Planet 3a`) **do not contain `Orbit.Period` or `Orbit.Eccentricity`**. Instead, SpaceEngine exports Cartesian state vectors:
  - `Orbit.GravParam` = $G M_{\text{self}}$ in $\text{m}^3/\text{s}^2$
  - `Orbit.Position` = relative position $\mathbf{r}$ in **meters ($\text{m}$)**
  - `Orbit.Velocity` = relative velocity $\mathbf{v}$ in **meters per Julian day ($\text{m} / 86400\text{ s}$)**
  - `TidalLocked true` (note the `-ed` suffix!)
  - Multi-body `Barycenter` parent chains (e.g. `139 atm`'s `Planet "3a"` orbits `Barycenter "3"` alongside binary partner `Planet "3b"`, which in turn orbits the F2V star!).
- **Impact**: `SCBodyReader.h` currently drops all orbital parameters, causing `PlanetConfig` to fall back to Earth's `365.256d` year and `e = 0.0167` for every SpaceEngine planet! (Even `SessionConfig.gd` had guessed `A2` as `38h` rotation / `482d` year, whereas `A2`'s true `.sc` physics are **`13.357h` sidereal rotation** and **`198.943` Earth-day year** at `0.6609 AU`!).
- **Verified Solution**: [`SpaceEngineStateVectorReader.h`](../../BLUE_SKY_2026_12_14/01_Codebase_Audit_And_Architecture_Notes/SpaceEngineStateVectorReader.h) implements exact 3D vis-viva + eccentricity-vector + binary-barycenter state-vector Keplerian inversion in pure C++20.

---

### 3. Dead `columns` Array in `session_main.cpp::refresh_table_data` Causing 16 Blank Columns in `Regions` & Missing `Deposits`/`Maps`
- **Where**: [`session_main.cpp`](../../Project/UI/UI_session_specific/session_main.cpp#L367-L448) vs. [`TableData.h`](../../Project/src/ui/TableData.h#L12-L473) vs. [`RegionTableData.h`](../../Project/src/Region/RegionTableData.h#L11-L48).
- **Root Cause**:
  1. `refresh_table_data()` builds a local `Array columns;` via `add_column(...)` (lines 376–423) **but never calls `table->call("set_columns", columns)`** (line 447 only calls `set_rows`).
  2. Therefore `Table.gd` uses the codegen schema from `TableData.h::get_table_descriptions()`, where `"regions"` lists **19 raw struct fields** (`vertex_a`, `tangent_x`, `height_samples`, etc.) and **lacks `"name"` and `"samples"`**, whereas `build_region_rows()` only populates `{id, region_index, name, planet, triangle_id, samples, base_edge}`! Result: `NAME` is invisible and 16 of 19 columns render blank.
  3. Similarly, `TableData.h::build_entity_rows()` (line 419) forgets to populate `row["created_unix_time"]` even though column 3 of `"entities"` is `CREATED UNIX TIME`.
  4. `refresh_table_data()` has no `else if (category == "deposits")` or `else if (category == "maps")` branch, so selecting `Deposits` or `Maps` always shows 0 rows.

---

### 4. Seeded `"Eyeball World (Tidally Locked)"` Profile Fails Lookup & Drops Custom Orbit Fields
- **Where**: [`SessionConfig.gd`](../../Project/src/ui/SessionConfig.gd#L100-L115), [`background.gd`](../../Project/UI/background.gd#L40-L49), and [`session_main.cpp`](../../Project/UI/UI_session_specific/session_main.cpp#L1026-L1055).
- **Root Cause**:
  - `SessionConfig.gd` seeds `"Eyeball World (Tidally Locked)"` pointing to `folder = "res://assets/0.6 atm"` and `body_name = "Proxima b"`. That folder only contains `RS 0-8-6084306-569-1-6-224483-4959.sc` (which has no `"Proxima b"`).
  - Furthermore, `background.gd` only passes `(folder, body, sea_level, day, month, year)` to `apply_session_config()`, dropping `rotation_period_hours`, `orbital_period_days`, `orbital_eccentricity`, `is_tidally_locked`, and `planet_radius_km`.
  - When `load_planet_from_folder("res://assets/0.6 atm", "Proxima b")` fails on line 972, the game silently runs on default `A2` (`is_tidally_locked = false`).

---

### 5. Typing `0` Inside Any Desk `LineEdit` (e.g., Table Filter) Unintentionally Pauses the Game Clock
- **Where**: [`background.gd`](../../Project/UI/background.gd#L169-L174).
- **Root Cause**: `background.gd` binds `KEY_0` / `KEY_KP_0` inside `func _input(event: InputEvent)` instead of `_unhandled_key_input(event)`. In Godot 4's input pipeline, `_input()` executes **before** GUI `Control._gui_input()`. Because `Table.tscn` is a `Control` child of `SessionMain` in the main viewport, typing `"100"` or `"region-0"` in `TableFilter` triggers `stop_game_time()` on every `'0'` keystroke!
- **Drop-in Fix**: Move the `KEY_0` / `KEY_KP_0` check to `_unhandled_key_input(event)` and guard with:
  ```gdscript
  var focus_owner := get_viewport().gui_get_focus_owner()
  if focus_owner is LineEdit or focus_owner is TextEdit or focus_owner is SpinBox:
      return
  ```

---

### 6. Floating-Point Division in `Table.gd` Money Formatter (`float(value) / 100.0`)
- **Where**: [`Table.gd`](../../Project/UI/Components/Table.gd#L417-L420).
- **Root Cause**: `"$%.2f" % (float(value) / 100.0)` converts 64-bit integer cents to IEEE-754 double (`53-bit` significand, losing exact cent precision above `$90,071,992,547,409.92`) and formats negative numbers as `$-12.34` instead of `-$12.34`.
- **Drop-in Pure Integer Fix**:
  ```gdscript
  if (unit == "cents" or key.ends_with("_cents")) and value is int:
      var neg: bool = value < 0
      var abs_c: int = -value if neg else value
      return "%s$%d.%02d" % ["-" if neg else "", abs_c / 100, abs_c % 100]
  ```

---

### 7. Hidden Table Node Accumulation & Dangling `table_windows` Raw Pointers
- **Where**: [`session_main.cpp`](../../Project/UI/UI_session_specific/session_main.cpp#L57) (`static std::vector<Control*> table_windows;`) and [`Table.gd`](../../Project/UI/Components/Table.gd#L575-L585) (`_close_window()`).
- **Root Cause**: Closing a table calls `hide()`, never `queue_free()`, while every click on `open_entity_table()` / `open_regions_table()` / `open_cities_table()` spawns a brand-new `Table.tscn` instance and appends its raw `Control*` pointer to `table_windows` (which is never cleared across scene transitions to `MainMenu.tscn` and back).

---

### 8. `18 atm` & `139 atm` Planet Folders Blocked by Runtime TIFF Restriction
- **Where**: `<PLANET_DATA_DIR>\18 atm\surface_bump.tif` (`57.6 MB`) and `<PLANET_DATA_DIR>\139 atm\cylindrical\surface_bump.tif` (`46.8 MB`) vs. [`PlanetEditor.gd`](../../Project/UI/Menus/PlanetEditor.gd#L228).
- **Root Cause**: Godot 4's runtime `Image::load()` does not decode `.tif` / TIFF images, so `PlanetEditor.gd` explicitly skips `.tif`. Converting (non-destructively, keeping `.tif` untouched!) those two cylindrical bump maps to `.png` (or adding a tiny Win32 WIC `windowscodecs.dll` TIFF fallback in C++ `PlanetRendererScript.cpp`!) immediately unlocks both `18 atm` and `139 atm` inside `PlanetEditor` and `GlobeWindow`! *(In Track 06 of this Blue Sky package, we test our L2 Hydrology & Logistics Pathfinder directly across these worlds!)*

---

### 9. `PlanetRuntime.cpp::can_uncommit_sea_level()` Unconditionally Returns `true`
- **Where**: [`PlanetRuntime.cpp`](../../Project/src/globe/PlanetRuntime.cpp#L398-L401).
- **Root Cause**: `can_uncommit_sea_level()` currently contains `return true;` rather than `return active_regions().empty();`, leaving the C++ backend unguarded if any caller invokes `uncommit_sea_level()` after regions are settled.

---

## Part 2: Complete Four-World Astrophysical & Economic Logistics Atlas

Decoded directly from your 4 SpaceEngine `.sc` catalogs by [`test_sc_astrometry_and_audit.exe`](../../BLUE_SKY_2026_12_14/01_Codebase_Audit_And_Architecture_Notes/four_world_astrometry_output.txt) (`26/26` assertions passed):

| Metric | **1. Earth** (`Earth/`) | **2. Planet A2** (`0.6 atm/`) | **3. Planet 3** (`18 atm/`) | **4. Planet 3a** (`139 atm/`) |
| :--- | :---: | :---: | :---: | :---: |
| **Host Star** | Sun (`G2V`, $1.00\,L_\odot$) | Star A (`G6V`, $0.84\,L_\odot$, Binary w/ B) | Gaia DR3 2586... (`K8V`, $0.172\,L_\odot$) | Gaia DR3 1137... (`F2V`, $3.224\,L_\odot$) |
| **Radius / Mass** | $6,378\text{ km}$ / $1.00\,M_\oplus$ | **$9,089\text{ km}$** / **$3.49\,M_\oplus$** | $7,058\text{ km}$ / $1.38\,M_\oplus$ | $7,009\text{ km}$ / $1.30\,M_\oplus$ |
| **Surface Gravity ($g$)** | $1.000\,g$ | **$1.716\,g$** (Heavy!) | $1.130\,g$ | $1.077\,g$ |
| **L2 Regions (~100 km)** | ~120,000 triangles | **242,000 triangles** ($F=110$) | ~147,000 triangles | ~145,000 triangles |
| **Atm. Pressure / $\rho$** | $1.00\text{ atm}$ ($1.29\text{ kg/m}^3$) | $0.688\text{ atm}$ ($0.73\text{ kg/m}^3$) | **$18.61\text{ atm}$** ($20.1\text{ kg/m}^3$) | **$138.81\text{ atm}$** ($184.5\text{ kg/m}^3$) |
| **Aerodynamic Lift Index** | $1.06\times$ | **$0.35\times$** (Flight penalized!) | **$14.50\times$** (Airship paradise!) | **$139.90\times$** (Fluid-like air!) |
| **Semi-Major Axis ($a$)** | $1.0000\text{ AU}$ | $0.6609\text{ AU}$ | $0.4534\text{ AU}$ | $2.3116\text{ AU}$ |
| **Orbital Eccentricity ($e$)** | $0.0167$ | $0.0901$ | **$0.4228$** (Extreme!) | **$0.3370$** (High!) |
| **True Orbital Year** | $365.25\text{ d}$ | **$198.94\text{ Earth days}$** | **$133.29\text{ Earth days}$** | **$1,120.56\text{ Earth days}$** |
| **Rotation Regime** | Free Rotating | Free Rotating | Free Rotating | **Binary-Locked to `3b` ($170,004\text{ km}$)** |
| **Local Solar Day** | $24.00\text{ h}$ | **$13.39\text{ h}$** (`356.5` d/yr) | **$112.67\text{ h}$** (`28.4` d/yr) | **$164.64\text{ h}$** (`163.3` d/yr) |
| **Axial Tilt (Obliquity)** | $23.44^\circ$ | **$56.47^\circ$** (Extreme!) | $-3.51^\circ$ | $-0.59^\circ$ |
| **Perihelion / Aphelion Flux** | $1,408 / 1,317\text{ W/m}^2$ | $3,162 / 2,203\text{ W/m}^2$ | **$3,423 / 563\text{ W/m}^2$ ($6.1\times$!)** | **$1,868 / 459\text{ W/m}^2$ ($4.1\times$!)** |
| **SC Sea Level Datum** | `0.559` (calibrated) | `0.183` | `0.244` | `0.232` |

### Strategic Economic & Gameplay Implications of Your Four Worlds
1. **Planet A2 (`0.69 atm`, `1.72 g`, `56.5°` tilt)**:
   - Because $(\rho/\rho_\oplus)/g = 0.35$, aircraft require nearly $3\times$ the wing area or takeoff speed of Earth, while human/animal carry capacity (`NeolithicEra.gd`'s `240 kg` limit!) drops by $1/1.716 \approx 58\%$ (`140 kg`)! Heavy rail and coastal shipping lanes around A2's `7.8%` inland seas become hyper-strategic bottlenecks.
   - Its `56.47°` obliquity means polar latitudes receive *more* annual summer insolation than the equator, creating massive seasonal agricultural arbitrage between hemispheres over its rapid `198.9-day` year!
2. **Planet 3 (`18.6 atm`, $e = 0.423$, `112.7h` solar day)**:
   - Nearly zero axial tilt (`-3.51°`), yet orbital eccentricity $e = 0.4228$ causes **planet-wide simultaneous Eccentricity Seasons** ($3,423\text{ W/m}^2$ scorching 25-day perihelion summer vs. $563\text{ W/m}^2$ deep-freeze 75-day aphelion winter across *both* hemispheres at once — eliminating north-south seasonal crop arbitrage and making grain silos / cold-storage futures contracts mandatory for survival!).
   - At `14.5x` aerodynamic lift, early industrial dirigibles and heavy cargo aircraft outcompete mountain railroads!
3. **Planet 3a (`138.8 atm`, Binary-Locked to `3b`, `1,120.6d` year)**:
   - **Not** star-locked! Because `3a` is tidally locked to its Mars-sized partner planet `3b` (`6.82-day` circular mutual orbit), `3a` experiences a `164.6-hour` (~1 Earth week) solar day/night cycle (`82h` daylight, `82h` night), while `3b` hangs stationary forever in the sky of the sub-companion hemisphere (creating permanent tidal bulges and line-of-sight optical telegraph/radio relay geometry!).
   - With air density `184.5 kg/m³` ($140\times$ aero lift), wind loads on tall buildings are hurricane-force even at $4\text{ m/s}$ breezes (forcing squat, streamlined bunker architecture), while armored sky-barges float effortlessly!
