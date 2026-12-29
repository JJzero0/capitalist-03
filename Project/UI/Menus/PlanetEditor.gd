extends Control

## PlanetEditor.gd
## Interactive 3D Planet Editor:
## - Native filesystem folder browsing & auto-discovery of .sc catalogs and bump textures
## - Dynamic body selection and 3D globe generation
## - 5-decimal precision sea level datum adjustment with live shader bathymetry
## - Commitment of sea level and saving/loading named Planet Configs (e.g. "Earth 10k BCE")

const GLOBE_3D_VIEW_SCENE := preload("res://UI/Components/Maps_scenes/Globe_scenes/Globe_3D_view.tscn")
const SESSION_CONFIG := preload("res://src/ui/SessionConfig.gd")
const MONTH_ABBR := ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
const MONTH_LEN := [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
const DICE_ICON_SVG := '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 24 24"><rect x="2.5" y="2.5" width="19" height="19" rx="4" fill="#e8eef6" stroke="#223042" stroke-width="2"/><circle cx="8" cy="8" r="1.9" fill="#182230"/><circle cx="16" cy="8" r="1.9" fill="#182230"/><circle cx="12" cy="12" r="1.9" fill="#182230"/><circle cx="8" cy="16" r="1.9" fill="#182230"/><circle cx="16" cy="16" r="1.9" fill="#182230"/></svg>'

# Node references
@onready var folder_line_edit: LineEdit = %FolderLineEdit
@onready var browse_btn: Button = %BrowseButton
@onready var quick_earth_btn: Button = %QuickEarthButton
@onready var quick_a2_btn: Button = %QuickA2Button
@onready var sc_file_label: Label = %SCFileLabel
@onready var bump_file_label: Label = %BumpFileLabel
@onready var body_option_btn: OptionButton = %BodyOptionButton
@onready var body_line_edit: LineEdit = %BodyLineEdit
@onready var ingest_planet_btn: Button = %IngestPlanetButton

@onready var planet_name_label: Label = %PlanetNameLabel
@onready var radius_label: Label = %RadiusLabel
@onready var triangles_label: Label = %TrianglesLabel
@onready var balance_label: Label = %BalanceLabel
@onready var toggle_grid_btn: Button = %ToggleGridButton

@onready var sea_slider: HSlider = %SeaSlider
@onready var value_display_btn: Button = %ValueDisplayButton
@onready var value_line_edit: LineEdit = %ValueLineEdit
@onready var minus_step_btn: Button = %MinusStepButton
@onready var plus_step_btn: Button = %PlusStepButton
@onready var sc_default_btn: Button = %SCDefaultButton
@onready var commit_sea_level_btn: Button = %CommitSeaLevelButton

@onready var save_config_btn: Button = %SaveConfigButton
@onready var load_config_btn: Button = %LoadConfigButton
@onready var back_to_menu_btn: Button = %BackToMenuButton

@onready var viewport_container: SubViewportContainer = %GlobeViewportContainer
@onready var sub_viewport: SubViewport = %GlobeSubViewport
@onready var status_toast_label: Label = %StatusToastLabel

# Globe HUD controls (parity with in-game GlobeWindow + 100k-year orbital cycle)
@onready var climate_off_btn: Button = %ClimateOffButton
@onready var climate_temp_btn: Button = %ClimateTempButton
@onready var climate_moisture_btn: Button = %ClimateMoistureButton
@onready var climate_biome_btn: Button = %ClimateBiomeButton
@onready var climate_swing_btn: Button = %ClimateSwingButton
@onready var toggle_rivers_btn: Button = %ToggleRiversButton
@onready var season_day_slider: HSlider = %SeasonDaySlider
@onready var season_label: Label = %SeasonLabel
@onready var cycle_strip: Control = %CycleStrip
@onready var cycle_kyr_slider: HSlider = %CycleKyrSlider
@onready var jump_golden_btn: Button = %JumpGoldenButton
@onready var jump_datum_btn: Button = %JumpDatumButton
@onready var editor_climate_seed_input: LineEdit = %EditorClimateSeedInput
@onready var editor_random_seed_btn: Button = %EditorRandomSeedButton
@onready var cycle_readout_label: Label = %CycleReadoutLabel
@onready var selected_region_label: Label = %SelectedRegionLabel
@onready var climate_legend_label: Label = %ClimateLegendLabel
@onready var route_summary_label: Label = %RouteSummaryLabel
@onready var selected_climate_label: Label = %SelectedClimateLabel

# State
var planet_3d_node: Node = null
var camera_node: Camera3D = null
var current_folder: String = "C:/Users/User/Desktop/CAPITALIST/Earth/"
var current_sc_path: String = ""
var current_bump_path: String = ""
var current_body_name: String = "Earth"
var current_sea_level: float = 0.5604
var sc_default_sea_level: float = 0.5604
var is_sea_level_committed: bool = false
var planet_radius_km: float = 6378.14
var is_grid_on: bool = false
var is_rivers_on: bool = false
var climate_mode: int = 0
var orbital_phase: float = 0.0
var is_tidally_locked: bool = false
var has_climate_cycle: bool = true
var master_period_kyr: float = 100.0
var window_start_kyr: float = 80.0
var window_end_kyr: float = 95.0
var baseline_kyr: float = 94.025
var current_cycle_kyr: float = 94.025
var era_sea_level_m: float = 0.0
var era_effective_sea_level: float = 0.5604
var era_temp_offset_c: float = 0.0
var era_obliquity_delta_deg: float = 0.0
var era_precession_index: float = 0.0
var era_name: String = "Interglacial Plateau"
var selected_triangle_id: int = -1
var _updating_climate_ui: bool = false

# Dialogs
var file_dialog: FileDialog
var save_name_dialog: ConfirmationDialog
var save_name_input: LineEdit
var load_dialog: ConfirmationDialog
var load_item_list: ItemList


func _ready() -> void:
	_setup_dialogs()
	_apply_dice_icon()
	_connect_ui_signals()
	_find_planet_and_camera()
	
	# Initial populate
	_update_grid_ui()
	_sync_climate_mode_buttons()
	_update_climate_legend()
	call_deferred("_initial_load")


func _apply_dice_icon() -> void:
	if editor_random_seed_btn == null:
		return
	var img := Image.new()
	if img.load_svg_from_string(DICE_ICON_SVG, 1.0) == OK:
		editor_random_seed_btn.icon = ImageTexture.create_from_image(img)
		editor_random_seed_btn.text = ""
	else:
		editor_random_seed_btn.text = "🎲"


func _setup_dialogs() -> void:
	# Folder Picker Dialog (built-in Godot filesystem browser, crash-safe)
	file_dialog = FileDialog.new()
	file_dialog.file_mode = FileDialog.FILE_MODE_OPEN_DIR
	file_dialog.access = FileDialog.ACCESS_FILESYSTEM
	file_dialog.title = "Select Planet Directory (containing .sc catalog and bump map)"
	file_dialog.size = Vector2i(860, 540)
	if "use_native_dialog" in file_dialog:
		file_dialog.use_native_dialog = false
	file_dialog.dir_selected.connect(_on_folder_selected)
	add_child(file_dialog)

	# Save Config Name Dialog
	save_name_dialog = ConfirmationDialog.new()
	save_name_dialog.title = "Save Planet Configuration"
	save_name_dialog.size = Vector2i(460, 160)
	var vbox := VBoxContainer.new()
	var prompt := Label.new()
	prompt.text = "Enter a name for this Planet Configuration:\n(e.g. 'Earth 10k BCE', 'Earth 60m Sea Drop')"
	vbox.add_child(prompt)

	save_name_input = LineEdit.new()
	save_name_input.text = "Earth 10k BCE"
	vbox.add_child(save_name_input)
	save_name_dialog.add_child(vbox)
	save_name_dialog.confirmed.connect(_on_save_config_confirmed)
	add_child(save_name_dialog)

	# Load Config Dialog
	load_dialog = ConfirmationDialog.new()
	load_dialog.title = "Load Planet Configuration"
	load_dialog.size = Vector2i(540, 380)
	var load_vbox := VBoxContainer.new()
	var load_prompt := Label.new()
	load_prompt.text = "Select a saved configuration profile to load:"
	load_vbox.add_child(load_prompt)

	load_item_list = ItemList.new()
	load_item_list.custom_minimum_size = Vector2(500, 260)
	load_vbox.add_child(load_item_list)
	load_dialog.add_child(load_vbox)
	load_dialog.confirmed.connect(_on_load_config_confirmed)
	add_child(load_dialog)


func _connect_ui_signals() -> void:
	browse_btn.pressed.connect(func():
		var curr := folder_line_edit.text.strip_edges()
		if not curr.is_empty() and DirAccess.dir_exists_absolute(curr):
			file_dialog.current_dir = curr
		file_dialog.popup_centered(Vector2i(860, 540))
	)
	quick_earth_btn.pressed.connect(func():
		folder_line_edit.text = "C:/Users/User/Desktop/CAPITALIST/Earth/"
		body_line_edit.text = "Earth"
		_scan_folder(folder_line_edit.text, true)
	)
	quick_a2_btn.pressed.connect(func():
		folder_line_edit.text = "res://assets/0.6 atm"
		body_line_edit.text = "A2"
		_scan_folder(folder_line_edit.text, true)
	)

	folder_line_edit.text_submitted.connect(func(t: String): _scan_folder(t, true))
	body_option_btn.item_selected.connect(_on_body_option_selected)
	ingest_planet_btn.pressed.connect(_on_ingest_pressed)
	toggle_grid_btn.pressed.connect(_on_toggle_grid_pressed)

	sea_slider.value_changed.connect(_on_slider_value_changed)
	sea_slider.drag_ended.connect(_on_sea_slider_drag_ended)
	value_display_btn.pressed.connect(_on_value_display_clicked)
	value_line_edit.text_submitted.connect(_on_value_line_edit_submitted)
	value_line_edit.focus_exited.connect(_on_value_line_edit_focus_exited)
	minus_step_btn.pressed.connect(func(): _step_sea_level(-0.00005))
	plus_step_btn.pressed.connect(func(): _step_sea_level(0.00005))
	sc_default_btn.pressed.connect(_on_sc_default_pressed)
	commit_sea_level_btn.pressed.connect(_on_commit_sea_level_pressed)

	save_config_btn.pressed.connect(_on_save_config_btn_pressed)
	load_config_btn.pressed.connect(_on_load_config_btn_pressed)
	back_to_menu_btn.pressed.connect(_on_back_to_menu_pressed)

	# Globe climate, rivers, season & 100k-year orbital cycle signals
	var mode_buttons := [
		[climate_off_btn, 0],
		[climate_temp_btn, 1],
		[climate_moisture_btn, 2],
		[climate_biome_btn, 3],
		[climate_swing_btn, 4],
	]
	for entry in mode_buttons:
		var btn: Button = entry[0]
		var mode_val: int = entry[1]
		if btn != null:
			btn.pressed.connect(_on_climate_mode_selected.bind(mode_val))
	if toggle_rivers_btn != null:
		toggle_rivers_btn.pressed.connect(_on_toggle_rivers_pressed)
	if season_day_slider != null:
		season_day_slider.value_changed.connect(_on_season_day_changed)
	if cycle_kyr_slider != null:
		cycle_kyr_slider.value_changed.connect(_on_cycle_kyr_changed)
	if cycle_strip != null:
		cycle_strip.kyr_changed.connect(_on_cycle_strip_scrubbed)
	if jump_golden_btn != null:
		jump_golden_btn.pressed.connect(_on_jump_golden_pressed)
	if jump_datum_btn != null:
		jump_datum_btn.pressed.connect(_on_jump_datum_pressed)
	if editor_climate_seed_input != null:
		editor_climate_seed_input.text_submitted.connect(func(_t: String): _apply_editor_climate_seed())
		editor_climate_seed_input.focus_exited.connect(_apply_editor_climate_seed)
	if editor_random_seed_btn != null:
		editor_random_seed_btn.pressed.connect(_on_roll_editor_seed_pressed)


func _find_planet_and_camera() -> void:
	planet_3d_node = find_child("Planet", true, false)
	camera_node = find_child("Camera3D", true, false) as Camera3D

	# Enable triangle inspection & route preview in Planet Editor, while disabling campaign region activation
	if camera_node != null:
		if "enable_triangle_selection" in camera_node:
			camera_node.enable_triangle_selection = true
		if "enable_region_activation" in camera_node:
			camera_node.enable_region_activation = false
		if "show_active_regions" in camera_node:
			camera_node.show_active_regions = false
		if camera_node.has_signal("triangle_selected"):
			if not camera_node.is_connected("triangle_selected", on_triangle_selected):
				camera_node.connect("triangle_selected", on_triangle_selected)
		if camera_node.has_method("clear_selection"):
			camera_node.call("clear_selection")
		if camera_node.has_method("clear_active_regions_highlights"):
			camera_node.call("clear_active_regions_highlights")

	# Hide grid by default on initial instantiation
	_apply_grid_visibility()
	if planet_3d_node != null and planet_3d_node.has_method("clear_l2_triangle_selection"):
		planet_3d_node.call("clear_l2_triangle_selection")


func _initial_load() -> void:
	var earth_path := "C:/Users/User/Desktop/CAPITALIST/Earth/"
	if DirAccess.dir_exists_absolute(earth_path):
		folder_line_edit.text = earth_path
		_scan_folder(earth_path, true)
	else:
		folder_line_edit.text = "res://assets/0.6 atm"
		_scan_folder("res://assets/0.6 atm", true)


func _on_folder_selected(dir_path: String) -> void:
	folder_line_edit.text = dir_path
	_scan_folder(dir_path, true)


func _scan_folder(dir_path: String, auto_ingest: bool = true) -> void:
	var clean := dir_path.strip_edges().replace("\\", "/")
	current_folder = clean

	sc_file_label.text = "SC Catalog: (Searching...)"
	sc_file_label.add_theme_color_override("font_color", Color(0.9, 0.7, 0.2))
	bump_file_label.text = "Bump Map: (Searching...)"
	bump_file_label.add_theme_color_override("font_color", Color(0.9, 0.7, 0.2))

	body_option_btn.clear()
	current_sc_path = ""
	current_bump_path = ""

	var dir := DirAccess.open(clean)
	if dir == null:
		sc_file_label.text = "SC Catalog: Could not open folder"
		sc_file_label.add_theme_color_override("font_color", Color(0.9, 0.3, 0.3))
		bump_file_label.text = "Bump Map: Folder not found"
		bump_file_label.add_theme_color_override("font_color", Color(0.9, 0.3, 0.3))
		return

	dir.list_dir_begin()
	var file_name := dir.get_next()
	while not file_name.is_empty():
		if not dir.current_is_dir():
			var lower := file_name.to_lower()
			if lower.ends_with(".sc"):
				current_sc_path = file_name
			elif lower.contains("bump"):
				# Priority 1: .png (highest priority)
				if lower.ends_with(".png"):
					current_bump_path = file_name
				# Priority 2: .jpg / .jpeg / .webp (only if no .png found yet; never .tif)
				elif current_bump_path.is_empty() and (lower.ends_with(".jpg") or lower.ends_with(".jpeg") or lower.ends_with(".webp")):
					current_bump_path = file_name
		file_name = dir.get_next()

	if current_bump_path.is_empty():
		if dir.file_exists("surface_bump.png"):
			current_bump_path = "surface_bump.png"
		elif dir.file_exists("Earth_bump.png"):
			current_bump_path = "Earth_bump.png"

	if not current_sc_path.is_empty():
		sc_file_label.text = "SC Catalog: " + current_sc_path
		sc_file_label.add_theme_color_override("font_color", Color(0.4, 0.9, 0.5))
	else:
		sc_file_label.text = "SC Catalog: Not found (*.sc)"
		sc_file_label.add_theme_color_override("font_color", Color(0.9, 0.3, 0.3))

	if not current_bump_path.is_empty():
		bump_file_label.text = "Bump Map: " + current_bump_path
		bump_file_label.add_theme_color_override("font_color", Color(0.4, 0.9, 0.5))
	else:
		bump_file_label.text = "Bump Map: Not found (*bump*.*)"
		bump_file_label.add_theme_color_override("font_color", Color(0.9, 0.3, 0.3))

	# Populate bodies from .sc
	if planet_3d_node != null and planet_3d_node.has_method("get_available_planet_bodies"):
		var bodies: PackedStringArray = planet_3d_node.call("get_available_planet_bodies", clean)
		if not bodies.is_empty():
			for b in bodies:
				body_option_btn.add_item(b)

			# Auto-select Earth or A2 if present
			var selected_idx := 0
			for i in range(bodies.size()):
				var b_lower := bodies[i].to_lower()
				if b_lower == "earth" or b_lower == "a2":
					selected_idx = i
					break
			body_option_btn.selected = selected_idx
			body_line_edit.text = bodies[selected_idx]
			current_body_name = bodies[selected_idx]
		else:
			# Fallback default
			body_option_btn.add_item("Earth")
			body_option_btn.add_item("A2")
			body_line_edit.text = "Earth"
			current_body_name = "Earth"

	# Auto-ingest if requested and files were discovered
	if auto_ingest and not current_sc_path.is_empty():
		_load_planet_into_globe(clean, current_body_name)


func _on_body_option_selected(idx: int) -> void:
	if idx >= 0 and idx < body_option_btn.item_count:
		var name_str := body_option_btn.get_item_text(idx)
		body_line_edit.text = name_str
		current_body_name = name_str
		_load_planet_into_globe(current_folder, current_body_name)


func _on_ingest_pressed() -> void:
	var target_body := body_line_edit.text.strip_edges()
	if target_body.is_empty():
		target_body = current_body_name
	_load_planet_into_globe(current_folder, target_body)


func _on_toggle_grid_pressed() -> void:
	is_grid_on = not is_grid_on
	_apply_grid_visibility()


func _apply_grid_visibility() -> void:
	if planet_3d_node != null:
		if planet_3d_node.has_method("set_grid_visible"):
			planet_3d_node.call("set_grid_visible", 1 if is_grid_on else 0)
		var grid_child := planet_3d_node.find_child("GridWireframe", true, false) as MeshInstance3D
		if grid_child != null:
			grid_child.visible = is_grid_on
			if grid_child.mesh != null and grid_child.mesh.get_surface_count() > 0:
				var mat := grid_child.mesh.surface_get_material(0) as StandardMaterial3D
				if mat != null:
					mat.albedo_color = Color(0.80, 0.48, 0.96, 0.62 if is_grid_on else 0.0)
	_update_grid_ui()


func _update_grid_ui() -> void:
	if toggle_grid_btn != null:
		toggle_grid_btn.text = "100km Grid: " + ("ON" if is_grid_on else "OFF")
		toggle_grid_btn.modulate = Color(0.4, 0.9, 0.6) if is_grid_on else Color(0.85, 0.85, 0.85)


func _load_planet_into_globe(folder: String, body: String) -> void:
	if planet_3d_node == null:
		return

	_show_status("Loading planet: %s (%s)..." % [body, folder], Color(0.3, 0.8, 1.0))

	var ok: bool = false
	if planet_3d_node.has_method("load_planet_from_folder"):
		ok = bool(planet_3d_node.call("load_planet_from_folder", folder, body))

	if ok:
		current_folder = folder
		current_body_name = body
		folder_line_edit.text = folder
		body_line_edit.text = body

		if planet_3d_node.has_method("get_planet_radius_km"):
			planet_radius_km = float(planet_3d_node.call("get_planet_radius_km"))
		if planet_3d_node.has_method("get_default_sea_level"):
			sc_default_sea_level = float(planet_3d_node.call("get_default_sea_level"))
		if planet_3d_node.has_method("get_sea_level"):
			current_sea_level = float(planet_3d_node.call("get_sea_level"))

		is_sea_level_committed = false
		era_effective_sea_level = current_sea_level
		selected_triangle_id = -1

		# Clear cached river meshes for previous planet
		_clear_river_meshes()

		# Ensure grid visibility matches setting (hidden by default)
		_apply_grid_visibility()

		if camera_node != null:
			if camera_node.has_method("reset_camera"):
				camera_node.call("reset_camera")
			if "enable_triangle_selection" in camera_node:
				camera_node.enable_triangle_selection = true
			if "enable_region_activation" in camera_node:
				camera_node.enable_region_activation = false
			if "show_active_regions" in camera_node:
				camera_node.show_active_regions = false
			if camera_node.has_method("clear_selection"):
				camera_node.call("clear_selection")
			if camera_node.has_method("clear_active_regions_highlights"):
				camera_node.call("clear_active_regions_highlights")

		sea_slider.set_value_no_signal(current_sea_level)
		_sync_climate_and_cycle_from_backend(true)
		if is_rivers_on:
			_apply_rivers_visibility()
		if climate_mode != 0:
			_apply_climate_overlay()
		_update_metrics_ui()
		_update_commit_ui()
		_show_status("Planet '%s' generated successfully!" % body, Color(0.4, 0.9, 0.5))
	else:
		_show_status("Failed to generate planet from %s" % folder, Color(0.9, 0.3, 0.3))


func _update_metrics_ui() -> void:
	planet_name_label.text = "Body: %s" % current_body_name.to_upper()
	radius_label.text = "Radius: %.1f km" % planet_radius_km

	var tri_count := 0
	if planet_3d_node != null and planet_3d_node.has_method("get_triangle_count"):
		tri_count = int(planet_3d_node.call("get_triangle_count"))
	triangles_label.text = "L2 Triangles: %s" % _format_number(tri_count)

	var display_sea := era_effective_sea_level if absf(era_sea_level_m) >= 0.2 else current_sea_level
	var ocean_pct := _estimate_ocean_pct(display_sea)
	if absf(era_sea_level_m) >= 0.2:
		balance_label.text = "Surface Balance: %.1f%% Ocean | %.1f%% Land (%+.0fm)" % [ocean_pct, 100.0 - ocean_pct, era_sea_level_m]
	else:
		balance_label.text = "Surface Balance: %.1f%% Ocean | %.1f%% Land" % [ocean_pct, 100.0 - ocean_pct]

	value_display_btn.text = "[ %.5f ]" % current_sea_level


func _update_commit_ui() -> void:
	if is_sea_level_committed:
		commit_sea_level_btn.text = "⚓ COMMITTED: %.5f [Click to Unlock]" % current_sea_level
		commit_sea_level_btn.modulate = Color(0.4, 0.9, 0.6)
		sea_slider.editable = false
		minus_step_btn.disabled = true
		plus_step_btn.disabled = true
		sc_default_btn.disabled = true
	else:
		commit_sea_level_btn.text = "⚓ Commit Sea Level (%.5f)" % current_sea_level
		commit_sea_level_btn.modulate = Color(1.0, 1.0, 1.0)
		sea_slider.editable = true
		minus_step_btn.disabled = false
		plus_step_btn.disabled = false
		sc_default_btn.disabled = false


func _is_earth_like() -> bool:
	var lower := current_body_name.to_lower()
	if lower.contains("earth"):
		return true
	if sc_default_sea_level > 0.35:
		return true
	return false


func _estimate_ocean_pct(lvl: float) -> float:
	if planet_3d_node != null and planet_3d_node.has_method("get_ocean_percentage"):
		var measured = planet_3d_node.call("get_ocean_percentage", lvl)
		if measured != null and float(measured) >= 0.0:
			return clampf(float(measured), 0.0, 100.0)

	var is_earth := _is_earth_like()
	var norm_datum := sc_default_sea_level if sc_default_sea_level > 0.0 else (0.559 if is_earth else 0.183)
	var base := 72.1 if is_earth else 7.8
	if lvl <= norm_datum:
		var ratio := lvl / maxf(norm_datum, 0.0001)
		return clampf(ratio * base, 0.0, 100.0)
	else:
		var t := (lvl - norm_datum) / maxf(1.0 - norm_datum, 0.0001)
		return clampf(base + t * (100.0 - base), 0.0, 100.0)


func _on_slider_value_changed(val: float) -> void:
	if is_sea_level_committed:
		return
	current_sea_level = val
	era_effective_sea_level = val
	era_sea_level_m = 0.0
	if planet_3d_node != null and planet_3d_node.has_method("set_sea_level"):
		planet_3d_node.call("set_sea_level", val)
	_update_metrics_ui()
	_update_commit_ui()


func _on_sea_slider_drag_ended(_value_changed: bool) -> void:
	if is_sea_level_committed:
		return
	_refresh_planet_layers_after_datum_change()


func _step_sea_level(delta_val: float) -> void:
	if is_sea_level_committed:
		return
	var new_val = clampf(current_sea_level + delta_val, 0.0, 1.0)
	sea_slider.value = new_val
	_refresh_planet_layers_after_datum_change()


func _on_sc_default_pressed() -> void:
	if is_sea_level_committed:
		return
	sea_slider.value = sc_default_sea_level
	_refresh_planet_layers_after_datum_change()


func _on_value_display_clicked() -> void:
	if is_sea_level_committed:
		return
	value_display_btn.hide()
	value_line_edit.text = "%.5f" % current_sea_level
	value_line_edit.show()
	value_line_edit.grab_focus()
	value_line_edit.select_all()


func _on_value_line_edit_submitted(new_text: String) -> void:
	value_line_edit.hide()
	value_display_btn.show()
	var clean := new_text.strip_edges()
	if clean.is_valid_float():
		var val := clampf(float(clean), 0.0, 1.0)
		sea_slider.value = val
		_refresh_planet_layers_after_datum_change()


func _on_value_line_edit_focus_exited() -> void:
	if value_line_edit.visible:
		_on_value_line_edit_submitted(value_line_edit.text)


func _on_commit_sea_level_pressed() -> void:
	if is_sea_level_committed:
		# Unlock
		is_sea_level_committed = false
		if planet_3d_node != null and planet_3d_node.has_method("uncommit_sea_level"):
			planet_3d_node.call("uncommit_sea_level")
		_show_status("Sea level unlocked. Adjust slider to calibrate datum.", Color(1.0, 0.8, 0.3))
	else:
		# Commit
		is_sea_level_committed = true
		if planet_3d_node != null and planet_3d_node.has_method("commit_sea_level"):
			planet_3d_node.call("commit_sea_level", current_sea_level)
		_refresh_planet_layers_after_datum_change()
		_show_status("Sea level datum COMMITTED at %.5f!" % current_sea_level, Color(0.4, 0.9, 0.5))

	_update_commit_ui()


func _refresh_planet_layers_after_datum_change() -> void:
	_clear_river_meshes()
	_sync_climate_and_cycle_from_backend(false)
	if is_rivers_on:
		_apply_rivers_visibility()
	if climate_mode != 0:
		_apply_climate_overlay()
	else:
		_apply_cycle_sea_preview()
	if selected_triangle_id >= 0:
		on_triangle_selected(selected_triangle_id)


# =============================================================================
# GLOBE FEATURES: CLIMATE OVERLAYS, RIVERS, SEASONS, 100K CYCLE & INSPECTION
# =============================================================================

func _sync_climate_and_cycle_from_backend(reset_to_datum: bool = false) -> void:
	if planet_3d_node == null:
		return
	if planet_3d_node.has_method("get_climate_summary"):
		var raw = planet_3d_node.call("get_climate_summary")
		if raw is Dictionary and not raw.is_empty():
			is_tidally_locked = bool(raw.get("is_tidally_locked", false))
			has_climate_cycle = bool(raw.get("has_climate_cycle", true))
			master_period_kyr = maxf(10.0, float(raw.get("master_period_kyr", 100.0)))
			window_start_kyr = float(raw.get("window_start_kyr", master_period_kyr * 0.80))
			window_end_kyr = float(raw.get("window_end_kyr", window_start_kyr + 15.0))
			baseline_kyr = float(raw.get("baseline_kyr", window_start_kyr + 14.025))
			if reset_to_datum:
				current_cycle_kyr = baseline_kyr
			else:
				current_cycle_kyr = clampf(current_cycle_kyr, 0.0, master_period_kyr)
			if editor_climate_seed_input != null and raw.has("climate_seed"):
				var s_txt := str(raw.get("climate_seed", "0"))
				if not editor_climate_seed_input.has_focus():
					editor_climate_seed_input.text = s_txt

	if planet_3d_node.has_method("get_climate_cycle_curve") and cycle_strip != null:
		var curve = planet_3d_node.call("get_climate_cycle_curve", 320)
		if curve is Dictionary and not curve.is_empty():
			cycle_strip.set_curve_data(curve)

	_updating_climate_ui = true
	if cycle_kyr_slider != null:
		cycle_kyr_slider.min_value = 0.0
		cycle_kyr_slider.max_value = master_period_kyr
		cycle_kyr_slider.value = clampf(current_cycle_kyr, 0.0, master_period_kyr)
	if cycle_strip != null:
		cycle_strip.set_current_kyr(current_cycle_kyr)
	_updating_climate_ui = false

	_sync_cycle_era_info()
	_sync_season_and_cycle_ui()
	_update_climate_legend()


func _sync_cycle_era_info() -> void:
	if planet_3d_node != null and planet_3d_node.has_method("get_era_info_at_kyr"):
		var raw = planet_3d_node.call("get_era_info_at_kyr", current_cycle_kyr)
		if raw is Dictionary and not raw.is_empty():
			era_sea_level_m = float(raw.get("sea_level_m", 0.0))
			era_effective_sea_level = float(raw.get("effective_sea_level", current_sea_level))
			era_temp_offset_c = float(raw.get("temp_offset_c", 0.0))
			era_obliquity_delta_deg = float(raw.get("obliquity_delta_deg", 0.0))
			era_precession_index = float(raw.get("precession_monsoon_index", 0.0))
			era_name = str(raw.get("era_name", "Interglacial Plateau"))
			has_climate_cycle = bool(raw.get("has_climate_cycle", true))
			return
	era_effective_sea_level = current_sea_level
	era_sea_level_m = 0.0


func _apply_cycle_sea_preview() -> void:
	if planet_3d_node != null and planet_3d_node.has_method("set_era_sea_level_preview_at_kyr"):
		era_effective_sea_level = float(planet_3d_node.call("set_era_sea_level_preview_at_kyr", current_cycle_kyr))
	_update_metrics_ui()


func _apply_climate_overlay() -> void:
	if planet_3d_node == null:
		return
	if planet_3d_node.has_method("update_climate_overlay_at_kyr"):
		planet_3d_node.call("update_climate_overlay_at_kyr", climate_mode, orbital_phase, current_cycle_kyr)
	elif planet_3d_node.has_method("update_climate_overlay"):
		var he_est := (current_cycle_kyr - window_start_kyr) * 1000.0 - 2000.0
		planet_3d_node.call("update_climate_overlay", climate_mode, orbital_phase, he_est)
	elif climate_legend_label != null and climate_mode != 0:
		climate_legend_label.text = "Climate overlay needs C++ Rebuild Project in Godot 4.7"


func _on_climate_mode_selected(mode_val: int) -> void:
	climate_mode = mode_val
	_sync_climate_mode_buttons()
	_apply_climate_overlay()
	_update_climate_legend()
	if selected_triangle_id >= 0:
		on_triangle_selected(selected_triangle_id)


func _sync_climate_mode_buttons() -> void:
	if climate_off_btn != null: climate_off_btn.button_pressed = (climate_mode == 0)
	if climate_temp_btn != null: climate_temp_btn.button_pressed = (climate_mode == 1)
	if climate_moisture_btn != null: climate_moisture_btn.button_pressed = (climate_mode == 2)
	if climate_biome_btn != null: climate_biome_btn.button_pressed = (climate_mode == 3)
	if climate_swing_btn != null: climate_swing_btn.button_pressed = (climate_mode == 4)


func _on_season_day_changed(value: float) -> void:
	if _updating_climate_ui:
		return
	orbital_phase = clampf((value - 1.0) / 365.0, 0.0, 0.9999)
	_sync_season_and_cycle_ui(false, false)
	if climate_mode >= 1 and climate_mode <= 3:
		_apply_climate_overlay()
	if selected_triangle_id >= 0:
		on_triangle_selected(selected_triangle_id)


func _on_cycle_kyr_changed(value: float) -> void:
	if _updating_climate_ui:
		return
	current_cycle_kyr = clampf(value, 0.0, master_period_kyr)
	if cycle_strip != null:
		cycle_strip.set_current_kyr(current_cycle_kyr)
	_on_cycle_position_updated()


func _on_cycle_strip_scrubbed(kyr: float) -> void:
	current_cycle_kyr = clampf(kyr, 0.0, master_period_kyr)
	_updating_climate_ui = true
	if cycle_kyr_slider != null:
		cycle_kyr_slider.value = current_cycle_kyr
	_updating_climate_ui = false
	_on_cycle_position_updated()


func _on_cycle_position_updated() -> void:
	_sync_cycle_era_info()
	_sync_season_and_cycle_ui(false, false)
	_apply_cycle_sea_preview()
	if climate_mode != 0:
		_apply_climate_overlay()
	if selected_triangle_id >= 0:
		on_triangle_selected(selected_triangle_id)


func _on_jump_golden_pressed() -> void:
	# Jump to ~3500 HE (mid-early Climatic Optimum inside the 15k Golden Window)
	current_cycle_kyr = clampf(window_start_kyr + 5.5, 0.0, master_period_kyr)
	_updating_climate_ui = true
	if cycle_kyr_slider != null:
		cycle_kyr_slider.value = current_cycle_kyr
	if cycle_strip != null:
		cycle_strip.set_current_kyr(current_cycle_kyr)
	_updating_climate_ui = false
	_on_cycle_position_updated()


func _on_jump_datum_pressed() -> void:
	current_cycle_kyr = clampf(baseline_kyr, 0.0, master_period_kyr)
	_updating_climate_ui = true
	if cycle_kyr_slider != null:
		cycle_kyr_slider.value = current_cycle_kyr
	if cycle_strip != null:
		cycle_strip.set_current_kyr(current_cycle_kyr)
	_updating_climate_ui = false
	_on_cycle_position_updated()


func _on_roll_editor_seed_pressed() -> void:
	var new_seed := SESSION_CONFIG.generate_random_climate_seed()
	if editor_climate_seed_input != null:
		editor_climate_seed_input.text = str(new_seed)
	_apply_editor_climate_seed()


func _apply_editor_climate_seed() -> void:
	if planet_3d_node == null or editor_climate_seed_input == null:
		return
	var raw_seed := editor_climate_seed_input.text.strip_edges()
	if planet_3d_node.has_method("set_climate_seed"):
		planet_3d_node.call("set_climate_seed", raw_seed)
		_sync_climate_and_cycle_from_backend(false)
		_apply_cycle_sea_preview()
		if climate_mode != 0:
			_apply_climate_overlay()
		if selected_triangle_id >= 0:
			on_triangle_selected(selected_triangle_id)
		_show_status("Previewing climate noise seed: %s" % (raw_seed if not raw_seed.is_empty() else "0 (default)"), Color(0.55, 0.88, 1.0))


func _format_day_and_season(phase: float) -> String:
	var p := phase - floorf(phase)
	if is_tidally_locked:
		var pct := int(round(p * 100.0))
		if p < 0.25: return "Orbit %d%%  ·  Eastward Libration" % pct
		if p < 0.50: return "Orbit %d%%  ·  Thermal Max" % pct
		if p < 0.75: return "Orbit %d%%  ·  Westward Libration" % pct
		return "Orbit %d%%  ·  Thermal Min" % pct

	var doy := int(clampf(floorf(p * 365.0), 0.0, 364.0))
	var rem := doy
	var month_idx := 0
	for i in range(12):
		if rem < MONTH_LEN[i]:
			month_idx = i
			break
		rem -= MONTH_LEN[i]
	var date_str := "%s %02d" % [MONTH_ABBR[month_idx], rem + 1]
	var season_str := ""
	if doy >= 65 and doy < 125:
		season_str = "N. Spring / S. Autumn"
	elif doy >= 125 and doy < 235:
		season_str = "N. Summer / S. Winter"
	elif doy >= 235 and doy < 295:
		season_str = "N. Autumn / S. Spring"
	else:
		season_str = "N. Winter / S. Summer"
	return "%s  ·  %s" % [date_str, season_str]


func _sync_season_and_cycle_ui(update_season_slider: bool = true, update_cycle_slider: bool = true) -> void:
	_updating_climate_ui = true
	if update_season_slider and season_day_slider != null:
		var p := orbital_phase - floorf(orbital_phase)
		season_day_slider.value = clampf(floorf(p * 365.0) + 1.0, 1.0, 365.0)
	if update_cycle_slider and cycle_kyr_slider != null:
		cycle_kyr_slider.value = clampf(current_cycle_kyr, 0.0, master_period_kyr)
	if season_label != null:
		season_label.text = _format_day_and_season(orbital_phase)
	if cycle_readout_label != null:
		var in_golden := (current_cycle_kyr >= window_start_kyr and current_cycle_kyr <= window_end_kyr)
		var he_tag := ""
		if in_golden:
			var he_int := int(round((current_cycle_kyr - window_start_kyr) * 1000.0 - 2000.0))
			he_tag = " [GOLDEN: %d HE]" % he_int
		cycle_readout_label.text = "Cycle %.1fk / %.1fk yr%s  ·  %s  ·  Sea %+.0fm  ·  %+.1f°C  ·  Tilt Δ %+.2f°" % [
			current_cycle_kyr, master_period_kyr, he_tag, era_name, era_sea_level_m, era_temp_offset_c, era_obliquity_delta_deg
		]
		cycle_readout_label.add_theme_color_override(
			"font_color",
			Color(0.45, 0.96, 0.64, 1.0) if in_golden else Color(0.68, 0.94, 1.0, 1.0)
		)
	_updating_climate_ui = false


func _update_climate_legend() -> void:
	if climate_legend_label == null:
		return
	match climate_mode:
		1:
			climate_legend_label.text = "Temp: Purple -35° | Blue -10° | Cyan 0° | Green 12° | Yellow 24° | Red 40°C"
		2:
			climate_legend_label.text = "Moisture: Brown Arid | Gold Semi-Arid | Green Wet | Blue Lush | White Snow"
		3:
			climate_legend_label.text = "Biomes + Snow: Ice | Tundra | Boreal | Forest | Steppe | Desert | Savanna | Rainforest"
		4:
			climate_legend_label.text = "Annual Swing: Blue <10° (Maritime) | Green 15° | Yellow 25° | Red 45°+ (Continental)"
		_:
			climate_legend_label.text = ""


func _on_toggle_rivers_pressed() -> void:
	is_rivers_on = not is_rivers_on
	_apply_rivers_visibility()


func _clear_river_meshes() -> void:
	if planet_3d_node == null:
		return
	for n in ["GlobalRiversTier1", "GlobalRiversTier2", "GlobalRiversTier3"]:
		var existing := planet_3d_node.get_node_or_null(NodePath(n)) as MeshInstance3D
		if existing != null:
			existing.mesh = null
			existing.visible = false


func _apply_rivers_visibility() -> void:
	if toggle_rivers_btn != null:
		toggle_rivers_btn.text = "Rivers: " + ("ON" if is_rivers_on else "OFF")
		toggle_rivers_btn.modulate = Color(0.45, 0.88, 1.0) if is_rivers_on else Color(0.85, 0.85, 0.85)
	if planet_3d_node == null:
		return
	var node_names := ["GlobalRiversTier1", "GlobalRiversTier2", "GlobalRiversTier3"]
	if not is_rivers_on:
		for n in node_names:
			var existing := planet_3d_node.get_node_or_null(NodePath(n))
			if existing is MeshInstance3D:
				(existing as MeshInstance3D).visible = false
		return

	if not planet_3d_node.has_method("get_global_river_lines"):
		if toggle_rivers_btn != null:
			toggle_rivers_btn.text = "Rivers: Rebuild C++"
		return

	var existing_t2 := planet_3d_node.get_node_or_null(NodePath("GlobalRiversTier2")) as MeshInstance3D
	if existing_t2 != null and existing_t2.mesh != null:
		for n in node_names:
			var e := planet_3d_node.get_node_or_null(NodePath(n))
			if e is MeshInstance3D:
				(e as MeshInstance3D).visible = true
		return

	var raw = planet_3d_node.call("get_global_river_lines", 4)
	if not (raw is Dictionary) or raw.is_empty():
		return
	var r_km := maxf(1.0, float(raw.get("radius_km", planet_radius_km)))
	var defs := [
		{"name": "GlobalRiversTier1", "key": "tier1", "lift": 16.0, "color": Color(0.28, 0.72, 0.96, 0.45), "prio": 14},
		{"name": "GlobalRiversTier2", "key": "tier2", "lift": 20.0, "color": Color(0.20, 0.78, 1.00, 0.78), "prio": 15},
		{"name": "GlobalRiversTier3", "key": "tier3", "lift": 24.0, "color": Color(0.35, 0.92, 1.00, 0.96), "prio": 16},
	]
	for d in defs:
		var dirs: PackedVector3Array = raw.get(d["key"], PackedVector3Array())
		if dirs.size() < 2:
			continue
		var verts := PackedVector3Array()
		verts.resize(dirs.size())
		var rad := r_km + float(d["lift"])
		for i in range(dirs.size()):
			verts[i] = dirs[i].normalized() * rad
		var arrays: Array = []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = verts
		var mesh := ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_LINES, arrays)
		var mi := planet_3d_node.get_node_or_null(NodePath(d["name"])) as MeshInstance3D
		if mi == null:
			mi = MeshInstance3D.new()
			mi.name = d["name"]
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			var mat := StandardMaterial3D.new()
			mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
			mat.albedo_color = d["color"]
			mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			mat.cull_mode = BaseMaterial3D.CULL_DISABLED
			mat.render_priority = int(d["prio"])
			mi.material_override = mat
			planet_3d_node.add_child(mi)
		mi.mesh = mesh
		mi.visible = true


