# Capitalist 03 — Version 0.0.6 Project Archive Notes

Snapshot date: `2026-12-29`
Engine baseline: **Godot Engine Jenova Compatible 4.7 Stable** (`4.7.stable.jenova_core.30797b8b1`) + **Jenova Runtime `0.3.9.9 Beta` (Hotfix 7)** + C++17 GDExtension.

Previous archive: [VERSION_0.0.5_PROJECT_ARCHIVE.md](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/VERSION_0.0.5_PROJECT_ARCHIVE.md)
Updated architecture mindmap: [v4_Capitalist_Architecture_Mindmap.html](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/BLUE_SKY_2026_12_14/v4_Capitalist_Architecture_Mindmap.html)

---

## Summary of What Changed in v0.0.6

**Version 0.0.6** turns the Starting Menu and Character Portrait Editor into an integrated player-identity and play-mode setup flow, separates plain-text Appearance files from JSON Character Metadata, adds `GODSEYE` Observer mode with in-world descent, and logs the 4-tier difficulty roadmap:

1. **Tabbed In-Game Starting Menu** (`MainMenu.tscn` / `MainMenu.gd`) — browser-style `TabContainer` overlay (`1500×880`, centered, not an OS `Window`) with **`YOU`** and **`World & Date`** tabs (extensible with new tabs anytime).
2. **Redesigned 3-Column `CharacterEditor`** (`CharacterEditor.tscn` / `CharacterEditor.gd`) — reuses the existing editor scene inside the `YOU` tab and standalone from Main Menu, with **`GODSEYE`** / **`Character`** checkboxes, **`Load Custom:`** + **`X`** clear button, and **`CHARACTER METADATA: [Load] [Save]`**.
3. **Custom Portrait Support & Separate Plain-Text Appearance Files** (`CharacterAppearanceStore.gd`, `PortraitView.gd`) — human-editable `.txt` format under `user://characters/appearances/` (`custom_portrait`, `custom_portrait_path`, `face_code`, `appearance_code`). Valid custom images fill the `3.5 × 4.5` frame and freeze procedural controls; missing images fall back cleanly without freezing.
4. **Character Metadata JSON + Age & Exact Money Balance** — Col 3 holds `IDENTITY` (`Name`, `Age`, `Balance` stored as exact integer cents `balance_cents`, accepting `$` + dot/comma decimals up to 2 places) and `BIOLOGY & ERA`, saved/loaded via JSON (`user://characters/*.json`, backward-compatible with flat legacy presets) and synced into `SessionConfig.gd` / world saves.
5. **Real `GODSEYE` Observer Mode & `Снизойти на мир`** (`CharacterHudCard.tscn` / `CharacterHudCard.gd`, `SessionConfig.gd`) — disabling `Character` forces `GODSEYE` ON & locked and launches pure Observer mode (no body, no balance, true figures visible). The upper-left HUD card offers **`Снизойти на мир`** + **`Keep GODSEYE`** to descend into the world as a character live.
6. **High-Contrast Checkboxes (`✓` / `✕`)** — custom crisp SVG icons on `GODSEYE`, `Character`, `Free Style`, and `Keep GODSEYE` so unchecked states show a clear muted-red **`✕`** instead of blending into the dark background.
7. **Roadmap Additions (`Project/TODO_IDEAS.txt`)** — 4-tier starting wealth difficulty (`Billionaire Heir` / `Born a Millionaire` / `Ordinary Citizen` / `Poor`) and detached `GODSEYE` NPC possession notes.

---

## 1. Tabbed Starting Menu (`MainMenu.tscn` / `MainMenu.gd`)

- **New Game Session** opens `NewGameSettingsModal` (`1500×880`, centered in-game `PanelContainer` — not a native OS `Window`).
- Uses a browser-style **`TabContainer`** (`SettingsTabs`):
  - **Tab 0 — `YOU`:** embeds `CharacterEditor.tscn` via `set_embedded_mode(true)`.
  - **Tab 1 — `World & Date`:** existing Planet Config selector + Starting Civil Date validation.
  - Future tabs can be appended directly under `SettingsTabs`.
