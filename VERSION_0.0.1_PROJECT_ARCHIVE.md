# Capitalist 03 - Version 0.0.1 Project Archive Notes

Snapshot date: 2026-08-30

Workspace root at time of snapshot:

`<repo-root>`

Archive target:

`<local-archives>\capitalist-03-v0.0.1-20260830`

Git state at time of inspection:

- Current branch: `master`
- Current HEAD: `c69e5aa Add project files.`
- Previous commit: `11a6d9e Add .gitattributes and .gitignore.`
- The repository was not clean. Version 0.0.1 is a filesystem snapshot of the current working tree, including current uncommitted project files and untracked project files.
- The archive copy intentionally excludes `.git`, `.tmp.driveupload`, and `editor_data/cache` because they are version-control internals, transient upload staging files, and editor cache thumbnails/import cache that do not define the game project itself.

## One Paragraph AI Summary

`capitalist-03` version 0.0.1 is an early Godot 4.6 and Jenova C++ hybrid prototype for a capitalist/economic simulation game. It contains a functional Godot shell scene, C++ simulation state, calendar/time controls, save/load scaffolding, a pause menu, a campaign/tutorial directive, a reusable data table UI, formula-enabled text inputs, and a major first version of a 3D planet/globe system based on a SpaceEngine planet named A2. The simulation core already models world state, entities, banks, deposits, transactions, money formatting, date math, and day advancement, but the deeper economy is still mostly structural. The globe system parses real SpaceEngine `.sc` data for A2, computes an L2 triangular geodesic grid with about 100 km target triangle side length, renders the planet as a selectable icosphere, supports camera orbit/zoom, click and Ctrl-click selection, double-click region activation confirmation, visual highlights, and region-candidate data with bump texture sampling. The project currently has strong foundations for time, UI shell, inspection tools, and planet-region selection, but still needs gameplay systems, persistence expansion, build-project cleanup, proper save data for entities/regions, transaction execution, bank interest processing, and production cleanup of generated/cache/vendor assets.

## Project Identity

The project is named `capitalist-03` in `Project/project.godot`.

It is a Godot project targeting Godot 4.6. It uses Jenova to integrate C++ script modules into Godot scenes. The codebase is therefore a hybrid of:

- GDScript files for UI behavior, menu glue, control wiring, global helper logic, camera behavior, and lightweight interaction scripts.
- C++ files under the Godot project for the simulation domain model and globe/planet runtime.
- Godot `.tscn` scene files for the main shell, clock, table, warp popup, menus, and globe window.
- Large planet art/data assets exported from or compatible with SpaceEngine.
- Standalone prototype tooling under `codex-files` for planet-grid experiments and texture preparation.

The main Godot scene is configured as:

- `Project/project.godot`
- `run/main_scene="uid://d0vbtwc7d7qwt"`
- That UID resolves to the main shell scene `Project/UI/background.tscn`.

The configured viewport size is:

- Width: `1920`
- Height: `1080`

The global autoload configured in `Project/project.godot` is:

- `LineEditFormulaParser="*uid://h4d2egiihrb1"`

This autoload points to the formula parser script that attaches expression-evaluation behavior to `LineEdit` nodes.

## Archive Scope

The v0.0.1 archive is intended to preserve the current useful working project state. It is not just a clean git export, because the current useful project contains many untracked files that are not yet committed.

Important content included in the snapshot:

- `Project/project.godot`, the Godot project configuration.
- `Project/UI`, including all current UI scenes and GDScript behavior.
- `Project/src/simulation`, including the C++ simulation core.
- `Project/src/globe`, including the C++ planet runtime and renderer scripts.
- `Project/assets`, including the clock art and the `0.6 atm` planet asset pack.
- `Project/.godot`, because the current local Godot import state may be useful for restoring the project exactly as it currently opens locally.
- `Project/.jenova`, because the current Jenova build output confirms the local build includes the newer C++ globe and session modules.
- `Project/Jenova`, because this appears to be the local Jenova package/tooling tree used by the project.
- Root launch/helper files such as `Open-Editor.bat`, `godot.windows.editor.x86_64.exe`, and the root DLL link/file entry.
- `codex-files`, including standalone planet grid tools, generated explainer pages, raw texture helpers, and Nodle documentation.

Known archive artifact:

- The root-level `Jenova.ImGui.x64.dll` entry is a symbolic link in the source folder.
- Its target is `<repo-root>\Project\Jenova\Packages\JenovaImGui-1.0.0\Jenova.ImGui.x64.dll`.
- That target does not currently exist in the source project.
- `robocopy` could not copy the broken reparse point as a valid link/file and left a zero-byte placeholder in the archive copy.
- Treat this as a pre-existing broken local link, not as a valid archived DLL.

Important content intentionally excluded from the archive:

- `.git`, because the archive is a copy of the working tree content, not a full git repository clone.
- `.tmp.driveupload`, because it contains many transient upload-staging files and many git status entries that do not appear to be part of the project source.
- `editor_data/cache`, because it contains generated editor thumbnails and cache files, not core project content.

## Current Top-Level Structure

The workspace root contains:

- `.gitattributes` and `.gitignore`, using a Visual Studio-oriented ignore baseline.
- `Project/`, the actual Godot/Jenova game project.
- `codex-files/`, helper/prototype files created around planet-grid research and processing.
- `editor_data/`, local Godot editor settings and export template data.
- `godot.windows.editor.x86_64.exe`, a local Godot editor executable.
- `Open-Editor.bat`, a simple launcher helper.
- `Jenova.ImGui.x64.dll`, present as a root-level entry.
- Several surface-diff preview/check files at root, apparently generated while inspecting planet texture edge behavior.

The `Project/` folder contains:

- `.godot/`, Godot generated import/cache data.
- `.jenova/`, Jenova generated C++ build/proxy/module output.
- `.blade/`, local project/editor support data.
- `.vs/`, Visual Studio local state.
- `assets/`, project media and SpaceEngine planet data.
- `Jenova/`, Jenova SDK/packages/tooling.
- `src/`, C++ source.
- `UI/`, scenes and UI scripts.
- `project.godot`, Godot project configuration.
- `Jenova.Framework.sln`, Visual Studio solution.
- `Jenova.Module.vcxproj`, Visual Studio project.
- `Nodle-v1.0-Beta-Windows-amd64.7z`, Nodle archive.
- `saves`, a JSON-like quicksave/example save file.

## Main Runtime Flow

The game boots through `Project/UI/background.tscn`.

That scene creates the main full-screen background shell named `Background`, gives it the GDScript `Project/UI/background.gd`, and instantiates:

- `SessionMain` from `Project/UI/UI_session_specific/Session_main.tscn`.
- `fpsdisplay`, a small performance/debug label.
- `WarpWindow`, initially hidden.

The background script adds itself to the group `app_shell`. Other scripts use that group to find the current live game shell and call methods such as `stop_game_time`, `initialize_session`, or `start_warp_days`.

The `SessionMain` scene uses the C++ Jenova script `Project/UI/UI_session_specific/session_main.cpp`. This is the bridge between the Godot UI and the C++ simulation/globe systems. On ready, it:

- Stores the root control node.
- Finds the clock node by exported `ClockNode`.
- Loads the reusable table scene from `res://UI/Components/Table.tscn`.
- Loads the globe window scene from `res://UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn`.
- Sets the simulation game time to `-61375624918`.
- Resets the scheduler.
- Updates the clock date label.
- Initializes the planet runtime from the campaign planet `.sc` file.