func _format_triangle_nav_suffix(triangle_id: int) -> String:
	if planet_3d_node == null or not planet_3d_node.has_method("get_triangle_nav_info"):
		return ""
	var raw = planet_3d_node.call("get_triangle_nav_info", triangle_id)
	if not (raw is Dictionary) or raw.is_empty():
		return ""
	var land_pct := int(round(float(raw.get("land_pct", 0.0))))
	var t_idx := int(raw.get("terrain_index", 0))
	var mult := float(raw.get("land_cost_mult", 1.0))
	var depths := [int(raw.get("depth_ab", 0)), int(raw.get("depth_bc", 0)), int(raw.get("depth_ca", 0))]
	var min_d := 4
	for d in depths:
		if d > 0 and d < min_d:
			min_d = d
	var depth_str := ""
	if min_d == 1:
		depth_str = " · Sea: Shallow"
	elif min_d == 2:
		depth_str = " · Sea: Shelf"
	elif min_d == 3:
		depth_str = " · Sea: Deep"
	return " · Land %d%% · Terrain %d (%.2fx)%s" % [land_pct, t_idx, mult, depth_str]


func _format_triangle_climate_line(triangle_id: int) -> String:
	if planet_3d_node == null or triangle_id < 0:
		return ""
	var craw = null
	if planet_3d_node.has_method("get_triangle_climate_info_at_kyr"):
		craw = planet_3d_node.call("get_triangle_climate_info_at_kyr", triangle_id, orbital_phase, current_cycle_kyr)
	elif planet_3d_node.has_method("get_triangle_climate_info"):
		var he_est := (current_cycle_kyr - window_start_kyr) * 1000.0 - 2000.0
		craw = planet_3d_node.call("get_triangle_climate_info", triangle_id, orbital_phase, he_est)
	if not (craw is Dictionary) or craw.is_empty():
		return ""
	var temp_c := float(craw.get("temp_c", 0.0))
	var t_min := float(craw.get("min_temp_c", 0.0))
	var t_max := float(craw.get("max_temp_c", 0.0))
	var moist := float(craw.get("moisture", 0.0))
	var b_name := str(craw.get("biome_name", ""))
	var elev_km := float(craw.get("elev_km", 0.0))
	var coast_km := int(round(float(craw.get("ocean_dist_km", 0.0))))
	var swing_c := float(craw.get("temp_swing_c", 0.0))
	var lat := float(craw.get("lat_deg", 0.0))
	var lon := float(craw.get("lon_deg", 0.0))
	var snow := float(craw.get("snow_chance", 0.0))
	var snow_tag := " · Snow" if snow >= 0.45 else ""
	return "#%d (%.1f°, %.1f°) · %s · %.1f°C (%.0f..%.0f, Δ%.0f°) · M %.2f%s · %.1fkm elev · %dkm sea" % [
		triangle_id, lat, lon, b_name, temp_c, t_min, t_max, swing_c, moist, snow_tag, elev_km, coast_km
	]


