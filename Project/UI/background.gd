extends Control

const ESC_DOUBLE_PRESS_SECONDS := 0.75

var last_escape_time := -999.0
var menu_overlay: CanvasLayer = null
var menu_instance: Control = null
var toast_layer: CanvasLayer = null
var toast_panel: PanelContainer = null
var toast_label: Label = null
var toast_tween: Tween = null

@onready var session_main = $SessionMain
@onready var clock = $SessionMain/Clock_control
@onready var warp_window = $WarpWindow

func _ready() -> void:
	add_to_group("app_shell")
	warp_window.hide()
	_setup_toast_notification()

	if clock.has_signal("warp_requested"):
		clock.warp_requested.connect(open_warp_window)

	# Apply session configuration from SessionConfig autoload (planet, sea level, calendar date)
	# or initialize a pending saved session
	if has_node("/root/SessionConfig") and session_main != null:
		var session_cfg = get_node("/root/SessionConfig")
		if not str(session_cfg.get("pending_load_save_path")).is_empty():
			var save_path := str(session_cfg.get("pending_load_save_path"))
			session_cfg.set("pending_load_save_path", "")
			var ok := initialize_session(save_path)
			if ok:
				show_save_notification("Loaded game: " + save_path.get_file().get_basename(), true)
			else:
				show_save_notification("Failed to load saved session", false)
				push_error("Failed to initialize session from save: " + save_path)
		else:
			var cfg: Dictionary = session_cfg.get_current_session_config()
			if session_main.has_method("apply_session_config"):
				session_main.call(
					"apply_session_config",
					str(cfg.get("planet_folder", "")),
					str(cfg.get("planet_body_name", "Earth")),
					float(cfg.get("planet_sea_level", 0.5604)),
					int(cfg.get("starting_day", 1)),
					int(cfg.get("starting_month", 1)),
					int(cfg.get("starting_year", 12025)),
					str(cfg.get("climate_seed", 0))
				)

	# If a tutorial was queued (e.g. from CampaignMenu), start it now that scene is ready
	if has_node("/root/TutDirAutoload"):
		var tut_dir = get_node("/root/TutDirAutoload")
		if bool(tut_dir.get("pending_start_tutorial")):
			tut_dir.set("pending_start_tutorial", false)
			tut_dir.call_deferred("start_tutorial")

func _setup_toast_notification() -> void:
	toast_layer = CanvasLayer.new()
	toast_layer.layer = 120
	add_child(toast_layer)

	toast_panel = PanelContainer.new()
	toast_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	toast_panel.set_anchors_preset(Control.PRESET_BOTTOM_RIGHT)
	toast_panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	toast_panel.grow_vertical = Control.GROW_DIRECTION_BEGIN
	toast_panel.offset_right = -24.0
	toast_panel.offset_bottom = -64.0
	toast_panel.visible = false

	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.10, 0.14, 0.16, 0.94)
	style.border_color = Color(0.32, 0.78, 0.52, 0.85)
	style.set_border_width_all(1)
	style.set_corner_radius_all(6)
	style.content_margin_left = 14.0
	style.content_margin_right = 14.0
	style.content_margin_top = 8.0
	style.content_margin_bottom = 8.0
	toast_panel.add_theme_stylebox_override("panel", style)

	toast_label = Label.new()
	toast_label.mouse_filter = Control.MOUSE_FILTER_IGNORE
	toast_label.add_theme_font_size_override("font_size", 15)
	toast_label.add_theme_color_override("font_color", Color(0.88, 0.96, 0.90, 1.0))
	toast_panel.add_child(toast_label)

	toast_layer.add_child(toast_panel)

func show_save_notification(message: String, is_success: bool = true) -> void:
	if toast_panel == null or toast_label == null:
		_setup_toast_notification()

	toast_label.text = message
	var style := toast_panel.get_theme_stylebox("panel") as StyleBoxFlat
	if style != null:
		style.border_color = Color(0.32, 0.78, 0.52, 0.85) if is_success else Color(0.92, 0.35, 0.35, 0.90)
	toast_label.add_theme_color_override(
		"font_color",
		Color(0.88, 0.96, 0.90, 1.0) if is_success else Color(1.0, 0.80, 0.80, 1.0)
	)

	if toast_tween != null and toast_tween.is_valid():
		toast_tween.kill()

	toast_panel.reset_size()
	var min_size := toast_panel.get_combined_minimum_size()
	toast_panel.offset_right = -24.0
	toast_panel.offset_bottom = -64.0
	toast_panel.offset_left = -24.0 - min_size.x
	toast_panel.offset_top = -64.0 - min_size.y

	toast_panel.modulate.a = 1.0
	toast_panel.visible = true

	toast_tween = create_tween()
	toast_tween.tween_interval(1.6)
	toast_tween.tween_property(toast_panel, "modulate:a", 0.0, 0.4)
	toast_tween.tween_callback(func():
		if toast_panel != null:
			toast_panel.visible = false
	)
		
func stop_game_time() -> void:
	if session_main and session_main.is_inside_tree():
		session_main.call("stop_clock_speed")

func get_game_speed() -> float:
	if clock and clock.has_method("get_current_speed"):
		return float(clock.call("get_current_speed"))
	return 0.0

func set_game_speed(speed: float) -> void:
	if clock and clock.has_method("set_button_toggle_state"):
		clock.call("set_button_toggle_state", speed)

func set_game_speed_by_index(index: int) -> void:
	if clock and clock.has_method("set_speed_by_index"):
		clock.call("set_speed_by_index", index)

func open_pause_menu() -> void:
	stop_game_time()
	if menu_instance:
		menu_instance.show()
		return

	menu_overlay = CanvasLayer.new()
	menu_overlay.layer = 100
	add_child(menu_overlay)

	menu_instance = preload("res://UI/Menus/Menu.tscn").instantiate()
	menu_overlay.add_child(menu_instance)

func open_warp_window() -> void:
	warp_window.show()
	
func start_warp_days(days: int) -> void:
	session_main.call("start_warp_days", days)

func initialize_session(json_path: String) -> bool:
	var ok := bool(session_main.call("initialize_session", json_path))
	if ok and has_node("/root/SessionConfig"):
		var session_cfg = get_node("/root/SessionConfig")
		if session_cfg.has_method("sync_from_save_file"):
			session_cfg.call("sync_from_save_file", json_path)
	return ok

func _input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_0 or event.keycode == KEY_KP_0:
			stop_game_time()
			return
	if event is InputEventKey and event.pressed and not event.echo:
		if event.ctrl_pressed and event.keycode == KEY_S:
			if session_main and session_main.is_inside_tree():
				if event.shift_pressed:
					var ok := bool(session_main.call("save_new_game"))
					show_save_notification("new save success" if ok else "new save failed", ok)
				else:
					var ok := bool(session_main.call("save_game"))
					show_save_notification("save success" if ok else "save failed", ok)
			get_viewport().set_input_as_handled()
			return

	if event.is_action_pressed("ui_cancel"):
		if session_main and bool(session_main.call("is_warping")):
			session_main.call("cancel_warp")
			warp_window.hide()
			last_escape_time = -999.0
			return

		var now := Time.get_ticks_msec() / 1000.0

		if now - last_escape_time <= ESC_DOUBLE_PRESS_SECONDS:
			open_pause_menu()
			last_escape_time = -999.0
		else:
			last_escape_time = now

		return