The campaign start Unix timestamp resolves through the project calendar algorithm to the displayed date:

- `30.01.0025`

The main C++ process loop in `session_main.cpp` has two modes:

- Normal scheduler mode, where it reads the currently selected clock speed from the clock UI and advances one game day when enough real time has passed.
- Warp mode, where it advances many days in one frame-budgeted loop until the requested warp is finished or canceled.

## Main UI Shell Features

The main shell currently provides these global user interactions:

- Press `0` or keypad `0` to stop game time.
- Press `Ctrl+S` to call the current save function.
- Press `Esc` once while warping to cancel the active warp.
- Press `Esc` twice within `0.75` seconds to open the pause menu.
- The pause menu stops game time before opening.
- The pause menu is layered above the main scene through a `CanvasLayer` with layer `100`.
- The pause menu is created lazily, then reused if already created.
- The warp window is hidden by default and shown when the clock emits `warp_requested`.

The current shell also includes an FPS/debug display. The FPS label tracks:

- Current frames rendered in the last second.
- Seconds since the label started processing.
- Maximum frame time seen during the current second.

The displayed debug text follows this structure:

- `<fps> FPS | <elapsed> sec | max <ms> ms`

## Clock And Time Controls

The clock is implemented by:

- Scene: `Project/UI/Components/Clock.tscn`
- Script: `Project/UI/Components/clock.gd`
- C++ scheduler: `Project/src/simulation/Scheduler.h`
- C++ date formatting: `Project/src/simulation/Calendar.h`

The clock UI contains:

- A textured clock background using `Project/assets/Clock_background.png`.
- An hour arm.
- A minute arm.
- A date label.
- A `Warp` button.
- Speed buttons with values `1`, `3`, `7`, `14`, `30`, plus a final `STOP` button.

The GDScript clock tracks `current_speed`. It emits:

- `speed_change_requested(new_speed: float)`
- `warp_requested`

The C++ session does not rely on the signal to advance time. Instead, the C++ process loop asks the clock for `get_current_speed()` every frame. The scheduler then decides when a game day should pass.

Clock arm behavior:

- The minute arm rotates by `speed * (360 / 60)` degrees per real second.
- The hour arm rotates at one-sixtieth of the minute-arm speed.
- When the speed is zero, the arms stop.

Date behavior:

- The C++ simulation stores the game date as a single Unix timestamp.
- `CalendarDate` converts that timestamp into day/month/year on demand.
- Negative Unix timestamps are supported using a civil-date algorithm that correctly handles negative day remainders.
- Dates are formatted as `dd.mm.yyyy`.

Scheduler behavior:

- If speed is less than or equal to zero, the scheduler resets.
- If speed is positive, speed means game days per real second.
- The scheduler stores the next real-time second at which a game day should advance.
- When speed changes, it resets the next-day timer so time does not jump unexpectedly.
- The current scheduler advances at most one day per `tick` call.

## Warp System

The warp system lets the user advance a chosen number of game days faster than the normal clock-speed scheduler.

Warp UI:

- Scene: `Project/UI/Components/WarpWindow.tscn`
- Script: `Project/UI/Components/WarpWindow.gd`
- The window has a `DaysInput` line edit, a `Confirm` button, and a `Cancel` button.
- The clock's `Warp` button emits `warp_requested`.
- The background script listens for that signal and shows the warp window.

Warp flow:

- The user enters a number of days.
- The confirm button parses the number with `to_int()`.
- Values less than or equal to zero are ignored.
- The active shell is found through the `app_shell` group.
- `background.start_warp_days(days)` forwards the request to the C++ session.
- The C++ session stops the normal clock speed before starting warp.
- The C++ session resets the scheduler before starting warp.
- The C++ session sets `warp_active=true` and stores `warp_days_remaining`.

Warp processing:

- The C++ process loop prioritizes warp over normal scheduler time.
- The loop advances days until either the requested days are consumed or a frame time budget is reached.
- The frame budget constant is `0.008` seconds.
- The clock date display is updated after one or more days advance.
- When warp finishes, the session clears the warp state, resets remaining days to zero, stops clock speed, and resets the scheduler again.

Warp cancellation:

- Pressing `Esc` during warp calls `cancel_warp`.
- Canceling clears `warp_active`, sets remaining days to zero, stops clock speed, resets the scheduler, and updates the clock date.
- The warp popup is hidden after cancellation.

## Pause Menu And Main Menu

The pause/menu system is implemented by:

- Scene: `Project/UI/Menus/Menu.tscn`
- Scripts:
  - `Project/UI/Menus/continue_button.gd`
  - `Project/UI/Menus/load_game_session.gd`
  - `Project/UI/Menus/load_execute.gd`
  - `Project/UI/Menus/load_list_box.gd`
  - `Project/UI/Menus/loadables_list.gd`
  - `Project/UI/Menus/start_tutorial_button.gd`
  - `Project/UI/Menus/exit_button.gd`

The pause menu currently contains:

- Main title label: `Main menu`
- `Continue`
- `New game`
- `Campaign/Tutorial`
- `Load game`
- `Settings`
- `Exit to Desktop`

Implemented menu actions:

- `Continue` hides the menu control.
- `Campaign/Tutorial` opens a directive dialog and begins the initial tutorial flow.
- `Load game` opens a load-session picker.
- `Exit to Desktop` calls `get_tree().quit()`.

Placeholder or not-yet-wired menu actions:

- `New game` has no script behavior currently visible.
- `Settings` has no script behavior currently visible.

The load-session UI:

- Scene: `Project/UI/Menus/loadables_list.tscn`
- Opens a `Window` titled `Load session`.
- Contains a scrollable `VBoxContainer` list.
- Lists `.json` files from `user://saves/`.
- Creates one toggle button per save.
- Tracks selection using a `ButtonGroup`.
- The load button builds a path as `user://saves/<selected>.json`.
- It finds the active shell through the `app_shell` group.
- It calls `initialize_session(json_path)` on the active shell.
- If loading succeeds, the loadables window frees itself.
- Closing the load window returns to the pause menu if the original menu is still present.

## Campaign/Tutorial Directive

The first tutorial/campaign interaction is implemented by `Project/UI/Menus/start_tutorial_button.gd`.

When the `Campaign/Tutorial` button is pressed:

- An `AcceptDialog` is created.
- The title is `MINISTRY OF AGRARIAN EXPANSION`.
- The dialog is exclusive and sized to about `600x800`.
- A scroll container and label are created in code.
- The directive text is revealed using a typewriter effect.
- The OK button is renamed to `Begin Expedition`.
- The OK button starts disabled.
- Once all text has been revealed, the button becomes enabled.

The directive content says the player is receiving `FRONTIER AGRARIAN SURVEY DIRECTIVE 01` from the `Ministry of Agrarian Expansion`, assigned to `Expedition Group 7`.

The initial mission fiction currently states:

- Establish a temporary survey camp beyond the eastern farmland boundary.
- Inventory assigned personnel and supplies.
- Confirm local soil and water conditions.
- Submit a preliminary agrarian potential report within 30 days.
- Assigned personnel: 5.
- Food supply: 30 days.
- Equipment status: limited.
- Failure to provide useful findings may cancel further supply deliveries.

Reveal behavior:

