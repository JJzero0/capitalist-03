extends Window

const REGION_TERRAIN_PREVIEW := preload("res://src/Region/RegionTerrainPreview.gd")

var activation_dialog: ConfirmationDialog
var source: Node = null
var pending_activation_planet: Node
var pending_activation_triangle_id: int = -1

var planet_node: Node = null
var camera_node: Camera3D = null

# UI Control references
@onready var planet_title_label: Label = %PlanetTitleLabel
@onready var stats_label: Label = %StatsLabel
@onready var grid_info_label: Label = %GridInfoLabel
@onready var selected_region_label: Label = %SelectedRegionLabel
@onready var route_summary_label: Label = %RouteSummaryLabel
@onready var toggle_grid_btn: Button = %ToggleGridButton
@onready var toggle_rivers_btn: Button = %ToggleRiversButton
@onready var activate_region_btn: Button = %ActivateRegionButton
@onready var open_region_view_btn: Button = %OpenRegionViewButton
@onready var climate_off_btn: Button = %ClimateOffButton
@onready var climate_temp_btn: Button = %ClimateTempButton
@onready var climate_moisture_btn: Button = %ClimateMoistureButton
@onready var climate_biome_btn: Button = %ClimateBiomeButton
@onready var climate_swing_btn: Button = %ClimateSwingButton
@onready var follow_clock_btn: Button = %FollowClockButton
@onready var season_day_slider: HSlider = %SeasonDaySlider
@onready var season_label: Label = %SeasonLabel
@onready var era_year_slider: HSlider = %EraYearSlider
@onready var era_label: Label = %EraLabel
@onready var climate_legend_label: Label = %ClimateLegendLabel
@onready var selected_climate_label: Label = %SelectedClimateLabel

var current_sea_level: float = 0.5604
var sc_default_sea_level: float = 0.5604
var is_grid_on: bool = false
var is_rivers_on: bool = false
var climate_mode: int = 0
var follow_clock: bool = true
var orbital_phase: float = 0.0
var era_he_year: float = 12025.0
var era_sea_level_m: float = 0.0
var era_effective_sea_level: float = 0.5604
var era_temp_offset_c: float = 0.0
var era_obliquity_delta_deg: float = 0.0
var era_cycle_kyr: float = 94.0
var era_master_period_kyr: float = 100.0
var era_precession_index: float = 0.0
var era_name: String = "Interglacial Plateau"
var has_climate_cycle: bool = true
var is_tidally_locked: bool = false
var climate_poll_accum: float = 0.0
var last_applied_phase: float = -1.0
var _updating_season_ui: bool = false
var planet_name: String = "A2"
var planet_radius_km: float = 9089.0
var l2_triangle_count: int = 242000
var l2_frequency: int = 110
var l2_avg_edge_km: float = 99.5

const MONTH_ABBR := ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
const MONTH_LEN := [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]


func _ready() -> void:
	close_requested.connect(_on_close_requested)
	_create_activation_dialog()
	_find_planet_and_camera()
	_connect_controls()
	call_deferred("_initialize_from_planet")


func _process(delta: float) -> void:
	if not follow_clock or planet_node == null:
		return
	climate_poll_accum += delta
	if climate_poll_accum < 0.25:
		return
	climate_poll_accum = 0.0
	if not planet_node.has_method("get_current_orbital_phase"):
		return
	var next_phase := float(planet_node.call("get_current_orbital_phase"))
	var next_he := era_he_year
	if planet_node.has_method("get_current_he_year"):
		next_he = float(planet_node.call("get_current_he_year"))
	if absf(next_phase - orbital_phase) >= 0.002 or absf(next_he - era_he_year) >= 1.0:
		orbital_phase = next_phase
		era_he_year = next_he
		_sync_era_info_from_backend()
		_sync_season_ui()
		_apply_era_sea_preview()
		if climate_mode >= 1 and climate_mode <= 3:
			_apply_climate_overlay()
		if pending_activation_triangle_id >= 0:
			on_triangle_selected(pending_activation_triangle_id)


func _create_activation_dialog() -> void:
	activation_dialog = ConfirmationDialog.new()
	activation_dialog.title = "Activate region?"
	activation_dialog.dialog_text = "Activate selected L2 region?"
	activation_dialog.confirmed.connect(_on_activate_region_confirmed)
	activation_dialog.canceled.connect(_stop_camera_drag)
	add_child(activation_dialog)

	activation_dialog.get_ok_button().text = "Activate"
	activation_dialog.get_cancel_button().text = "Cancel"


