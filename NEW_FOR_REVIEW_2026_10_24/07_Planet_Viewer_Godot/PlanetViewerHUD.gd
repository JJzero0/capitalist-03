@tool
class_name PlanetViewerHUD
extends CanvasLayer

const PlanetViewerSphere := preload("res://NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewerSphere.gd")

## Interactive UI HUD for Planet Sea Level adjustments.
## Contains HSlider, double-clickable LineEdit, SC Default reset, and live stats.

@export var target_sphere_path: NodePath:
	set(val):
		target_sphere_path = val
		_find_target_sphere()

var target_sphere: PlanetViewerSphere

@onready var planet_name_label: Label = %PlanetNameLabel
@onready var sea_slider: HSlider = %SeaSlider
@onready var value_label: Button = %ValueDisplayButton
@onready var value_line_edit: LineEdit = %ValueLineEdit
@onready var sc_default_button: Button = %SCDefaultButton
@onready var stats_label: Label = %StatsLabel


func _ready() -> void:
	_find_target_sphere()
	_connect_controls()
	
	if target_sphere != null:
		_on_stats_updated(70.0, 30.0, target_sphere.sea_level, target_sphere.planet_name)


func _find_target_sphere() -> void:
	if has_node(target_sphere_path):
		target_sphere = get_node(target_sphere_path) as PlanetViewerSphere
	elif target_sphere == null:
		# Auto-find sibling or parent sphere
		var parent := get_parent()
		if parent != null:
			target_sphere = parent.find_child("PlanetViewerSphere", true, false) as PlanetViewerSphere
			if target_sphere == null:
				target_sphere = parent.find_child("*Sphere*", true, false) as PlanetViewerSphere

	if target_sphere != null and not target_sphere.stats_updated.is_connected(_on_stats_updated):
		target_sphere.stats_updated.connect(_on_stats_updated)


func _connect_controls() -> void:
	if sea_slider != null and not sea_slider.value_changed.is_connected(_on_slider_value_changed):
		sea_slider.value_changed.connect(_on_slider_value_changed)

	if sc_default_button != null and not sc_default_button.pressed.is_connected(_on_sc_default_pressed):
		sc_default_button.pressed.connect(_on_sc_default_pressed)

	if value_label != null and not value_label.pressed.is_connected(_on_value_label_clicked):
		value_label.pressed.connect(_on_value_label_clicked)

	if value_line_edit != null:
		if not value_line_edit.text_submitted.is_connected(_on_line_edit_submitted):
			value_line_edit.text_submitted.connect(_on_line_edit_submitted)
		if not value_line_edit.focus_exited.is_connected(_on_line_edit_focus_exited):
			value_line_edit.focus_exited.connect(_on_line_edit_focus_exited)


func _on_slider_value_changed(val: float) -> void:
	if target_sphere != null and not is_equal_approx(target_sphere.sea_level, val):
		target_sphere.sea_level = val

	_update_number_display(val)


func _on_sc_default_pressed() -> void:
	if target_sphere != null:
		target_sphere.reset_to_sc_default()
		if sea_slider != null:
			sea_slider.value = target_sphere.sea_level
		_update_number_display(target_sphere.sea_level)


func _on_value_label_clicked() -> void:
	# Double click or click opens direct LineEdit input
	if value_label != null and value_line_edit != null:
		value_label.visible = false
		value_line_edit.visible = true
		value_line_edit.text = "%.3f" % (target_sphere.sea_level if target_sphere else 0.5)
		value_line_edit.grab_focus()
		value_line_edit.select_all()


func _on_line_edit_submitted(new_text: String) -> void:
	var parsed_val := new_text.to_float()
	parsed_val = clampf(parsed_val, 0.0, 1.0)
	
	if sea_slider != null:
		sea_slider.value = parsed_val
	if target_sphere != null:
		target_sphere.sea_level = parsed_val

	_close_line_edit()


func _on_line_edit_focus_exited() -> void:
	_close_line_edit()


func _close_line_edit() -> void:
	if value_line_edit != null and value_label != null:
		value_line_edit.visible = false
		value_label.visible = true
		_update_number_display(target_sphere.sea_level if target_sphere else 0.5)


func _update_number_display(val: float) -> void:
	if value_label != null:
		value_label.text = "[ %.3f ]" % val


func _on_stats_updated(ocean_pct: float, land_pct: float, current_sea: float, p_name: String) -> void:
	if planet_name_label != null:
		var sc_def := target_sphere.sc_default_sea_level if target_sphere else 0.5
		planet_name_label.text = "PLANET: %s  (SC Default: %.3f)" % [p_name.to_upper(), sc_def]

	if sea_slider != null and not is_equal_approx(sea_slider.value, current_sea):
		sea_slider.set_value_no_signal(current_sea)

	_update_number_display(current_sea)

	if stats_label != null:
		stats_label.text = "Surface:  %.1f%% Ocean   |   %.1f%% Land" % [ocean_pct, land_pct]
