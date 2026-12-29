extends Control

signal speed_change_requested(new_speed: float)
signal speed_changed(new_speed: float)
signal warp_requested
@onready var warp_button = $VBoxContainer/Date_n_Warp_Container/Warp
@onready var date_label = $VBoxContainer/Date_n_Warp_Container/displayDate
@onready var buttons_container = $VBoxContainer/SpeedContainer 
@onready var hour_arm = $VBoxContainer/Clock_background/Hours
@onready var minute_arm = $VBoxContainer/Clock_background/Minutes
var current_speed: float = 0.0

func rotate_clock_arms(speed: float, real_delta_seconds: float) -> void:
	var minute_degrees_per_second := speed * (360.0 / 60.0)
	var hour_degrees_per_second := minute_degrees_per_second / 60.0

	minute_arm.rotation_degrees += minute_degrees_per_second * real_delta_seconds
	hour_arm.rotation_degrees += hour_degrees_per_second * real_delta_seconds

func _process(delta: float) -> void:
	if current_speed == 0.0:
		set_process(false)
		return
	rotate_clock_arms(current_speed, delta)
	
func _button_speed(button: Button) -> float:
	return button.text.strip_edges().to_float()
	
func _ready():
	add_to_group("game_clock")
	set_process(current_speed != 0.0)
	if warp_button:
		warp_button.pressed.connect(func(): warp_requested.emit())
	for button in buttons_container.get_children():
		if button is Button:
			button.toggle_mode = true 
			button.pressed.connect(_on_button_pressed.bind(button))

func _on_button_pressed(selected_button: Button):
	var speed = 0.0
	var is_stop_button = selected_button.get_index() == buttons_container.get_child_count() - 1
	
	# Logic: If it's NOT the last button in the HBox, read its text as a number
	if not is_stop_button:
		speed = _button_speed(selected_button)
	
	set_speed(speed)
	speed_change_requested.emit(speed)

func set_speed(speed: float) -> void:
	current_speed = speed
	set_process(current_speed != 0.0)
	_update_button_visuals(speed)
	speed_changed.emit(current_speed)

func set_speed_by_index(index: int) -> void:
	var target_speed := get_speed_by_index(index)
	set_speed(target_speed)
	speed_change_requested.emit(target_speed)


# --- Helper for Root Script ---

# This allows the Root to ask: "What speed is the button at index X?"
func get_speed_by_index(index: int) -> float:
	var btns = buttons_container.get_children()
	if index >= 0 and index < btns.size() and btns[index] is Button:
		return _button_speed(btns[index])
	return 0.0

func get_current_speed() -> float:
	return current_speed

# Method for Root to push date updates down
func set_date_text(date_text: String):
	date_label.text = date_text

# Sync buttons visually using speed value
func set_button_toggle_state(speed: float):
	current_speed = speed
	set_process(current_speed != 0.0)
	_update_button_visuals(speed)
	speed_changed.emit(current_speed)

# Dedicated visual synchronization loop
func _update_button_visuals(target_speed: float):
	var btns = buttons_container.get_children()
	var total_btns = btns.size()
	
	for btn in btns:
		if btn is Button:
			var idx = btn.get_index()
			if target_speed == 0.0:
				# Press only the very last button (STOP)
				btn.button_pressed = (idx == total_btns - 1)
			else:
				# Press the button matching the target float speed value
				btn.button_pressed = (_button_speed(btn) == target_speed and idx < total_btns - 1)