func on_triangle_selected(triangle_id: int) -> void:
	selected_triangle_id = triangle_id
	if selected_region_label != null:
		if triangle_id >= 0:
			var nav_suffix := _format_triangle_nav_suffix(triangle_id)
			selected_region_label.text = "L2 Triangle #%d%s" % [triangle_id, nav_suffix]
			selected_region_label.tooltip_text = selected_region_label.text
		else:
			selected_region_label.text = "Click globe to inspect L2 triangle climate & terrain"
	if selected_climate_label != null:
		var line := _format_triangle_climate_line(triangle_id)
		selected_climate_label.text = line
		selected_climate_label.tooltip_text = line


func on_routes_updated(selected_ids: Array, active_id: int, route_data: Dictionary) -> void:
	if selected_ids.is_empty():
		selected_triangle_id = -1
		if selected_region_label != null:
			selected_region_label.text = "Click globe to inspect L2 triangle climate & terrain"
		if selected_climate_label != null:
			selected_climate_label.text = ""
	elif active_id >= 0:
		selected_triangle_id = active_id
		if selected_climate_label != null:
			var line := _format_triangle_climate_line(active_id)
			selected_climate_label.text = line
			selected_climate_label.tooltip_text = line

	if route_summary_label == null:
		return
	if selected_ids.size() < 2:
		route_summary_label.visible = false
		route_summary_label.text = ""
		return

	var air_info: Dictionary = route_data.get("air", {})
	var air_km := float(air_info.get("total_km", 0.0))
	var parts := PackedStringArray()
	parts.append("Air (Yellow): %s km" % _format_number(int(round(air_km))))

	var water_info: Dictionary = route_data.get("water", {})
	if bool(water_info.get("valid", false)):
		var w_total := maxf(1.0, float(water_info.get("total_km", 0.0)))
		var w_pct := int(round(100.0 * float(water_info.get("water_km", 0.0)) / w_total))
		var w_depth := str(water_info.get("min_depth_name", "N/A"))
		parts.append("Water (Cyan): %s km (%d%% sea, %s)" % [_format_number(int(round(w_total))), w_pct, w_depth])
	else:
		parts.append("Water (Cyan): N/A")

	var land_info: Dictionary = route_data.get("land", {})
	if bool(land_info.get("valid", false)):
		var l_total := maxf(1.0, float(land_info.get("total_km", 0.0)))
		var l_pct := int(round(100.0 * float(land_info.get("land_km", 0.0)) / l_total))
		parts.append("Land (Orange): %s km (%d%% land)" % [_format_number(int(round(l_total))), l_pct])
	else:
		parts.append("Land (Orange): N/A")

	route_summary_label.text = "  |  ".join(parts)
	route_summary_label.tooltip_text = route_summary_label.text
	route_summary_label.visible = true


