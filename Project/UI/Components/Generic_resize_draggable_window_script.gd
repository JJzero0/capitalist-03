extends Control

#region Signals
# Content can listen to this when it needs to reload.
signal refresh_requested
#endregion


#region Node References
@onready var moving_panel: Control = $Surrounding_container/Top_block/Moving_panel
@onready var update_button: Button = $Surrounding_container/Top_block/Moving_panel/Corner_block/Update_button
@onready var close_button: Button = $Surrounding_container/Top_block/Table_close_button
@onready var resize_handle: Control = $Surrounding_container/bottom_line_container/Resize_panel
@onready var content: MarginContainer = $Surrounding_container/Content
#endregion


#region Window State
var dragging := false
var drag_offset := Vector2.ZERO

var resizing := false
var resize_start_size := Vector2.ZERO
var resize_start_mouse_pos := Vector2.ZERO
#endregion


#region Popup State
# The same popup handles either position or size.
const TWO_VALUE_POPUP_SCENE := preload("res://UI/Components/TwoValuePopup.tscn")

var value_popup
var popup_edits_size := false
#endregion


#region Setup
func _ready() -> void:
	set_process(false)
	moving_panel.gui_input.connect(_on_moving_panel_gui_input)
	resize_handle.gui_input.connect(_on_resize_handle_gui_input)

	update_button.pressed.connect(func(): refresh_requested.emit())
	close_button.pressed.connect(_close_window)
#endregion


#region Content
# Call after the window is ready, passing an unparented Control.
# You can also place content directly inside Content in the editor.
func add_content(node: Control) -> void:
	content.add_child(node)
#endregion


#region Movement And Resizing
func _process(_delta: float) -> void:
	# Stop even if the mouse was released outside the handle.
	if not Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		dragging = false
		resizing = false
		set_process(false)
		return

	if dragging:
		global_position = get_global_mouse_position() - drag_offset

	if resizing:
		var mouse_delta := get_global_mouse_position() - resize_start_mouse_pos
		size = (resize_start_size + mouse_delta).max(get_combined_minimum_size())


func _close_window() -> void:
	dragging = false
	resizing = false
	set_process(false)

	if is_instance_valid(value_popup):
		value_popup.hide()

	hide()
#endregion


#region Exact Position Or Size
# Right-click chooses what the popup's X/Y values control.
func _open_value_popup(edit_size: bool) -> void:
	dragging = false
	resizing = false
	set_process(false)
	popup_edits_size = edit_size

	if not is_instance_valid(value_popup):
		value_popup = TWO_VALUE_POPUP_SCENE.instantiate()
		add_child(value_popup)
		value_popup.submitted.connect(_on_values_submitted)

	value_popup.position = get_local_mouse_position()
	value_popup.open(size if edit_size else global_position)


func _on_values_submitted(values: Vector2) -> void:
	if popup_edits_size:
		size = values.max(get_combined_minimum_size())
	else:
		global_position = values
#endregion


#region Moving Panel Input
# Left-click drags; right-click opens position inputs.
func _on_moving_panel_gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
			_open_value_popup(false)
			moving_panel.accept_event()

		elif event.button_index == MOUSE_BUTTON_LEFT:
			dragging = event.pressed
			resizing = false
			drag_offset = get_global_mouse_position() - global_position
			set_process(dragging)
			moving_panel.accept_event()
#endregion


#region Resize Handle Input
# Left-click resizes; right-click opens size inputs.
func _on_resize_handle_gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
			_open_value_popup(true)
			resize_handle.accept_event()

		elif event.button_index == MOUSE_BUTTON_LEFT:
			resizing = event.pressed
			dragging = false
			resize_start_size = size
			resize_start_mouse_pos = get_global_mouse_position()
			set_process(resizing)
			resize_handle.accept_event()
#endregion