- Base reveal speed is `60` characters per second.
- First left click speeds reveal by a multiplier of `3`.
- Second left click immediately reveals all text.
- Once complete, `Begin Expedition` becomes available.

When the tutorial begins:

- The script finds the active `app_shell`.
- It calls `stop_game_time`.
- It hides the owner menu control.
- It closes/frees the dialog.

At v0.0.1, the tutorial starts and displays narrative setup, but it does not yet create people, supplies, camp state, survey objectives, or mission timers inside the simulation model.

## Reusable Data Table

The reusable table is one of the more complete UI components in v0.0.1.

Files:

- Scene: `Project/UI/Components/Table.tscn`
- Script: `Project/UI/Components/Table.gd`
- Popup helper: `Project/UI/Components/TwoValuePopup.tscn`
- Popup script: `Project/UI/Components/TwoValuePopup.gd`
- Session table button: `Project/UI/UI_session_specific/table_button.gd`

The table is a movable and resizable floating control. It uses a Godot `Tree` node for tabular data.

Default table columns:

- `id`, displayed as `ID`, width `180`.
- `type`, displayed as `TYPE`, width `110`.
- `balance_cents`, displayed as `BALANCE`, width `130`.
- `active`, displayed as `ACTIVE`, width `80`.

Signals exposed by the table:

- `refresh_requested`
- `row_selected(row: Dictionary)`
- `row_activated(row: Dictionary)`

Public table methods:

- `set_columns(new_columns: Array)`
- `set_rows(new_rows: Array)`
- `upsert_row(row: Dictionary)`
- `remove_row(id: String)`
- `clear_rows()`
- `get_selected_row() -> Dictionary`
- `refresh()`

Filtering:

- The table creates a `LineEdit` dynamically inside `Filter_placeholder`.
- The filter has placeholder text `Filter`.
- The filter has a clear button.
- Filtering updates live on `text_changed`.
- Filtering checks all configured columns for a case-insensitive substring match.

Sorting:

- Clicking a column title sorts by that column.
- Clicking the same column again flips ascending/descending order.
- The active sort column gets `^` or `v` appended to the header title.
- Numeric values are compared numerically.
- Other values are compared as lower-case strings.
- Ties fall back to `id`.

Rendering:

- Every row is a `Dictionary`.
- Each `TreeItem` stores its full row dictionary as metadata in column 0.
- Fields ending in `_cents` are formatted as dollars with two decimals.
- Boolean values are displayed as `yes` or `no`.
- Numeric/cents columns are right aligned.
- Boolean columns are center aligned.
- The footer label shows `Elements (shown/total): <visible>/<total>`.

Window movement:

- Left-dragging the moving panel moves the table.
- Releasing the left mouse button or losing the pressed state stops dragging.

Window resizing:

- Left-dragging the resize handle changes the table size.
- Releasing the left mouse button or losing the pressed state stops resizing.

Exact coordinate/size popups:

- Right-clicking the moving panel opens a two-value popup for exact X/Y position.
- Right-clicking the resize handle opens a two-value popup for exact X/Y size.
- The same reusable `TwoValuePopup` scene is used for both.
- The popup supports regular numbers and formula inputs that start with `=`.
- Example formulas such as `=300+50` can be evaluated by Godot's `Expression`.

Table session integration:

- `table_button.gd` finds a parent with method `open_entity_table`.
- `session_main.cpp` implements `open_entity_table`.
- `open_entity_table` builds entity rows from the C++ simulation world and calls `set_rows` on a spawned table.
- Spawned tables are placed with a slight offset based on a spawn counter.
- The C++ session tracks table window pointers in `table_windows`.

At v0.0.1, the entity table can display data already present in `sim.world.entities`, but there is no visible UI yet for creating/editing entities from the table.

## Formula Input System

The global formula input system is implemented by:

- `Project/UI/LineEditFormulaParser.gd`

It is registered as a Godot autoload in `Project/project.godot`.

Behavior:

- On ready, it recursively scans the tree from `get_tree().root`.
- It connects to every `LineEdit` it finds.
- It listens for future node additions and connects newly added `LineEdit` nodes too.
- It avoids double-connecting by checking a `_formula_connected` metadata flag.
- On `text_submitted`, if the text starts with `=`, it parses the rest as a Godot `Expression`.
- If the expression parses and executes successfully, the input text is replaced with the result.
- If the result is a float that is approximately an integer, it writes the integer form.
- Invalid formulas are ignored without changing the input.

Some local controls opt out from the global parser by setting the same metadata flag themselves. `TwoValuePopup.gd` does this because it has its own formula-evaluation and focus flow.

## Simulation Core

The C++ simulation model is under:

- `Project/src/simulation`

Important files:

- `SimulationTypes.h`
- `Simulation.h`
- `Simulation.cpp`
- `Bank.h`
- `Bank.cpp`
- `Calendar.h`
- `Scheduler.h`
- `Money.h`
- `IDGeneration.h`
- `Persistence.h`
- `SaveManager.h`
- `Real_estate.cpp`

The simulation namespace is:

- `capitalist`

### World State

`WorldState` currently stores:

- `WorldMetadata metadata`
- `CalendarDate game_date`
- `MapState map`
- `EntityStore entities`
- `BankStore banks`
- `DepositStore deposits`
- `TransactionStore transactions`

`WorldMetadata` currently stores:

- `seed`
- `created_unix_time`
- `last_saved_unix_time`

`MapState` currently exists as an empty struct. It is a placeholder for later map/world-state data.

### Stable IDs And Stores

The simulation has moved from direct vector indices toward generational handles.

Implemented handle structs:

- `EntityId`
- `DepositId`
- `TransactionId`

Each handle has:

- `slot`
- `generation`

Invalid IDs use generation `0` by convention.

The stores maintain:

- Dense arrays for current data.
- `slot_to_index` mappings.
- `index_to_slot` mappings.
- `generations`.
- Free slot lists.
- Free dense-index lists.

This design allows the simulation to reuse storage while rejecting stale handles. If an object is deactivated and later the slot is reused, the generation changes. Old handles no longer resolve.

### Entity Store

`EntityStore` stores:

- Public string IDs.
- Entity types.
- Creation Unix times.
- Balances in cents.
- Active flags as `std::uint8_t`.
- A map from public ID string to `EntityId`.
- Slot/index/generation bookkeeping.

Entity types currently include:

- `Individual`
- `Company`

Implemented entity behavior in `Simulation`:

- `set_game_unix_time`
- `advance_game_day`
- `advance_game_days`
- `create_entity`
- `deactivate_entity`
- `deactivate_entity_by_public_id`
- `find_entity`
- `resolve_entity_index`
- `find_entity_index`

Important entity rules:

- Empty public IDs are rejected.
- Public IDs are reserved forever, even after deactivation.
- Duplicate public IDs are rejected.
- Deactivating an entity marks it inactive and returns its slot/index to free lists.
- Resolving an entity validates generation, slot range, dense index range, index-to-slot consistency, and active state.

### Bank And Deposit System

Bank/deposit code is under:

- `Project/src/simulation/Bank.h`
- `Project/src/simulation/Bank.cpp`

`BankStore` stores:

- Bank entity IDs.
- Deposit interest rates in basis points.

Implemented bank behavior:

- `is_bank_entity`
- `add_bank_role`
- `remove_bank_role`

Bank rules:

