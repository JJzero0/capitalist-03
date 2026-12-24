extends Node
class_name TutorialDirector

# This system manages sequential tutorial steps (popups and hints)
# It pulls live data directly from the game's simulation and clock backend.

var current_step_index := 0
var is_tutorial_active := false
var pending_start_tutorial := false

# Fallback UI overlay if the user hasn't added a TutorialTooltip node to their scene yet
var _fallback_overlay: CanvasLayer = null
var _fallback_label: Label = null

# Sequence: defines popups and data-driven hint conditions
var sequence := [
	{
		"type": "popup",
		"title": "Welcome",
		"text": "Welcome to the frontier, Director. We have a lot of work to do."
	},
	{
		"type": "popup",
		"title": "Basic Controls",
		"text": "First, let's teach you how to control time."
	},
	{
		"type": "hint",
		"text": "The game is currently paused. Please set the game to Speed 1.",
		"check": "speed_preset",
		"preset_index": 0
	},
	{
		"type": "hint",
		"text": "Good! Time is moving. Now select Speed 2.",
		"check": "speed_preset",
		"preset_index": 1
	},
	{
		"type": "hint",
		"text": "Faster! Now select Speed 3.",
		"check": "speed_preset",
		"preset_index": 2
	},
	{
		"type": "hint",
		"text": "Maximum speed! Now pause the game again.",
		"check": "speed_paused"
	},
	{
		"type": "popup",
		"title": "Tutorial Complete",
		"text": "Congratulations! You've mastered time control."
	}
]

func _ready() -> void:
	set_process(false)

func start_tutorial() -> void:
	is_tutorial_active = true
	current_step_index = 0
	
	_stop_game_time()
	set_process(true)
	_play_current_step()

func _process(_delta: float) -> void:
	if not is_tutorial_active or current_step_index >= sequence.size():
		return
	
	_check_current_step_conditions()

# Pulls current speed directly from the backend / simulation / clock
func get_backend_speed() -> float:
	var app_shell := get_tree().get_first_node_in_group("app_shell")
	if app_shell and app_shell.has_method("get_game_speed"):
		return float(app_shell.call("get_game_speed"))
	
	var clock := get_tree().get_first_node_in_group("game_clock")
	if clock and clock.has_method("get_current_speed"):
		return float(clock.call("get_current_speed"))
		
	if app_shell:
		var clock_node := app_shell.get_node_or_null("SessionMain/Clock_control")
		if clock_node and clock_node.has_method("get_current_speed"):
			return float(clock_node.call("get_current_speed"))
			
	return 0.0

# Reads preset speed values dynamically from the game's clock
func get_speed_preset(index: int) -> float:
	var clock := get_tree().get_first_node_in_group("game_clock")
	if not clock:
		var app_shell := get_tree().get_first_node_in_group("app_shell")
		if app_shell:
			clock = app_shell.get_node_or_null("SessionMain/Clock_control")
			
	if clock and clock.has_method("get_speed_by_index"):
		return float(clock.call("get_speed_by_index", index))
		
	# Fallback presets matching the default buttons (1, 3, 7, 14, 30)
	var default_presets := [1.0, 3.0, 7.0, 14.0, 30.0]
	if index >= 0 and index < default_presets.size():
		return default_presets[index]
	return 0.0

# Evaluates backend state every frame
func _check_current_step_conditions() -> void:
	if current_step_index >= sequence.size():
		_finish_tutorial()
		return
		
	var step: Dictionary = sequence[current_step_index]
	if not step.has("check"):
		return
		
	var current_speed := get_backend_speed()
	var condition_met := false
	
	match step["check"]:
		"speed_preset":
			var target_speed := get_speed_preset(int(step.get("preset_index", 0)))
			if is_equal_approx(current_speed, target_speed):
				condition_met = true
		"target_speed":
			var target_speed := float(step.get("target_speed", 0.0))
			if is_equal_approx(current_speed, target_speed):
				condition_met = true
		"speed_paused":
			if is_equal_approx(current_speed, 0.0):
				condition_met = true
		"speed_running":
			if current_speed > 0.0:
				condition_met = true
				
	if condition_met:
		current_step_index += 1
		_play_current_step()

func _play_current_step() -> void:
	if current_step_index >= sequence.size():
		_finish_tutorial()
		return
		
	var step: Dictionary = sequence[current_step_index]
	
	if step["type"] == "popup":
		_hide_hint()
		
		var dialog := AcceptDialog.new()
		dialog.title = step.get("title", "Tutorial")
		dialog.dialog_text = step.get("text", "")
		
		dialog.confirmed.connect(func():
			dialog.queue_free()
			current_step_index += 1
			_play_current_step()
		)
		
		add_child(dialog)
		dialog.popup_centered()
		
	elif step["type"] == "hint":
		_show_hint(step.get("text", ""))

func _show_hint(text: String) -> void:
	# 1. Check for a user-placed UI component in group "tutorial_tooltip"
	var custom_tooltip := get_tree().get_first_node_in_group("tutorial_tooltip")
	if custom_tooltip and custom_tooltip.has_method("show_hint"):
		custom_tooltip.call("show_hint", text)
		return
		
	# 2. Fallback: Automatically create and display an on-screen hint banner
	if not _fallback_overlay or not is_instance_valid(_fallback_overlay):
		_build_fallback_hint_overlay()
		
	if _fallback_label and is_instance_valid(_fallback_label):
		_fallback_label.text = text
		
	if _fallback_overlay and is_instance_valid(_fallback_overlay):
		_fallback_overlay.show()
		
	print("--- TUTORIAL HINT ---: ", text)

func _hide_hint() -> void:
	var custom_tooltip := get_tree().get_first_node_in_group("tutorial_tooltip")
	if custom_tooltip and custom_tooltip.has_method("hide"):
		custom_tooltip.call("hide")
		
	if _fallback_overlay and is_instance_valid(_fallback_overlay):
		_fallback_overlay.hide()

func _build_fallback_hint_overlay() -> void:
	_fallback_overlay = CanvasLayer.new()
	_fallback_overlay.layer = 95
	
	var margin := MarginContainer.new()
	margin.set_anchors_preset(Control.PRESET_TOP_WIDE)
	margin.add_theme_constant_override("margin_top", 24)
	margin.add_theme_constant_override("margin_left", 60)
	margin.add_theme_constant_override("margin_right", 60)
	margin.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_fallback_overlay.add_child(margin)
	
	var panel := PanelContainer.new()
	panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.12, 0.14, 0.18, 0.92)
	style.border_color = Color(0.35, 0.55, 0.85, 1.0)
	style.set_border_width_all(2)
	style.set_corner_radius_all(8)
	style.content_margin_left = 20
	style.content_margin_right = 20
	style.content_margin_top = 12
	style.content_margin_bottom = 12
	panel.add_theme_stylebox_override("panel", style)
	margin.add_child(panel)
	
	_fallback_label = Label.new()
	_fallback_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_fallback_label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	_fallback_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_fallback_label.add_theme_font_size_override("font_size", 16)
	panel.add_child(_fallback_label)
	
	add_child(_fallback_overlay)

func _finish_tutorial() -> void:
	is_tutorial_active = false
	set_process(false)
	_hide_hint()
	print("--- TUTORIAL COMPLETED ---")

func _stop_game_time() -> void:
	var app_shell := get_tree().get_first_node_in_group("app_shell")
	if app_shell and app_shell.has_method("stop_game_time"):
		app_shell.call("stop_game_time")