func _find_planet_and_camera() -> void:
	planet_node = find_child("Planet", true, false)
	camera_node = find_child("Camera3D", true, false) as Camera3D

	if camera_node != null and camera_node.has_signal("triangle_selected"):
		if not camera_node.is_connected("triangle_selected", on_triangle_selected):
			camera_node.connect("triangle_selected", on_triangle_selected)


func _connect_controls() -> void:
	if toggle_grid_btn != null and not toggle_grid_btn.pressed.is_connected(_on_toggle_grid_pressed):
		toggle_grid_btn.pressed.connect(_on_toggle_grid_pressed)

	if toggle_rivers_btn != null and not toggle_rivers_btn.pressed.is_connected(_on_toggle_rivers_pressed):
		toggle_rivers_btn.pressed.connect(_on_toggle_rivers_pressed)

	if activate_region_btn != null and not activate_region_btn.pressed.is_connected(_on_activate_region_button_pressed):
		activate_region_btn.pressed.connect(_on_activate_region_button_pressed)

	if open_region_view_btn != null and not open_region_view_btn.pressed.is_connected(_on_open_region_view_button_pressed):
		open_region_view_btn.pressed.connect(_on_open_region_view_button_pressed)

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
		if btn != null and not btn.pressed.is_connected(_on_climate_mode_selected.bind(mode_val)):
			btn.pressed.connect(_on_climate_mode_selected.bind(mode_val))

	if follow_clock_btn != null and not follow_clock_btn.toggled.is_connected(_on_follow_clock_toggled):
		follow_clock_btn.toggled.connect(_on_follow_clock_toggled)

	if season_day_slider != null and not season_day_slider.value_changed.is_connected(_on_season_day_changed):
		season_day_slider.value_changed.connect(_on_season_day_changed)

	if era_year_slider != null and not era_year_slider.value_changed.is_connected(_on_era_year_changed):
		era_year_slider.value_changed.connect(_on_era_year_changed)


func _get_session_main() -> Node:
	if is_instance_valid(source):
		return source
	return UIHelpers.find_parent_with_method(self, "get_session_planet_state")


func _is_earth_like() -> bool:
	var lower := planet_name.to_lower()
	if lower.contains("earth"):
		return true
	if sc_default_sea_level > 0.35:
		return true
	return false