func _on_save_config_btn_pressed() -> void:
	# Suggest a name
	var suggested: String
	if current_body_name.to_lower() == "earth":
		if current_sea_level < sc_default_sea_level - 0.001:
			suggested = "Earth 10k BCE"
		else:
			suggested = "Earth Modern Era"
	else:
		suggested = "%s Calibrated" % current_body_name

	save_name_input.text = suggested
	save_name_dialog.popup_centered()


func _on_save_config_confirmed() -> void:
	var cfg_name := save_name_input.text.strip_edges()
	if cfg_name.is_empty():
		_show_status("Save failed: config name cannot be empty.", Color(0.9, 0.3, 0.3))
		return

	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg == null:
		_show_status("Error: SessionConfig singleton not available.", Color(0.9, 0.3, 0.3))
		return

	var config_dict := {
		"name": cfg_name,
		"folder": current_folder,
		"body_name": current_body_name,
		"sc_file": current_sc_path,
		"bump_texture": current_bump_path,
		"sea_level": current_sea_level,
		"sc_default_sea_level": sc_default_sea_level,
		"radius_km": planet_radius_km,
		"description": "Committed sea level %.5f (Radius: %.1f km)" % [current_sea_level, planet_radius_km]
	}

	var ok: bool = session_cfg.save_planet_config(config_dict)
	if ok:
		_show_status("Planet config '%s' saved to user://planet_configs!" % cfg_name, Color(0.4, 0.9, 0.5))
	else:
		_show_status("Failed to write config file.", Color(0.9, 0.3, 0.3))


