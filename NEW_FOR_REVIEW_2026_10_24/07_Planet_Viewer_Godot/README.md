# CAPITALIST Planet Viewer (Godot 4)

Interactive 3D Planet Viewer with real-time Sea Level adjustment, dynamic elevation range coloring, and SpaceEngine `.sc` metadata integration.

---

## Features

1. **Folder-Driven Workflow**:
   - Point the viewer to a single folder path (e.g. `<PLANET_DATA_DIR>/Earth` or `0.6 atm`).
   - The code automatically discovers the `<PlanetName>_bump.png` file (e.g. `Earth_bump.png` $\rightarrow$ `Earth`, `A2_bump.png` $\rightarrow$ `A2`).
   - It reads the `.sc` file in that folder to extract the native SpaceEngine default sea level:
     - **Planet A2**: `0.183` (from `Surface.seaLevel`)
     - **Earth**: `0.559` (from `BumpOffset / BumpHeight`)

2. **Interactive Sea Level Controls**:
   - **`HSlider`**: Normalized range `0.000` to `1.000` with continuous live mesh updates.
   - **Double-Clickable / Clickable Number**: Click or double-click the `[ 0.183 ]` button to open a `LineEdit` and type an exact numerical value.
   - **"SC Default" Button**: Resets the sea level and planet colors back to the native SpaceEngine value.
   - **Live Topographic Stats**: Shows real-time area-weighted `Surface: X% Ocean | Y% Land`.

3. **Bi-Directional Range Coloring (Hypsometric Ramp)**:
   - **Below Sea Level ($h \le S$)**:
     - Depth normalized from trench ($0$) to water line ($S$).
     - Deep Abyssal Navy (`#091833`) $\rightarrow$ Coastal Aqua Cyan (`#40b8db`).
   - **Above Sea Level ($h > S$)**:
     - Height normalized from coastline ($S$) to highest peak ($1.0$).
     - Meadow Green $\rightarrow$ Farmland $\rightarrow$ Foothill Tan $\rightarrow$ Mountain Brown $\rightarrow$ Alpine Slate $\rightarrow$ Snow White.

---

## File Structure

- [`PlanetViewer.tscn`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewer.tscn): Complete ready-to-run 3D scene.
- [`PlanetDataLoader.gd`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetDataLoader.gd): Folder scanner, `.sc` parser, and spherical height sampler.
- [`PlanetViewerSphere.gd`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewerSphere.gd): 3D Icosphere mesh with flat-shaded dynamic vertex colors.
- [`PlanetViewerHUD.gd`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewerHUD.gd): Floating HUD control script.
- [`PlanetOrbitCamera.gd`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetOrbitCamera.gd): Smooth mouse rotation and zoom.

---

## How to Test in Godot

1. Open Godot and open the project.
2. In the FileSystem dock, navigate to `NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/` and double-click [`PlanetViewer.tscn`](../../NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewer.tscn).
3. In the Inspector for `PlanetViewerSphere`:
   - Change `planet_folder` to `<PLANET_DATA_DIR>/0.6 atm` to see Planet A2!
   - Change `planet_folder` to `<PLANET_DATA_DIR>/Earth` to see Earth!
4. Drag the `sea_level` slider in the editor or press **F6** to test with mouse orbit controls.