func _initialize_from_planet() -> void:
	if planet_node == null:
		_find_planet_and_camera()

	if planet_node != null:
		if planet_node.has_method("get_planet_name"):
			var p_name := str(planet_node.call("get_planet_name")).strip_edges()
			if not p_name.is_empty():
				planet_name = p_name
		if planet_node.has_method("get_default_sea_level"):
			var d_lvl := float(planet_node.call("get_default_sea_level"))
			if d_lvl > 0.0:
				sc_default_sea_level = d_lvl
		if planet_node.has_method("get_sea_level"):
			current_sea_level = float(planet_node.call("get_sea_level"))
		if planet_node.has_method("get_planet_radius_km"):
			var r_km := float(planet_node.call("get_planet_radius_km"))
			if r_km > 0.0:
				planet_radius_km = r_km
		if planet_node.has_method("get_average_side_km"):
			var raw_side = planet_node.call("get_average_side_km")
			if raw_side != null and float(raw_side) > 0.0:
				l2_avg_edge_km = float(raw_side)

	# Reconcile authoritatively with session_main (single source of truth)
	var session := _get_session_main()
	if session != null and session.has_method("get_session_planet_state"):
		var st: Dictionary = session.call("get_session_planet_state")
		if bool(st.get("has_planet", false)):
			var s_body := str(st.get("body_name", "")).strip_edges()
			if not s_body.is_empty():
				if planet_node != null and planet_node.has_method("get_planet_name"):
					var rendered_name := str(planet_node.call("get_planet_name")).strip_edges()
					if rendered_name != s_body and planet_node.has_method("reload_mesh"):
						planet_node.call("reload_mesh")
				planet_name = s_body
			current_sea_level = float(st.get("sea_level", current_sea_level))
			var s_def := float(st.get("sc_default_sea_level", 0.0))
			if s_def > 0.0:
				sc_default_sea_level = s_def
			var s_rad := float(st.get("radius_km", 0.0))
			if s_rad > 0.0:
				planet_radius_km = s_rad
			var s_freq := int(st.get("l2_frequency", 0))
			if s_freq > 0:
				l2_frequency = s_freq
			var s_tris := int(st.get("l2_triangle_count", 0))
			if s_tris > 0:
				l2_triangle_count = s_tris

	# Sea level is fixed in-game (editable only in Planet Editor); ensure runtime datum is committed
	if planet_node != null:
		if planet_node.has_method("commit_sea_level"):
			planet_node.call("commit_sea_level", current_sea_level)
		elif planet_node.has_method("set_sea_level"):
			planet_node.call("set_sea_level", current_sea_level)

	# Guard catalog baseline datum
	if sc_default_sea_level <= 0.0:
		sc_default_sea_level = 0.5604 if _is_earth_like() else 0.183

	# Exact geodesic formula matching PlanetRuntime.cpp calculate_l2_mesh_stats()
	var safe_r := planet_radius_km if planet_radius_km > 0.0 else 9089.0
	var planet_area := 4.0 * PI * safe_r * safe_r
	var tri_area := (sqrt(3.0) / 4.0) * 100.0 * 100.0
	var ideal_tris := planet_area / tri_area
	l2_frequency = int(ceil(sqrt(ideal_tris / 20.0)))
	if l2_frequency < 1:
		l2_frequency = 1
	l2_triangle_count = 20 * l2_frequency * l2_frequency
	if l2_avg_edge_km <= 0.0:
		l2_avg_edge_km = sqrt(planet_area / (float(l2_triangle_count) * (sqrt(3.0) / 4.0)))

	_apply_grid_visibility()
	_update_planet_shader_sea_level()
	_sync_climate_from_backend()
	_update_hud_display()


func _update_hud_display() -> void:
	if planet_title_label != null:
		var sea_str := "%.5f" % era_effective_sea_level
		if absf(era_sea_level_m) >= 0.2:
			sea_str += " (%+.0fm vs datum)" % era_sea_level_m
		planet_title_label.text = "PLANET: %s  (Radius: %.1f km | Sea Level: %s)" % [
			planet_name.to_upper(), planet_radius_km, sea_str
		]

	var ocean_pct := _estimate_ocean_pct(era_effective_sea_level)
	var land_pct := 100.0 - ocean_pct

	if stats_label != null:
		stats_label.text = "Surface Balance:   %.1f%% Ocean   |   %.1f%% Dry Land" % [ocean_pct, land_pct]

	if grid_info_label != null:
		grid_info_label.text = "L2 Geodesic Grid: Frequency %d  |  %s Triangles  |  ~%.1f km Edge" % [
			l2_frequency, _format_int(l2_triangle_count), l2_avg_edge_km
		]

	if toggle_grid_btn != null:
		toggle_grid_btn.text = "100km Grid: " + ("ON" if is_grid_on else "OFF")


func _estimate_ocean_pct(lvl: float) -> float:
	if planet_node != null and planet_node.has_method("get_ocean_percentage"):
		var measured = planet_node.call("get_ocean_percentage", lvl)
		if measured != null and float(measured) >= 0.0:
			return clampf(float(measured), 0.0, 100.0)

	var is_earth := _is_earth_like()
	var norm_datum := sc_default_sea_level if sc_default_sea_level > 0.0 else (0.5604 if is_earth else 0.183)
	var base := 72.1 if is_earth else 7.8
	if lvl <= norm_datum:
		var ratio := lvl / maxf(norm_datum, 0.0001)
		return clampf(ratio * base, 0.0, 100.0)
	else:
		var t := (lvl - norm_datum) / maxf(1.0 - norm_datum, 0.0001)
		return clampf(base + t * (100.0 - base), 0.0, 100.0)


func _on_toggle_grid_pressed() -> void:
	is_grid_on = not is_grid_on
	_apply_grid_visibility()


