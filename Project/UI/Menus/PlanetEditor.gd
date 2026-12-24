extends Control

## PlanetEditor.gd
## Interactive 3D Planet Editor:
## - Native filesystem folder browsing & auto-discovery of .sc catalogs and bump textures
## - Dynamic body selection and 3D globe generation
## - 5-decimal precision sea level datum adjustment with live shader bathymetry
## - Commitment of sea level and saving/loading named Planet Configs (e.g. "Earth 10k BCE")

const GLOBE_3D_VIEW_SCENE := preload("res://UI/Components/Maps_scenes/Globe_scenes/Globe_3D_view.tscn")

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

# State
var planet_3d_node: Node = null
var camera_node: Camera3D = null
var current_folder: String = "C:/Users/User/Desktop/CAPITALIST/Earth/"
var current_sc_path: String = ""
var current_bump_path: String = ""
var current_body_name: String = "Earth"
var current_sea_level: float = 0.559
var sc_default_sea_level: float = 0.559
var is_sea_level_committed: bool = false
var planet_radius_km: float = 6378.14
var is_grid_on: bool = false

# Dialogs
var file_dialog: FileDialog
var save_name_dialog: ConfirmationDialog
var save_name_input: LineEdit
var load_dialog: ConfirmationDialog
var load_item_list: ItemList


func _ready() -> void:
	_setup_dialogs()
	_connect_ui_signals()
	_find_planet_and_camera()
	
	# Initial populate
	_update_grid_ui()
	call_deferred("_initial_load")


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


func _find_planet_and_camera() -> void:
	planet_3d_node = find_child("Planet", true, false)
	camera_node = find_child("Camera3D", true, false) as Camera3D

	# Turn off triangle selection, activation, and active region overlays in the editor
	if camera_node != null:
		if "enable_triangle_selection" in camera_node:
			camera_node.enable_triangle_selection = false
		if "enable_region_activation" in camera_node:
			camera_node.enable_region_activation = false
		if "show_active_regions" in camera_node:
			camera_node.show_active_regions = false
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

		# Ensure grid visibility matches setting (hidden by default)
		_apply_grid_visibility()

		if camera_node != null:
			if camera_node.has_method("reset_camera"):
				camera_node.call("reset_camera")
			if "enable_triangle_selection" in camera_node:
				camera_node.enable_triangle_selection = false
			if "enable_region_activation" in camera_node:
				camera_node.enable_region_activation = false
			if "show_active_regions" in camera_node:
				camera_node.show_active_regions = false
			if camera_node.has_method("clear_selection"):
				camera_node.call("clear_selection")
			if camera_node.has_method("clear_active_regions_highlights"):
				camera_node.call("clear_active_regions_highlights")

		sea_slider.set_value_no_signal(current_sea_level)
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

	var ocean_pct := _estimate_ocean_pct(current_sea_level)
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
	if planet_3d_node != null and planet_3d_node.has_method("set_sea_level"):
		planet_3d_node.call("set_sea_level", val)
	_update_metrics_ui()
	_update_commit_ui()


func _step_sea_level(delta_val: float) -> void:
	if is_sea_level_committed:
		return
	var new_val = clampf(current_sea_level + delta_val, 0.0, 1.0)
	sea_slider.value = new_val


func _on_sc_default_pressed() -> void:
	if is_sea_level_committed:
		return
	sea_slider.value = sc_default_sea_level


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
		_show_status("Sea level datum COMMITTED at %.5f!" % current_sea_level, Color(0.4, 0.9, 0.5))

	_update_commit_ui()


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