- A bank role can only be added to a valid active entity.
- Only `Company` entities can become banks.
- The same entity cannot be added as a bank twice.
- Removing a bank role uses swap-with-last removal for compact arrays.

`Deposit` stores:

- Its own `DepositId`.
- Public string ID.
- Depositor entity ID.
- Holder/bank entity ID.
- Principal cents.
- Interest rate in basis points.
- Created Unix time.
- Maturity Unix time.
- Active flag.
- Compounding flag.

Implemented deposit behavior:

- `create_deposit`
- `close_deposit`
- `find_deposit`
- `find_deposit_index`

Deposit rules:

- Empty public IDs are rejected.
- Duplicate public deposit IDs are rejected and reserved forever.
- Principal must be greater than zero.
- Depositor must be a valid active entity.
- Bank entity must be a valid active entity.
- Holder entity must already have a bank role.
- Closing a deposit marks it inactive and returns its slot/index to free lists.

At v0.0.1, deposits are modeled and can be created/closed by C++ calls, but daily interest accrual, maturity processing, compounding behavior, and UI management are not implemented yet.

### Transaction Skeleton

Transaction data structures exist in `SimulationTypes.h`.

`TransactionStatus` values:

- `Pending`
- `Executed`
- `Cancelled`

`TransactionLeg` stores:

- `EntityId entity`
- `weight`
- `resolved_cents`

`TransactionOrder` stores:

- Its own `TransactionId`.
- Public string ID.
- Total amount in cents.
- Created Unix time.
- Execute Unix time.
- Executed Unix time.
- From legs.
- To legs.
- Status.

`TransactionStore` stores:

- Transaction orders.
- Public ID map.
- Slot/index/generation/free-list bookkeeping.

At v0.0.1, transaction execution is not implemented. The simulation day advancement function has TODOs for daily systems, transaction execution, and solvency/bankruptcy checks.

### Money

Money handling is implemented in:

- `Project/src/simulation/Money.h`

The `Money` class stores a value as signed cents.

Implemented behavior:

- Construct from zero or from cents.
- Get/set cents.
- Get whole-dollar value.
- Parse integer-dollar strings into cents.
- Parse integer-cent strings.
- Reject invalid characters.
- Optionally reject negative values.
- Check int64 overflow when parsing and multiplying dollars by 100.
- Format as a string like `$1 234.56`.
- Negative values format like `-$1 234.56`.

The formatter uses spaces as thousands separators.

At v0.0.1, the money type does not parse decimal dollar strings such as `12.34`; it intentionally accepts integer dollar or integer cent input through separate methods.

### Calendar

Calendar code is implemented in:

- `Project/src/simulation/Calendar.h`

The calendar is based on a single `std::int64_t unix_time` field.

Implemented behavior:

- Split Unix seconds into days and seconds-of-day.
- Correctly handle negative Unix timestamps by adjusting negative remainders.
- Convert days since Unix epoch to civil day/month/year using an efficient algorithm.
- Get day, month, and year on demand.
- Advance by one day.
- Advance by N days in a loop.
- Format as `dd.mm.yyyy`.

At v0.0.1, date formatting is intentionally simple and only emits day/month/year. It does not display time-of-day.

### Save/Load Persistence

Persistence code is implemented in:

- `Project/src/simulation/Persistence.h`
- `Project/src/simulation/SaveManager.h`

The current save format is JSON.

`world_to_dictionary` writes:

- `save_version = 1`
- `world.game_unix_time`

`dictionary_to_world` reads:

- Required `world`
- Required `game_unix_time`

Save behavior:

- Save path defaults to `user://saves/quicksave.json`.
- The save directory is created recursively if missing.
- The file is written through Godot `FileAccess`.
- JSON is stringified with tabs.

Load behavior:

- Fails if the file does not exist.
- Reads the file through Godot `FileAccess`.
- Parses it with Godot `JSON`.
- Requires the parsed root to be a dictionary.
- Resets `out_world` to a fresh `WorldState`.
- Restores only the game date at the moment.
- On successful load, updates the `SaveManager` current path.

At v0.0.1, persistence does not yet save entities, banks, deposits, transactions, map state, planet region selections, active regions, tutorial progress, or UI layout.

## Globe And Planet System

The globe/planet system is the largest new subsystem in this snapshot.

Files:

- `Project/src/globe/SCBodyReader.h`
- `Project/src/globe/PlanetRuntime.h`
- `Project/src/globe/PlanetRuntime.cpp`
- `Project/src/globe/PlanetRendererScript.cpp`
- `Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn`
- `Project/UI/Components/Maps_scenes/Globe_scenes/Globe_3D_view.tscn`
- `Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd`
- `Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd`
- `Project/UI/Components/Maps_scenes/Globe_scenes/StarField.gd`
- `Project/UI/UI_session_specific/maps_selection.gd`

### Campaign Planet Data

The runtime currently uses one campaign planet:

- Body name: `A2`
- Source file: `Project/assets/0.6 atm/RS 0-8-6084306-569-1-6-224483-4959.sc`
- Bump texture path: `res://assets/0.6 atm/surface_bump.png`
- Target L2 triangle side: `100.0` km

The C++ session currently has an absolute source path hardcoded:

`<repo-root>/Project/assets/0.6 atm/RS 0-8-6084306-569-1-6-224483-4959.sc`

This is fine for the current machine, but should eventually become a Godot resource path or a configurable data path if the project moves to another machine.

The SpaceEngine body `Planet "A2"` currently has these important parsed values:

- Parent body: `A`
- Class: `Terra`
- Mass: `3.48723602` Earth masses
- Radius: `9088.99805` km
- Rotation period: `13.3567549` hours
- Obliquity: `56.4651029` degrees
- Organic multicellular life exists in the source file.
- Life biome: `Marine/Terrestrial`
- Surface sea level parameter: `0.183`
- Surface humidity parameter: `0.748`
- Atmosphere model: `Earth`
- Atmosphere density: `0.73108381` Earth
- Atmosphere pressure: `0.688305616` Earth
- Ocean depth parameter: `2.78`
- Cloud coverage parameter: `0.111`
- Rings exist in the SpaceEngine script with inner radius `1.34e+04` km and outer radius `3.28e+04` km.

Important planet assets currently present:

- `surface_bump.png`, about 488 MB.
- `surface_bump.tif`, about 310 MB.
- `surface_diff.png`, about 140 MB.
- `surface_diff.tif`, about 201 MB.
- `surface_norm.tif`, about 89 MB.
- `surface_spec.tif`, about 16 MB.
- `surface_glow.tif`, small glow texture.
- `mosaic00000.jpg` and `mosaic00000.tif`.
- `0.6 atm sphere.blend` and import files.
- The `.sc` system/body definition file.

### SpaceEngine `.sc` Parser

The parser is implemented in `SCBodyReader.h`.

It can:

- Read a text file into a string.
- Strip `//` comments.
- Trim whitespace.
- Split lines.
- Detect supported body headers.
- Supported body types are currently `Planet`, `Moon`, `DwarfPlanet`, and `Asteroid`.
- Extract the block for a named body.
- Parse nested sections into dot-path keys like `Atmosphere.Pressure`.
- Parse strings with quotes removed.
- Parse doubles with fallback values.
- Detect whether a key exists.

It outputs a `BodyInfo` struct containing:

- Object type.
- Name.
- Parent body.
- Body class.
- Radius.
- Mass.
- Rotation period.
- Obliquity.
- Atmosphere pressure.
- Atmosphere density.
- Surface sea level.
- Surface humidity.
- Flags for atmosphere, ocean, and life.
- A `found` flag.

The parser marks atmosphere/ocean as present unless `NoAtmosphere` or `NoOcean` is found. It marks life as present if life keys such as `Life.Class`, `Life.Type`, or `Life.Biome` are found.

### Planet Runtime State

The runtime is implemented by `PlanetRuntime.h` and `PlanetRuntime.cpp`.

Important structs:

- `Vec3`
- `TriangleIndex`
- `IcoSphereGrid`
- `PlanetConfig`
- `PlanetMeshStats`
- `TriangleRegionSample`
- `RegionCandidate`
- `PlanetRuntimeState`

`PlanetConfig` stores:

- Body identity and class data.
- Radius.
- Target L2 side length.
- Mass, rotation, obliquity, atmosphere, surface parameters.
- Atmosphere/ocean/life flags.
- Bump texture path.

`PlanetMeshStats` stores:

- Planet surface area.
- Target flat-equilateral triangle area.
- Ideal triangle count.
- Selected icosphere frequency.
- Actual triangle count.

For A2 with target 100 km side length, the expected target from the prototype README is frequency around `110`, producing:

- `121002` vertices
- `242000` triangles

The runtime formula currently uses `ceil(sqrt(ideal_triangle_count / 20.0))`, which can select the frequency at or above the required density.

The runtime caches the generated L2 grid so it does not rebuild the mesh every time a component asks for it.

Changing the current planet config clears:

- Cached grid.
- Selected triangle IDs.
- Selected region candidate.
- Active region list.
- Selection revision counter increments.

### Icosphere L2 Grid

The L2 grid generation:

- Starts with a base icosahedron.
- Normalizes all base vertices to the planet radius.
- Subdivides each triangular face by frequency.
- Uses barycentric interpolation across each base face.
- Normalizes generated points back to the planet radius.
- Deduplicates shared vertices through quantized vertex keys.
- Produces dense arrays of vertices and triangle indices.

The grid is in kilometers from the planet center.

This gives the project a planet-scale triangular grid suitable for later map/region gameplay. Each triangle can become a candidate region for settlement, surveying, resource ownership, terrain analysis, or economic control.

### Selection State And Active Regions

The runtime tracks:

- Selected L2 triangle IDs.
- A revision counter for selection changes.
- One selected region candidate.
- A vector of active regions.

Selection functions:

- `selected_l2_triangle_revision`
- `selected_l2_triangle_ids`
- `is_l2_triangle_selected`
- `clear_l2_triangle_selection`
- `set_single_l2_triangle_selection`
- `toggle_l2_triangle_selection`

Region functions:

- `is_valid_region_candidate`
- `set_selected_region_candidate`
- `selected_region_candidate`
- `find_active_region_index`
- `activate_region_candidate`
- `activate_selected_region_candidate`
- `active_regions`

Active region behavior:

- A valid region candidate must have a non-negative triangle ID and a non-empty body name.
- Activating a candidate replaces the existing active region if the same body name and triangle ID already exist.
- Otherwise, it appends the candidate to the active region vector.

At v0.0.1, active regions exist in memory only. They are not saved to JSON yet.

### Planet Renderer

The planet renderer is implemented in `Project/src/globe/PlanetRendererScript.cpp` and attached to the `Planet` `MeshInstance3D` node in `Globe_3D_view.tscn`.

On ready, the renderer:

- Registers the planet view for future highlight refreshes.
- Gets the current planet config and current L2 grid.
- Builds Godot packed arrays for render vertices, normals, UVs, edge vertices, and edge indices.
- Emits one render triangle per L2 triangle.
- Emits a line surface for triangle boundaries.
- Creates a dynamic third surface reserved for a selected triangle highlight.
- Loads the configured bump texture.
- Stores texture width and height globally for region sampling.
- Gets the image behind the texture.
- Decompresses it if needed.
- Applies the texture to the planet material.
- Configures roughness, two-sided culling, texture repeat, and mipmapped linear filtering.
- Adds a pink/magenta unshaded edge material for grid lines.
- Adds a white unshaded material for highlight geometry.
- Assigns the generated `ArrayMesh` to the planet.
- Prints build statistics through Jenova output.

UV behavior:

- `sphere_uv` maps normalized 3D position to longitude/latitude UV space.
- `fix_triangle_uv_seam` detects triangles crossing the horizontal UV wrap and shifts low U values by +1 when needed.
- Texture repeat is enabled so seam-adjusted U values render correctly.

Highlight behavior:

- Selected highlight vertices are lifted above the planet surface.
- An additional node named `SelectionHighlight` can be created under each registered planet.
- The renderer can refresh selection highlights across all registered globe views.
- C++ also reserves a dynamic mesh surface for highlight updates.

Picking behavior:

- `select_triangle_from_ray` takes a ray origin and direction.
- It intersects the ray with a sphere using the current planet radius.
- It rejects rays that miss or hit only behind the camera.
- It finds the nearest L2 triangle by comparing triangle center direction with the hit surface direction.
- Without Ctrl pressed, it selects a single triangle.
- With Ctrl pressed, it toggles the triangle in the selection list.
- It builds a `RegionCandidate` for the selected triangle.
- It stores that candidate as the selected region candidate.
- It prints a summary of the candidate.

### Region Candidate Data

`RegionCandidate` stores:

- Body name.
- Triangle ID.
- Vertex IDs.
- Planet-space vertex positions in kilometers.
- Center vector.
- Normal.
- Local tangent X and tangent Y.
- Center latitude and longitude in degrees.
- Average bump height.
- A vector of `TriangleRegionSample` values.

For each selected triangle, the renderer derives:

- Triangle vertices.
- Center direction.
- Outward-facing normal.
- Tangent basis.
- Center latitude and longitude.
- UV-space triangle coverage.
- Texture pixel bounding box.
- Barycentric coordinates for texture pixels inside the triangle.
- Local X/Y coordinates in kilometers for samples.
- Bump height sampled from the bump texture.
- Average bump height across stored samples.

This is a major foundation for later terrain-aware economic gameplay. It means the game can eventually know which texture pixels belong to a selected triangular region and can derive local terrain/environment data for that region.

### Globe Window

The globe window is implemented by:

- `Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn`
- `Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.gd`

The window:

- Is a Godot `Window` titled `GLOBE`.
- Defaults to size `900x600`.
- Contains a `SubViewportContainer`.
- Contains a `SubViewport` with its own 3D world.
- Instantiates `Globe_3D_view.tscn` inside the subviewport.

`session_main.cpp` can spawn globe windows:

- It loads the globe window scene on ready.
- `open_globe_window` instantiates it.
- It casts it to `Window`.
- It adds it to the root UI.
- It sets title, size, and an offset position.
- It calls `popup`.
- It increments a spawn counter so multiple globe windows do not exactly overlap.

The maps selector:

- `Project/UI/UI_session_specific/maps_selection.gd`
- An `OptionButton` with items `MAPS`, `GLOBE`, `REGION`, and `MAP`.
- Selecting `GLOBE` resets the option back to `MAPS`.
- It finds a parent with `open_globe_window`.
- It calls `open_globe_window`.

### Orbit Camera

The globe camera is implemented by:

- `Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd`

Camera behavior:

- Exports a target `Node3D`.
- Exports a directional light.
- Tracks yaw, pitch, and distance.
- Starts at distance `22000.0`.
- Minimum distance is `10000.0`.
- Maximum distance is `100000.0`.
- Left mouse drag orbits around the planet.
- Mouse wheel zooms in/out.
- Pitch is clamped between about `-89` and `89` degrees.
- Camera always looks at the target center.
- Directional light is recalculated from the camera direction with configurable side/vertical angle blending.

Selection behavior from camera:

- On left press, it starts tracking drag distance and whether Ctrl is pressed.
- On left release, if movement was within `4` pixels and release was not suppressed, it selects the triangle under the cursor.
- On double-click, it selects at the cursor and then asks the globe window to request region activation.
- Ctrl-click extends/toggles visual selection.

Visual triangle cache:

- The camera reads the planet mesh surface arrays.
- It stores render vertices and one normalized center per visual triangle.
- It reuses this cache until the mesh changes.
- It performs its own sphere-ray hit test and nearest-center lookup.

Visual highlights:

- The camera maintains `visual_selected_triangle_ids` as a static array.
- Single selection replaces the list.
- Ctrl selection toggles membership.
- The most recently selected triangle is highlighted in white.
- Prior selected triangles are highlighted in gray.
- Highlights are drawn as separate `MeshInstance3D` children.
- Highlight mesh vertices are lifted slightly above source triangle vertices.
- Highlight materials are unshaded, two-sided, high priority, and no-depth-test.

Activation:

- Double-click calls `request_activate_region`.
- The request walks upward until it finds a node with `request_activate_region`.
- `GlobeWindow.gd` receives the request.
- It opens a `ConfirmationDialog`.
- The dialog title is `Activate region?`.
- The OK button text is `Activate`.
- If a triangle ID is known, the dialog text includes `Activate L2 triangle <id> as a region?`
- On confirmation, it calls `activate_triangle_region(triangle_id)` on the planet if available.
- Otherwise it can call `activate_selected_region`.

### Star Field

The globe scene has a lightweight generated star field:

- `Project/UI/Components/Maps_scenes/Globe_scenes/StarField.gd`

It creates:

- A small `SphereMesh` for stars.
- An unshaded emissive white material.
- A `MultiMesh`.
- Default star count: `800`.
- Default local radius: `80.0`, overridden in the scene to `80000.0`.
- Random normalized directions and distances between `65%` and `100%` of the radius.

This gives the globe window a spatial backdrop without hand-authored star assets.

## Standalone Planet Tooling In `codex-files`

The `codex-files` folder contains supporting work from planet-grid development.

Important files:

- `planet_l2_grid.cpp`
- `planet_l2_grid_README.md`
- `build_planet_l2_grid.ps1`
- `prepare-surface-raw.py`
- `surface_diff_16384x8192.rgb`
- `checker_labelled_4096x2048.rgb`
- `checker-labelled-4096x2048.png`
- `dymaxion-tiling-explainer.html`
- `dymaxion-flat-tiling-map.html`
- `Nodle-v1.0-Beta-Windows-amd64.7z`
- `nodle-docs/doc_classes/*.xml`

The standalone `planet_l2_grid.cpp` prototype can:

- Parse command line arguments.
- Read a SpaceEngine `.sc` file.
- Extract a named `Planet` block.
- Parse nested fields.
- Select a geodesic frequency from a target triangle side length.
- Build an icosphere-frequency mesh.
- Compute edge stats.
- Write summary JSON.
- Write vertices CSV.
- Write triangles CSV.
- Optionally write an OBJ mesh.

The README documents expected A2 behavior:

- With target side `100 km`, expected frequency is `110`.
- Expected vertices: `121002`.
- Expected triangles: `242000`.

The build script tries compilers in this order:

- `clang++`
- `g++`
- `cl`

The texture preparation script:

- Uses Python and PIL.
- Expects a 16384x8192 source texture.
- Converts a source TIF to raw RGB bytes.
- Writes `surface_diff_16384x8192.rgb`.
- Processes in row chunks to avoid loading/writing inefficiently.
- Checks the final expected byte count.

The two HTML files are explanatory/prototype visualization artifacts for dymaxion or flat triangular tiling ideas. They appear to be research artifacts around map projection/tiling rather than active in-game runtime files.

## Build And Runtime State

The current local Jenova build output exists in `Project/.jenova`.

`Project/.jenova/Jenova.Build.json` reports:

- Header count: `11`
- Module count: `7`
- Proxies for:
  - `res://src/simulation/Bank.cpp`
  - `res://src/simulation/Simulation.cpp`
  - `res://src/simulation/Real_estate.cpp`
  - `res://src/globe/PlanetRuntime.cpp`
  - `res://src/globe/PlanetRendererScript.cpp`
  - `res://UI/UI_session_specific/session_main.cpp`
  - `JenovaModuleLoader`

This confirms that the current local generated Jenova build output includes the new globe runtime and renderer modules.

However, `Project/Jenova.Module.vcxproj` still visibly lists:

- `UI\UI_configs\session_main.cpp`

The current scene uses:

- `UI\UI_session_specific\session_main.cpp`

The `.vcxproj` also does not visibly list the new `src\globe\PlanetRuntime.cpp` and `src\globe\PlanetRendererScript.cpp` files in the static `ClCompile` item list, although `.jenova/Jenova.Build.json` does include them in the current generated local build state.

Practical meaning:

- The project appears to have been opened/built locally through Jenova/Godot after the new files were added.
- The generated `.jenova` state is current enough to show the new modules.
- The Visual Studio project file should be refreshed or repaired before treating the `.sln/.vcxproj` as the authoritative build entry point.

No full build or game-launch validation was performed as part of this archive note.

## Git Working Tree Notes

At inspection time, key modified/deleted tracked files included:

- `Project/Jenova.Framework.sln`
- `Project/UI/Components/Clock.tscn`
- `Project/UI/Components/SearchCMD.tscn`
- `Project/UI/Components/Table.gd`
- `Project/UI/Components/Table.tscn`
- `Project/UI/Components/clock.gd`
- `Project/UI/background.tscn`
- `Project/project.godot`
- `Project/src/simulation/Bank.cpp`
- `Project/src/simulation/Bank.h`
- `Project/src/simulation/IDGeneration.h`
- `Project/src/simulation/Simulation.cpp`
- `Project/src/simulation/Simulation.h`
- `Project/src/simulation/SimulationTypes.h`
- Deleted old files under `Project/UI/UI_configs`

Key untracked project files included:

- `Project/CppProperties.json`
- `Project/IcoPlanet.gd`
- `Project/Nodle-v1.0-Beta-Windows-amd64.7z`
- `Project/UI/Components/Maps_scenes/`
- `Project/UI/Components/TwoValuePopup.*`
- `Project/UI/Components/WarpWindow.*`
- `Project/UI/LineEditFormulaParser.gd`
- `Project/UI/Menus/`
- `Project/UI/UIHelpers.gd`
- `Project/UI/UI_session_specific/`
- `Project/UI/background.gd`
- `Project/UI/fpsdisplay.gd`
- `Project/assets/0.6 atm/`
- `Project/saves`
- `Project/src/globe/`
- `Project/src/simulation/Persistence.h`
- `Project/src/simulation/SaveManager.h`
- `Project/src/simulation/Scheduler.h`
- `codex-files/`