func _sync_climate_from_backend() -> void:
	if planet_node != null and planet_node.has_method("get_climate_summary"):
		var raw = planet_node.call("get_climate_summary")
		if raw is Dictionary and not raw.is_empty():
			is_tidally_locked = bool(raw.get("is_tidally_locked", false))
			has_climate_cycle = bool(raw.get("has_climate_cycle", raw.get("is_earth_paleo", true)))
			era_master_period_kyr = float(raw.get("master_period_kyr", era_master_period_kyr))
			if follow_clock:
				orbital_phase = float(raw.get("orbital_phase", orbital_phase))
				era_he_year = float(raw.get("he_year", era_he_year))
	era_effective_sea_level = current_sea_level
	_sync_era_info_from_backend()
	_sync_climate_mode_buttons()
	_sync_season_ui()
	_update_climate_legend()


func _sync_era_info_from_backend() -> void:
	if planet_node != null and planet_node.has_method("get_era_info"):
		var raw = planet_node.call("get_era_info", era_he_year)
		if raw is Dictionary and not raw.is_empty():
			era_sea_level_m = float(raw.get("sea_level_m", 0.0))
			era_effective_sea_level = float(raw.get("effective_sea_level", current_sea_level))
			era_temp_offset_c = float(raw.get("temp_offset_c", 0.0))
			era_obliquity_delta_deg = float(raw.get("obliquity_delta_deg", 0.0))
			era_cycle_kyr = float(raw.get("cycle_kyr", era_cycle_kyr))
			era_master_period_kyr = float(raw.get("master_period_kyr", era_master_period_kyr))
			era_precession_index = float(raw.get("precession_monsoon_index", 0.0))
			era_name = str(raw.get("era_name", "Interglacial Plateau"))
			has_climate_cycle = bool(raw.get("has_climate_cycle", raw.get("is_earth_paleo", has_climate_cycle)))
	else:
		era_effective_sea_level = current_sea_level


func _apply_era_sea_preview() -> void:
	if planet_node != null and planet_node.has_method("set_era_sea_level_preview"):
		era_effective_sea_level = float(planet_node.call("set_era_sea_level_preview", era_he_year))
	_update_hud_display()


func _on_climate_mode_selected(mode_val: int) -> void:
	climate_mode = mode_val
	_sync_climate_mode_buttons()
	if follow_clock and planet_node != null:
		if planet_node.has_method("get_current_orbital_phase"):
			orbital_phase = float(planet_node.call("get_current_orbital_phase"))
		if planet_node.has_method("get_current_he_year"):
			era_he_year = float(planet_node.call("get_current_he_year"))
		_sync_era_info_from_backend()
		_sync_season_ui()
	_apply_climate_overlay()
	_update_climate_legend()
	if pending_activation_triangle_id >= 0:
		on_triangle_selected(pending_activation_triangle_id)


func _on_follow_clock_toggled(pressed: bool) -> void:
	if _updating_season_ui:
		return
	follow_clock = pressed
	if follow_clock and planet_node != null:
		if planet_node.has_method("get_current_orbital_phase"):
			orbital_phase = float(planet_node.call("get_current_orbital_phase"))
		if planet_node.has_method("get_current_he_year"):
			era_he_year = float(planet_node.call("get_current_he_year"))
		_sync_era_info_from_backend()
		_sync_season_ui()
		_apply_era_sea_preview()
		if climate_mode >= 1 and climate_mode <= 3:
			_apply_climate_overlay()
		if pending_activation_triangle_id >= 0:
			on_triangle_selected(pending_activation_triangle_id)


func _on_season_day_changed(value: float) -> void:
	if _updating_season_ui:
		return
	if follow_clock:
		follow_clock = false
		_updating_season_ui = true
		if follow_clock_btn != null:
			follow_clock_btn.button_pressed = false
		_updating_season_ui = false
	orbital_phase = clampf((value - 1.0) / 365.0, 0.0, 0.9999)
	_sync_season_ui(false, false)
	if climate_mode >= 1 and climate_mode <= 3:
		_apply_climate_overlay()
	if pending_activation_triangle_id >= 0:
		on_triangle_selected(pending_activation_triangle_id)


func _on_era_year_changed(value: float) -> void:
	if _updating_season_ui:
		return
	if follow_clock:
		follow_clock = false
		_updating_season_ui = true
		if follow_clock_btn != null:
			follow_clock_btn.button_pressed = false
		_updating_season_ui = false
	era_he_year = clampf(value, -2000.0, 13000.0)
	_sync_era_info_from_backend()
	_sync_season_ui(false, false)
	_apply_era_sea_preview()
	if climate_mode != 0:
		_apply_climate_overlay()
	if pending_activation_triangle_id >= 0:
		on_triangle_selected(pending_activation_triangle_id)