func _on_load_config_btn_pressed() -> void:
	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg == null:
		return

	var configs: Array[Dictionary] = session_cfg.get_saved_planet_configs()
	load_item_list.clear()

	for cfg in configs:
		var name_str := str(cfg.get("name", "Unknown"))
		var datum := float(cfg.get("sea_level", 0.559))
		var body := str(cfg.get("body_name", "Earth"))
		load_item_list.add_item("%s  [%s | Datum: %.5f]" % [name_str, body, datum])
		load_item_list.set_item_metadata(load_item_list.item_count - 1, cfg)

	load_dialog.popup_centered()


func _on_load_config_confirmed() -> void:
	var selected := load_item_list.get_selected_items()
	if selected.is_empty():
		return

	var cfg = load_item_list.get_item_metadata(selected[0])
	if cfg is Dictionary:
		var folder := str(cfg.get("folder", ""))
		var body := str(cfg.get("body_name", "Earth"))
		var sea_lvl := float(cfg.get("sea_level", 0.559))

		_load_planet_into_globe(folder, body)
		if cfg.has("sc_default_sea_level"):
			sc_default_sea_level = float(cfg.get("sc_default_sea_level", 0.559))
		current_sea_level = sea_lvl
		sea_slider.set_value_no_signal(sea_lvl)
		if planet_3d_node != null and planet_3d_node.has_method("set_sea_level"):
			planet_3d_node.call("set_sea_level", sea_lvl)

		is_sea_level_committed = true
		if planet_3d_node != null and planet_3d_node.has_method("commit_sea_level"):
			planet_3d_node.call("commit_sea_level", sea_lvl)

		_refresh_planet_layers_after_datum_change()
		_update_metrics_ui()
		_update_commit_ui()
		_show_status("Loaded planet config: '%s'" % str(cfg.get("name", "")), Color(0.4, 0.9, 0.5))


func _on_back_to_menu_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Menus/MainMenu.tscn")


func _show_status(msg: String, color: Color = Color.WHITE) -> void:
	if status_toast_label != null:
		status_toast_label.text = msg
		status_toast_label.add_theme_color_override("font_color", color)


func _format_number(n: int) -> String:
	var s := str(n)
	var res := ""
	var count := 0
	for i in range(s.length() - 1, -1, -1):
		res = s[i] + res
		count += 1
		if count % 3 == 0 and i > 0:
			res = "," + res
	return res
