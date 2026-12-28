# Capitalist 03 — Version 0.0.6.1 Project Archive Notes

Snapshot date: `2026-12-29`
Previous archive: [VERSION_0.0.6_PROJECT_ARCHIVE.md](file:///c:/Users/User/Desktop/CAPITALIST/capitalist-03/VERSION_0.0.6_PROJECT_ARCHIVE.md)

## What Changed in v0.0.6.1

Minor UI theme unification pass matching the game's original desk palette:

- **Backgrounds (chalkboard-green from `background.tscn`):** `Color(0.20690954, 0.30937365, 0.28560528, 1)`
- **Panels & modals (wooden brown from `Clock.tscn` `Panel`):** `Color(0.5128452, 0.45253986, 0.37200227, 1)` (`corner_radius = 10`)
- **Inner cards, borders & portrait frame (espresso wood from `Clock.tscn` `displayDate`):** `Color(0.30409876, 0.20481926, 0.1435858, 1)`
- **Controls & tab body (`Table.tscn` style):** flat dark charcoal (`Color(0.14, 0.14, 0.14)` tab body + crisp default Godot controls) with warm cream/parchment text on wood panels.

### Scenes Updated
- `Project/UI/Menus/MainMenu.tscn` & `MainMenu.gd` (`VersionLabel` bumped to `Version 0.0.6.1`)
- `Project/UI/Menus/CharacterEditor.tscn` & `CharacterEditor.gd`
- `Project/UI/Components/Portrait/CharacterHudCard.tscn` & `CharacterHudCard.gd`
- `Project/UI/Components/Portrait/PortraitView.tscn`
- `Project/UI/Components/Maps_scenes/Globe_scenes/GlobeWindow.tscn`

### Kept Original
- **`Project/UI/Menus/PlanetEditor.tscn`** — restored to its original dark-blue sci-fi theme intentionally (`bg: 0.06/0.08/0.11`, `panel: 0.09/0.12/0.16`, `card: 0.12/0.16/0.22`).
- `background.tscn`, `Clock.tscn`, and `Table.tscn` remain unchanged reference scenes.

## Verification
- `verify_you_tab_and_godseye.gd` (Godot 4.7 headless): **45/45 passed, `VERIFY_EXIT=0`**.