func _sync_climate_mode_buttons() -> void:
	if climate_off_btn != null: climate_off_btn.button_pressed = (climate_mode == 0)
	if climate_temp_btn != null: climate_temp_btn.button_pressed = (climate_mode == 1)
	if climate_moisture_btn != null: climate_moisture_btn.button_pressed = (climate_mode == 2)
	if climate_biome_btn != null: climate_biome_btn.button_pressed = (climate_mode == 3)
	if climate_swing_btn != null: climate_swing_btn.button_pressed = (climate_mode == 4)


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


func _format_era_readout() -> String:
	var he_int := int(round(era_he_year))
	var ce_int := he_int - 10000
	var ce_str := ("%d CE" % ce_int) if ce_int > 0 else ("1 BCE" if ce_int == 0 else ("%d BCE" % (-ce_int)))
	var pre_tag := "  ·  (No gameplay)" if he_int < 1 else ""
	if not has_climate_cycle:
		return "%d HE (%s)  ·  %s%s" % [he_int, ce_str, era_name, pre_tag]
	return "%d HE (%s)  ·  %s  ·  Sea %+.0fm  ·  %+.1f°C%s" % [
		he_int, ce_str, era_name, era_sea_level_m, era_temp_offset_c, pre_tag
	]


func _format_era_tooltip() -> String:
	if not has_climate_cycle:
		return _format_era_readout()
	var monsoon_str := "Neutral"
	if era_precession_index >= 0.25:
		monsoon_str = "N. Subtropics Humid (%+.2f)" % era_precession_index
	elif era_precession_index <= -0.25:
		monsoon_str = "S. Subtropics Humid (%+.2f)" % era_precession_index
	return "%s\nOrbital Cycle: %.1fk / %.1fk yr  ·  Tilt Δ %+.2f°  ·  Precession: %s" % [
		_format_era_readout(), era_cycle_kyr, era_master_period_kyr, era_obliquity_delta_deg, monsoon_str
	]


func _sync_season_ui(update_slider: bool = true, update_era_slider: bool = true) -> void:
	_updating_season_ui = true
	if update_slider and season_day_slider != null:
		var p := orbital_phase - floorf(orbital_phase)
		season_day_slider.value = clampf(floorf(p * 365.0) + 1.0, 1.0, 365.0)
	if update_era_slider and era_year_slider != null:
		era_year_slider.value = clampf(era_he_year, -2000.0, 13000.0)
	if follow_clock_btn != null:
		follow_clock_btn.button_pressed = follow_clock
	if season_label != null:
		season_label.text = _format_day_and_season(orbital_phase)
	if era_label != null:
		era_label.text = _format_era_readout()
		era_label.tooltip_text = _format_era_tooltip()
	_updating_season_ui = false


func _update_climate_legend() -> void:
	if climate_legend_label == null:
		return
	match climate_mode:
		1:
			climate_legend_label.text = "Temp: Purple -35° | Blue -10° | Cyan 0° | Green 12° | Yellow 24° | Red 40°C"
		2:
			climate_legend_label.text = "Moisture: Brown Arid | Gold Semi-Arid | Green Wet | Blue Lush | White Snow (<0°C)"
		3:
			climate_legend_label.text = "Biomes + Snow: Ice | Tundra | Boreal | Forest | Steppe | Desert | Savanna | Rainforest"
		4:
			climate_legend_label.text = "Annual Swing: Blue <10° (Maritime) | Green 15° | Yellow 25° | Red 45°+ (Continental)"
		_:
			climate_legend_label.text = ""


func _apply_climate_overlay() -> void:
	if planet_node == null:
		return
	if not planet_node.has_method("update_climate_overlay"):
		if climate_legend_label != null and climate_mode != 0:
			climate_legend_label.text = "Climate overlay needs C++ Rebuild Project in Godot 4.7"
		return
	planet_node.call("update_climate_overlay", climate_mode, orbital_phase, era_he_year)
	last_applied_phase = orbital_phase


func _on_toggle_rivers_pressed() -> void:
	is_rivers_on = not is_rivers_on
	_apply_rivers_visibility()