- Shared bottom footer shows live mode summary (`Observer`, `In-World Character + GODSEYE`, or `Ordinary In-World Character`) alongside `Cancel` and `🚀 Start Game`.
- `VersionLabel` updated from `Version 0.0.5` to **`Version 0.0.6`**.

---

## 2. 3-Column `CharacterEditor` & `GODSEYE` / `Character` Rule

Files: [CharacterEditor.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Menus/CharacterEditor.tscn), [CharacterEditor.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Menus/CharacterEditor.gd)

- **Top bar:**
  - Standalone mode shows `< Back to Menu`; embedded mode (`YOU` tab / Descend overlay) hides it and shows **`GODSEYE`** + **`Character`**.
  - Title: `CHARACTER PORTRAIT EDITOR` followed by **`Load Custom:`** button + tiny **`X`** clear button (visible only when a custom portrait is active).
  - Right header (above Col 3): **`CHARACTER METADATA: [Load] [Save]`**.
- **3 side-by-side columns:**
  - **Col 1 (`LeftPanel`, `416px`):** `3.5 × 4.5` portrait + `HUD Scale` mini preview + live recap (`Name`, `Age`, `$Balance`, `Bio-Sex`, `Fert`, `Post-Op`, `Era`), `FACE CODE`, `APPEARANCE CODE`, `Free Style`, `Randomize*`, **`Save Appearance...`** / **`Load Appearance...`**, status line.
  - **Col 2 (`FeaturesPanel`, expanding):** `FACE (Identity / Genetics)` + `APPEARANCE (Style / Disguise — Unrestricted)`.
  - **Col 3 (`MetadataPanel`, `390px`):** `IDENTITY` (`Name`, `Age` in integer years, `Balance` stored as exact integer `balance_cents`) + `BIOLOGY & ERA` (`Bio Sex`, `Modern Era`, `Post-Op Transitioned`, `Fertility`).
- **Exact lock/freeze rules:**
  - **`Character` OFF** → forces **`GODSEYE` ON & locked**, dims and freezes all 3 columns (`Observer` mode).
  - **`Character` ON** → unlocks `GODSEYE` so the player can keep it ON or turn it OFF.
  - **Custom image active** → displays custom image in both previews, renames button to `Custom: <filename>`, shows **`X`**, and freezes **Col 1 codes/randomizers + Col 2 dropdowns** while leaving Col 3 Metadata editable. Clicking **`X`** clears it and unfreezes everything.

---

## 3. Separate Appearance (`.txt`) vs. Character Metadata (`.json`)

- **New:** [CharacterAppearanceStore.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/CharacterAppearanceStore.gd)
  - Plain-text files under `user://characters/appearances/` (editable in any text editor; never executes code):
    ```text
    custom_portrait: no
    custom_portrait_path: ""
    face_code: "01030101010100"
    appearance_code: "020300000002"
    ```
  - Supports `yes`/`no`/`true`/`false`, quoted or unquoted paths, and safe image loading with fallback warning if the file is missing or unreadable.
- [PortraitView.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/PortraitView.gd) — added `set_custom_texture()` using `STRETCH_KEEP_ASPECT_COVERED` (resets to `STRETCH_KEEP_ASPECT_CENTERED` for procedural SVGs).
- **Character Metadata JSON** (`user://characters/*.json`):
  - Fields: `name`, `age_years`, `balance_cents` (exact integer cents), `biological_sex`, `modern_era_enabled`, `post_op_transition`, `fertility_index`, `has_character`, `godseye_enabled`, `superman_enabled`, `face_code`, `appearance_code`, and nested `appearance` block.
  - Backward-compatible with legacy flat JSON presets.