There were also many `.tmp.driveupload` and `editor_data/cache` changes. Those were treated as transient/local cache data, not meaningful v0.0.1 project features.

## Implemented Features By User-Facing Area

### Bootable Shell

The project has a bootable Godot scene configured as the main scene. The main screen contains a full-screen color background, session UI, an FPS counter, and a hidden warp dialog. The shell script manages app-level input and overlay windows.

### Time Control

The player can control simulation time through the clock UI. The UI offers fixed speeds and stop. The date display is generated by C++ simulation state. The analog clock arms rotate while time is moving, giving visual feedback that time is active.

### Day Advancement

The C++ simulation can advance by one day or multiple days. Normal clock speed uses the scheduler; warp uses a faster loop with a frame budget.

### Fast Day Warp

The player can open a warp window, enter a number of days, and advance through that many days. Warp stops the normal clock speed, advances days as fast as allowed by the frame budget, updates the date display, and stops when complete.

### Save Game

The player can press `Ctrl+S` to save. The save writes JSON to `user://saves/quicksave.json`. The current version saves the world date.

### Load Game

The player can open the pause menu, choose load, see JSON files under `user://saves`, select one, and load it into the active session. The loaded data currently restores the date.

### Pause/Menu Overlay

The player can double-press Escape to pause/open menu. The menu overlays the running session and stops time. Continue hides the menu. Exit quits the game.

### Tutorial Prompt

The campaign/tutorial button shows the first narrative directive from the Ministry of Agrarian Expansion. The directive uses a typewriter reveal and has a confirmation button that becomes available only after the text is revealed.

### Table Inspector

The player can open an entity table from the session UI. The table can sort, filter, format values, move, resize, and expose row selection/activation events. It is a reusable UI component that can support more data categories later.

### Formula Inputs

Line edits can evaluate formulas that begin with `=` when submitted. This is useful for exact coordinate/size popups and eventually for numeric entry in simulation tools.

### Globe Window

The player can choose `GLOBE` from the maps selector and open a separate globe window. Multiple globe windows can be spawned with offset positions.

### Interactive Planet

The globe window renders planet A2 as a C++-generated mesh. The mesh uses the configured planet texture, shows the L2 triangular grid, and supports interaction through the camera.

### Orbit Camera

The globe camera supports drag orbit, mouse-wheel zoom, pitch clamping, target tracking, and light direction updates relative to camera position.

### Triangle Selection

Clicking on the globe selects a triangle. Ctrl-click supports multi-selection/toggle behavior. The most recent selected triangle is highlighted distinctly from earlier selected triangles.

### Region Activation

Double-clicking a triangle opens a confirmation dialog to activate that L2 triangle as a region. Confirming stores the candidate in the C++ runtime active-region list.

### Region Terrain Sampling

When a triangle is selected, the renderer builds a region candidate and samples the bump texture for pixels inside the triangle's UV coverage. The candidate stores barycentric sample coordinates, local kilometer-space coordinates, bump heights, and average bump height.

## Current Limitations And Known Incomplete Areas

The project is still an early prototype. The main foundations exist, but many systems are not complete.

Known limitations:

- No complete economic daily system runs on day advancement yet.
- `Simulation::advance_game_day` contains TODOs for daily systems, transaction execution, and solvency/bankruptcy.
- Transaction data structures exist, but transaction creation/execution/cancellation logic is not implemented.
- Bank deposits can be created/closed in C++ but do not accrue interest or mature automatically.
- Entities can be created/deactivated in C++ but there is no visible UI workflow for creating or editing them.
- The entity table may be empty unless entities are created elsewhere in code.
- Saves only store `game_unix_time`.
- Saves do not store entities, banks, deposits, transactions, active regions, selected regions, map state, tutorial progress, or UI layout.
- The campaign tutorial starts with narrative text only. It does not initialize a full campaign scenario yet.
- The `New game`, `Settings`, `Graph`, `Journal`, and `Refresh All` buttons appear as placeholders or not fully wired.
- The maps selector opens the globe, but `REGION` and `MAP` options are not implemented.
- The hardcoded absolute `.sc` file path in `session_main.cpp` ties the current runtime to this exact local folder.
- Visual Studio project metadata appears stale compared with current scene paths and generated Jenova build state.
- The global formula parser uses Godot `Expression` directly and does not yet provide user-visible error feedback for invalid formulas.
- The warp input uses `to_int()`, so invalid text becomes `0` and is ignored silently.
- No automated test suite is visible.
- No formal export/build verification was run for this archive note.
- Large generated/import/vendor files are present, so project copies can become very large.

## Recommended Next Development Steps

Good follow-up steps after v0.0.1:

1. Refresh or repair the Jenova Visual Studio project file so it points at `UI/UI_session_specific/session_main.cpp` and includes the current globe C++ modules.
2. Replace the hardcoded absolute campaign `.sc` file path with a project-relative resource/data loading strategy.
3. Expand persistence to save and load entities, banks, deposits, transactions, active regions, selected regions, and campaign/tutorial state.
4. Add a new-game initializer that creates the initial Expedition Group 7 campaign state.
5. Add UI for creating sample entities and displaying them in the table.
6. Connect active region creation to persistent world/map state instead of only in-memory planet runtime state.
7. Define what an active region means economically: ownership, survey state, soil/water stats, population, infrastructure, productivity, and costs.
8. Implement daily systems in `advance_game_day`, starting with transaction execution and deposit interest/maturity.
9. Add user feedback for invalid warp inputs and invalid formula inputs.
10. Decide which generated/vendor folders should be committed, archived, ignored, or regenerated.
11. Add basic automated tests for ID generation, entity lifecycle, deposit lifecycle, calendar conversion, save/load, and planet grid stats.
12. Create a clear export/build procedure for restoring and building the project from archive.

## Handoff Prompt For Future AI

Use this paragraph when handing the project to another AI or developer:

You are looking at `capitalist-03` v0.0.1, a Godot 4.6 project using Jenova C++ scripts. The main scene is `Project/UI/background.tscn`, configured by `Project/project.godot`. The current work is an early capitalist/economic simulation prototype with C++ domain state under `Project/src/simulation`, UI and menus under `Project/UI`, and a substantial planet/globe system under `Project/src/globe` and `Project/UI/Components/Maps_scenes/Globe_scenes`. The simulation currently supports time/date advancement, stable generational entity/deposit/transaction handles, entity creation/deactivation, bank roles, deposit creation/closing, money parsing/formatting, save/load of game date, and a scheduler. The UI supports a clock with speeds and warp, pause menu, load menu, tutorial directive, formula line edits, FPS display, and a reusable sortable/filterable movable table. The globe system loads SpaceEngine planet A2 data, computes a 100 km target L2 triangular grid, renders it with a texture and grid lines, allows orbit/zoom, supports click/Ctrl-click triangle selection, double-click activation, visual highlights, and stores active region candidates with sampled bump texture data. Major unfinished items are economic daily systems, transaction execution, full persistence, active-region gameplay, new-game initialization, UI for entity editing, and build metadata cleanup.

---

# Development Update: 2026-10-01

**Date:** 2026-10-01  
**Scope:** Region Base Edge Selection UI, Globe Double-Click Navigation, City Tile Activation, 10m City View, and ImmediateMesh/Shader Fixes.