func _apply_rivers_visibility() -> void:
	if toggle_rivers_btn != null:
		toggle_rivers_btn.text = "Rivers: " + ("ON" if is_rivers_on else "OFF")
	if planet_node == null:
		return
	var node_names := ["GlobalRiversTier1", "GlobalRiversTier2", "GlobalRiversTier3"]
	if not is_rivers_on:
		for n in node_names:
			var existing := planet_node.get_node_or_null(NodePath(n))
			if existing is MeshInstance3D:
				(existing as MeshInstance3D).visible = false
		return

	if not planet_node.has_method("get_global_river_lines"):
		if toggle_rivers_btn != null:
			toggle_rivers_btn.text = "Rivers: Rebuild C++"
		return

	var existing_t2 := planet_node.get_node_or_null(NodePath("GlobalRiversTier2")) as MeshInstance3D
	if existing_t2 != null and existing_t2.mesh != null:
		for n in node_names:
			var e := planet_node.get_node_or_null(NodePath(n))
			if e is MeshInstance3D:
				(e as MeshInstance3D).visible = true
		return

	var raw = planet_node.call("get_global_river_lines", 4)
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
		var mi := planet_node.get_node_or_null(NodePath(d["name"])) as MeshInstance3D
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
			planet_node.add_child(mi)
		mi.mesh = mesh
		mi.visible = true


func _apply_grid_visibility() -> void:
	if planet_node != null:
		if planet_node.has_method("set_grid_visible"):
			planet_node.call("set_grid_visible", 1 if is_grid_on else 0)
		var grid_child := planet_node.find_child("GridWireframe", true, false) as MeshInstance3D
		if grid_child != null:
			grid_child.visible = is_grid_on
			if grid_child.mesh != null and grid_child.mesh.get_surface_count() > 0:
				var mat := grid_child.mesh.surface_get_material(0) as StandardMaterial3D
				if mat != null:
					mat.albedo_color = Color(0.80, 0.48, 0.96, 0.62 if is_grid_on else 0.0)

	if toggle_grid_btn != null:
		toggle_grid_btn.text = "100km Grid: " + ("ON" if is_grid_on else "OFF")


func _get_active_triangle_ids() -> PackedInt32Array:
	if planet_node != null and planet_node.has_method("get_active_triangle_ids"):
		var raw = planet_node.call("get_active_triangle_ids")
		if raw is PackedInt32Array:
			return raw
		elif raw is Array:
			var res: PackedInt32Array = []
			for x in raw: res.append(int(x))
			return res
	return PackedInt32Array()


func _format_triangle_nav_suffix(triangle_id: int) -> String:
	if planet_node == null or not planet_node.has_method("get_triangle_nav_info"):
		return ""
	var raw = planet_node.call("get_triangle_nav_info", triangle_id)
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
	if planet_node == null or triangle_id < 0 or not planet_node.has_method("get_triangle_climate_info"):
		return ""
	var craw = planet_node.call("get_triangle_climate_info", triangle_id, orbital_phase, era_he_year)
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


func _update_selected_climate_label(triangle_id: int) -> void:
	if selected_climate_label == null:
		return
	var line := _format_triangle_climate_line(triangle_id)
	selected_climate_label.text = line
	selected_climate_label.tooltip_text = line


func on_triangle_selected(triangle_id: int) -> void:
	pending_activation_triangle_id = triangle_id
	var active_ids := _get_active_triangle_ids()
	var is_active := active_ids.has(triangle_id)
	var nav_suffix := _format_triangle_nav_suffix(triangle_id)

	if is_active:
		if activate_region_btn != null: activate_region_btn.visible = false
		if open_region_view_btn != null: open_region_view_btn.visible = true
		if selected_region_label != null:
			selected_region_label.text = "Active Region #%d%s" % [triangle_id, nav_suffix]
			selected_region_label.tooltip_text = selected_region_label.text
			selected_region_label.add_theme_color_override("font_color", Color(0.3, 1.0, 0.5, 1.0))
	else:
		if open_region_view_btn != null: open_region_view_btn.visible = false
		if activate_region_btn != null:
			activate_region_btn.visible = true
			activate_region_btn.text = "Activate Selected Region"
			activate_region_btn.add_theme_color_override("font_color", Color(1.0, 0.85, 0.35, 1.0))
		if selected_region_label != null:
			selected_region_label.text = "L2 Triangle #%d%s" % [triangle_id, nav_suffix]
			selected_region_label.tooltip_text = selected_region_label.text
			selected_region_label.add_theme_color_override("font_color", Color(1.0, 0.85, 0.4, 1.0))
	_update_selected_climate_label(triangle_id)