- **Exact money balance parsing:** accepts optional `$`, spaces, dot or comma decimal separators (`.05` → `5c`, `12,3` → `1230c`), rejects mixed separators or >2 fractional digits, stores exact integer cents.

---

## 4. `SessionConfig` & In-Game `CharacterHudCard` Observer Flow

Files: [SessionConfig.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/src/ui/SessionConfig.gd), [CharacterHudCard.tscn](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/CharacterHudCard.tscn), [CharacterHudCard.gd](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/Project/UI/Components/Portrait/CharacterHudCard.gd)

- `SessionConfig.gd` stores `session_configured`, `has_character`, `godseye_enabled`, `superman_enabled`, and `player_character`, exposes `is_observer_mode()` / `has_godseye()` / `descend_as_character()`, and restores `player_character` when loading a world save JSON that contains it.
- **`CharacterHudCard`:**
  - **Observer mode (`has_character == false`):** hides portrait, displays `GODSEYE` / `OBSERVER`, **`Снизойти на мир`** button, and **`Keep GODSEYE`** checkbox. Clicking descends into an embedded `CharacterEditor` overlay (`1500×840`) to create/load a character and enter the world live.
  - **Active character mode:** renders custom image or procedural SVG, name, `Age · M/F · Fert/Sterile/Post-Op`, `$balance`, and a gold `GODSEYE` badge when enabled.
  - Falls back cleanly to the `< n/m >` preset browser when launching `Session_main.tscn` directly without going through New Game.

---

## 5. High-Contrast Checkbox Icons (`✓` / `✕`)

- Custom inline SVG textures applied to `GODSEYE`, `Character`, `Free Style`, and `Keep GODSEYE`:
  - **Unchecked:** visible slate border + muted-red **`✕`**.
  - **Checked:** green **`✓`** (`Character`, `Free Style`) or gold **`✓`** (`GODSEYE`, `Keep GODSEYE` — stays bright gold even when locked ON).

---

## 6. Roadmap Updates (`Project/TODO_IDEAS.txt`)

- **4-tier difficulty (starting wealth/background, no AI cheats):** `Billionaire Heir` / `Born a Millionaire` / `Ordinary Citizen` / `Poor` (scaled to campaign era).
- **`GODSEYE` as detached play mode:** no personal balance/body, omniscient true figures, and future ability to take over / possess any NPC's life (distinct from `Superman` mode).

---

## 7. Verification Summary

| Check | Result |
| --- | --- |
| `verify_you_tab_and_godseye.gd` (Godot 4.7 headless) | **45/45 passed, `VERIFY_EXIT=0`** |
| Plain-text Appearance `.txt` round-trip (`yes`/`no`, quotes, paths) | Passed |
| `YOU` & `World & Date` tabs, embedded mode, `< Back to Menu` hidden | Passed |
| `Character` OFF → `GODSEYE` forced ON & locked, editor frozen/dimmed | Passed |
| `Load Custom:` valid PNG freeze + `X` clear/reset + missing path fallback | Passed |
| Exact integer-cent parser (`$1200.50`, `12,3`, `.05`, rejects `12.345`) + `age_years` & `balance_cents` JSON | Passed |
| Legacy flat preset load & nested `appearance` block | Passed |
| `CharacterHudCard` Observer mode (`Снизойти на мир` + `Keep GODSEYE`) & Active character mode | Passed |
| No C++ rebuild required (pure GDScript / scene / JSON / docs update) | Confirmed |

---

## 8. Pending / Next Notes

- Wire `GODSEYE` visibility tier into simulation tables/inspectors and build NPC possession ("take over someone's life").
- Connect active `player_character` (`name`, `age_years`, `balance_cents`, portrait) to `Simulation` entities and `10 m` City lots.
- Add future Starting Menu tabs (e.g., **4-Tier Difficulty**, starting region/location).
- Route backlog remains in `Project/TODO_IDEAS.txt` (dredging, canals, transfer penalties, Route 4 "Rational").