## Executive AI Summary (For Future AI Assistants)
On 2026-10-01, the hierarchical spatial navigation and exploration pipeline was completed across all three map tiers:
1. **Globe View (L2 triangles, ~100 km):** Already-activated regions are rendered with vibrant green wireframes (`Color(0.15, 0.95, 0.25, 0.95)`, lifted +16m, `no_depth_test = true`). Double-clicking a green region immediately opens Region View; double-clicking an inactive triangle displays the "Activate region?" confirmation popup.
2. **Region View (clipped dense terrain, 1000 subdivisions, ~100m grid):** Displays 3D terrain with corner vertices (A, B, C) and base edge orientation. Added an interactive `[Choose]` button replacing "Base: Unchosen" that opens a modal popup ("AB", "BC", "CA") and commits the base edge via C++ `set_region_base_edge`. Once chosen, the button is hidden, the base edge line is rendered, and oriented city tiles (10 km square interior tiles, 5 km edge tiles) are generated.
3. **City Tile Interaction & City View (10m per cell):** In Region View, double-clicking an active city tile opens `CityTerrainView.gd` (10m resolution per cell with 3D orbit camera, compass, and hover/click cell selection); double-clicking an inactive tile prompts for city activation.
4. **Rendering & Architecture Fixes:** Removed problematic 2D canvas post-processing rects (`hint_screen_texture`) that caused black viewports in Godot 4 `SubViewport`s; replaced with native 3D 2-second white sinusoidal pulses (`_process(delta)`). Fixed `ImmediateMesh.surface_begin()` empty vertex assertions in GDScript. Updated C++ region candidate deduplication in `Simulation.cpp` to key on `(body_name, triangle_id)` rather than fragile raw `shared_ptr` equality.

---

## Detailed System Changes & Technical Architecture

### 1. Globe View: Active Region Highlights & Double-Click Navigation
- **File:** `Project/UI/Components/Maps_scenes/Globe_scenes/OrbitCamera.gd`
- **Visuals:** Active regions are drawn in vibrant green (`Color(0.15, 0.95, 0.25, 0.95)`) using `set_active_regions_mesh()` from `planet.call("get_active_triangle_ids")`.
- **Double-Click Dispatch (`_on_triangle_double_clicked`):**
  - Uses `active_ids` returned dynamically by `target.call("get_active_triangle_ids")` as the authoritative source of truth.
  - If `active_ids.has(triangle_id)`:
    - Finds the region index directly from `active_ids` (and falls back to `target.call("get_active_region_index_for_triangle", triangle_id)` if available).
    - Calls `open_region_view(region_idx)`. Never triggers the activation popup for active regions.
  - If NOT in `active_ids`:
    - Calls `request_activate_region(triangle_id)` to open the `ConfirmationDialog` ("Activate region?"). Never opens Region View for unactivated triangles.

### 2. Region View: Base Edge Selection Button & Dialog
- **File:** `Project/src/Region/RegionTerrainPreview.gd`
- **Top Control Bar UI:**
  - When `base_edge_index < 0` (unchosen): Displays `"  <body_name> / L2 <triangle_id> · Base: "` followed by an inline `Button` ("Choose").
  - When `base_edge_index >= 0` (chosen): The "Choose" button is hidden, and a label displays the chosen edge (e.g. `Base: AB`).
- **Interactive "Choose" Popup (`_open_base_edge_popup`):**
  - Modal confirmation dialog titled `"Choose Base Edge"`.
  - Prompts: `"Choose the main base edge for region-<id>:\n(Can choose once; cannot be changed later)"`.
  - Buttons for `"AB"`, `"BC"`, and `"CA"` plus `"Cancel"`.
- **Backend Commitment (`_on_base_edge_selected`):**
  - Calls `source.call("set_region_base_edge", region_index, edge_index)` on the C++ backend (`session_main.cpp` / `Simulation.cpp`).
  - Calls `_on_update_pressed()` on open table windows to synchronize data tables.
  - Rebuilds the preview (`rebuild(current_height_range)`), generating the base edge 3D line, computing oriented city tiles, and rendering the city grid mesh.

### 3. City Tile Grid & 10m Resolution City View
- **Files:** `Project/src/City/CityTerrainView.gd`, `Project/src/Region/RegionTerrainPreview.gd`, `Project/UI/Components/Table.gd`
- **City Tile Activation in Region View:**
  - Double-clicking an inactive city tile shows `"Activate city tile <id> (<type>)?"`.
  - Double-clicking an already-activated city tile opens `CityTerrainView.gd`.
- **City View Specifications:**
  - Renders individual city tiles at **10m per cell** resolution.
  - Orbit camera with distance clamping, smooth panning, and 3D compass widget.
  - Grid mesh and unshaded white selection outline pulsing over 2 seconds (`lerpf(0.65, 1.45, wave)`).
  - Hover and click coordinate detection (`get_cell_at_mouse`).
- **Table Integration:**
  - Added "cities" category in `Table.gd` and `session_main.cpp`.
  - Double-clicking an active city row in `Table.gd` instantiates and opens `CityTerrainView.gd`.

### 4. Engine & Shader Bug Fixes
- **Black Viewport Fix:**
  - Discarded `UniversalEdgePostProcess.tres` / `post_process_rect` overlay. In Godot 4, 2D screen reading over a `SubViewport` returns black.
  - Replaced post-processing with native 3D material properties (`unshaded`, `no_depth_test = true`, render priority elevation +16m for region tiles, +5m for city cells) and a smooth CPU-driven sinusoidal pulse in `_process(delta)`.
- **ImmediateMesh Assertion Fix (`RegionTerrainPreview.gd`):**
  - Guarded `update_active_city_tiles_mesh()` so `im.surface_begin(Mesh.PRIMITIVE_LINES)` is only called when `active_contours` is non-empty, preventing `Condition "vertices.is_empty()" is true` errors when no city tiles are active.
- **C++ Multi-Reload Stability (`Simulation.cpp`):**
  - In `Simulation::activate_region`, region matching was updated to compare `(body_name, triangle_id)` rather than comparing `candidate.planet` raw pointers (`shared_ptr`), ensuring stability across hot DLL reloads.

---

## Handoff Prompt For Future AI (Updated 2026-10-01)

Use this paragraph when handing the project to another AI or developer:

You are looking at `capitalist-03` as of 2026-10-01, a Godot 4.6 and Jenova C++ simulation project. All high-performance domain logic (simulation state, planetary generation, icosphere geodesics, 1000-division clipped terrain generation, and city tile data) is written in native C++ (`Project/src/simulation/`, `Project/src/globe/`, `Project/UI/UI_session_specific/session_main.cpp`). GDScript acts strictly as the UI and input layer (`Project/UI/`, `Project/src/Region/RegionTerrainPreview.gd`, `Project/src/City/CityTerrainView.gd`). The game features a 3-tier interactive map hierarchy: (1) Globe View with L2 geodesic triangles, where double-clicking unactivated triangles prompts for activation, and double-clicking green active triangles opens Region View; (2) Region View (1000 subdivisions, ~100m grid), featuring a "Choose" button for committing the base edge (AB/BC/CA), a 3D base edge line, corner labels, and 10km/5km city tile grid; and (3) City View (10m per cell), opened by double-clicking active city tiles either in Region View or in the Cities Table. All selection highlights use native 3D pulsing without screen-reading 2D post-processing shaders. When modifying globe/camera click logic, always use `target.call("get_active_triangle_ids")` as the authoritative list of active regions.