func on_routes_updated(selected_ids: Array, active_id: int, route_data: Dictionary) -> void:
	if selected_ids.is_empty():
		pending_activation_triangle_id = -1
		if activate_region_btn != null: activate_region_btn.visible = false
		if open_region_view_btn != null: open_region_view_btn.visible = false
		if selected_region_label != null:
			selected_region_label.text = "Click anywhere on globe to select an L2 Region"
			selected_region_label.tooltip_text = selected_region_label.text
			selected_region_label.add_theme_color_override("font_color", Color(1.0, 0.85, 0.4, 1.0))
		_update_selected_climate_label(-1)
	elif active_id >= 0:
		_update_selected_climate_label(active_id)
	if route_summary_label == null:
		return
	if selected_ids.size() < 2:
		route_summary_label.visible = false
		route_summary_label.text = ""
		route_summary_label.tooltip_text = ""
		return

	if selected_region_label != null and selected_ids.size() > 1:
		var chain := PackedStringArray()
		for i in range(selected_ids.size()):
			var tid := int(selected_ids[i])
			chain.append(("#%d*" % tid) if tid == active_id else ("#%d" % tid))
		selected_region_label.text = "Selected (%d): %s" % [selected_ids.size(), " -> ".join(chain)]
		selected_region_label.tooltip_text = selected_region_label.text

	var air_info: Dictionary = route_data.get("air", {})
	var air_km := float(air_info.get("total_km", 0.0))

	if bool(route_data.get("needs_rebuild", false)):
		route_summary_label.text = "Air (Yellow): %s km  |  Water/Land routes need Jenova Rebuild" % _format_int(int(round(air_km)))
		route_summary_label.tooltip_text = route_summary_label.text
		route_summary_label.visible = true
		return

	if route_data.has("error"):
		route_summary_label.text = "Route error: %s" % str(route_data["error"])
		route_summary_label.tooltip_text = route_summary_label.text
		route_summary_label.visible = true
		return

	var parts := PackedStringArray()
	parts.append("Air (Yellow): %s km" % _format_int(int(round(air_km))))

	var water_info: Dictionary = route_data.get("water", {})
	if bool(water_info.get("valid", false)):
		var w_total := maxf(1.0, float(water_info.get("total_km", 0.0)))
		var w_pct := int(round(100.0 * float(water_info.get("water_km", 0.0)) / w_total))
		var w_depth := str(water_info.get("min_depth_name", "N/A"))
		parts.append("Water (Cyan): %s km (%d%% sea, %s)" % [_format_int(int(round(w_total))), w_pct, w_depth])
	else:
		parts.append("Water (Cyan): N/A")

	var land_info: Dictionary = route_data.get("land", {})
	if bool(land_info.get("valid", false)):
		var l_total := maxf(1.0, float(land_info.get("total_km", 0.0)))
		var l_pct := int(round(100.0 * float(land_info.get("land_km", 0.0)) / l_total))
		parts.append("Land (Orange): %s km (%d%% land)" % [_format_int(int(round(l_total))), l_pct])
	else:
		parts.append("Land (Orange): N/A")

	route_summary_label.text = "  |  ".join(parts)
	route_summary_label.tooltip_text = route_summary_label.text
	route_summary_label.visible = true


static func _decode_jenova_int32(raw) -> int:
	if raw == null:
		return -1
	if typeof(raw) == TYPE_FLOAT:
		return int(round(float(raw)))
	if typeof(raw) == TYPE_INT:
		var low32: int = int(raw) & 0xFFFFFFFF
		return (low32 - 0x100000000) if (low32 & 0x80000000) != 0 else low32
	return -1


func _find_active_region_index(planet: Node, triangle_id: int) -> int:
	if planet == null or triangle_id < 0:
		return -1
	if planet.has_method("get_active_region_index_for_triangle"):
		var idx := _decode_jenova_int32(planet.call("get_active_region_index_for_triangle", triangle_id))
		if idx >= 0:
			return idx
	var active_ids := _get_active_triangle_ids()
	for i in range(active_ids.size()):
		if int(active_ids[i]) == triangle_id:
			return i
	return -1


func _on_activate_region_button_pressed() -> void:
	if pending_activation_triangle_id >= 0:
		request_activate_region(planet_node, pending_activation_triangle_id)


func _on_open_region_view_button_pressed() -> void:
	if pending_activation_triangle_id >= 0:
		var region_idx := _find_active_region_index(planet_node, pending_activation_triangle_id)
		if region_idx >= 0:
			open_region_view(region_idx)


func _stop_camera_drag() -> void:
	if camera_node != null and camera_node.has_method("stop_dragging"):
		camera_node.call("stop_dragging")


func request_activate_region(planet: Node, triangle_id: int) -> void:
	_stop_camera_drag()
	if planet == null:
		return

	# Guard: if this triangle is already activated, open its Region View instead of re-prompting.
	var existing_region_idx := _find_active_region_index(planet, triangle_id)
	if existing_region_idx >= 0:
		open_region_view(existing_region_idx)
		return

	pending_activation_planet = planet
	pending_activation_triangle_id = triangle_id

	if triangle_id >= 0:
		activation_dialog.dialog_text = "Activate L2 triangle %d as a region?" % triangle_id
	else:
		activation_dialog.dialog_text = "Activate selected L2 region?"

	activation_dialog.popup_centered(Vector2i(360, 140))

func open_region_view(region_index: int) -> void:
	var session := UIHelpers.find_parent_with_method(self, "get_region_terrain")
	if session == null:
		push_error("Globe cannot find the region terrain backend on session.")
		return

	var preview := REGION_TERRAIN_PREVIEW.new()
	preview.source = session
	preview.region_index = region_index
	session.add_child(preview)
	preview.popup_centered()


func _on_activate_region_confirmed() -> void:
	_stop_camera_drag()
	call_deferred("_stop_camera_drag")
	if activation_dialog != null:
		activation_dialog.hide()

	if pending_activation_planet == null and planet_node != null:
		pending_activation_planet = planet_node

	if pending_activation_planet == null:
		return

	if pending_activation_triangle_id >= 0 and pending_activation_planet.has_method("activate_triangle_region"):
		pending_activation_planet.call(
			"activate_triangle_region",
			pending_activation_triangle_id
		)
	elif pending_activation_planet.has_method("activate_selected_region"):
		pending_activation_planet.call("activate_selected_region")

	# Immediately refresh the active regions highlight on the globe camera
	var camera := find_child("Camera3D", true, false)
	if camera != null and camera.has_method("refresh_all_active_region_highlights"):
		camera.call("refresh_all_active_region_highlights")

	# Update HUD & notify session_main so all open views/tables sync
	on_triangle_selected(pending_activation_triangle_id)
	var session := _get_session_main()
	if session != null and session.has_method("notify_world_mutated"):
		session.call("notify_world_mutated")

	pending_activation_planet = null
	_stop_camera_drag()
	call_deferred("_stop_camera_drag")


func _on_close_requested() -> void:
	queue_free()


func _format_int(n: int) -> String:
	var s := str(n)
	var res := ""
	var count := 0
	for i in range(s.length() - 1, -1, -1):
		res = s[i] + res
		count += 1
		if count % 3 == 0 and i > 0:
			res = "," + res
	return res


func _get_planet_shader_material() -> ShaderMaterial:
	if planet_node == null:
		_find_planet_and_camera()
	if planet_node is MeshInstance3D:
		var mi := planet_node as MeshInstance3D
		if mi.get_surface_override_material_count() > 0:
			var override_mat = mi.get_surface_override_material(0)
			if override_mat is ShaderMaterial:
				return override_mat as ShaderMaterial
		if mi.mesh != null and mi.mesh.get_surface_count() > 0:
			var mat = mi.mesh.surface_get_material(0)
			if mat is ShaderMaterial:
				return mat as ShaderMaterial
		if mi.material_override is ShaderMaterial:
			return mi.material_override as ShaderMaterial
	return null


func _update_planet_shader_sea_level() -> void:
	var mat := _get_planet_shader_material()
	if mat != null:
		mat.set_shader_parameter("sea_level", current_sea_level)
