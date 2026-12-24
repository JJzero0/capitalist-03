extends Button

const WINDOW_SIZE := Vector2i(600, 800)
const TEXT_BOX_SIZE := Vector2(540, 680)
const BASE_CHARS_PER_SECOND := 60.0
const FAST_MULTIPLIER := 3.0

const DIRECTIVE_TEXT := """FRONTIER AGRARIAN SURVEY DIRECTIVE 01

Issued by: Ministry of Agrarian Expansion
Assigned unit: Expedition Group 7

You have been assigned to establish a temporary survey camp beyond the eastern farmland boundary.

Primary objectives:
- Inventory assigned personnel and supplies.
- Confirm local soil and water conditions.
- Submit a preliminary agrarian potential report within 30 days.

Personnel assigned: 5
Food supply: 30 days
Equipment status: limited

Failure to provide useful findings may result in cancellation of further supply deliveries.
"""

var dialog: AcceptDialog
var scroll: ScrollContainer
var body: Label

var visible_chars := 0.0
var reveal_speed := BASE_CHARS_PER_SECOND
var reveal_clicks := 0
var reveal_finished := false


func _ready() -> void:
	pressed.connect(_on_pressed)
	set_process(false)


func _on_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Campaign-Tutorial/CampaignMenu.tscn")


func _process(delta: float) -> void:
	if body == null or not is_instance_valid(body):
		set_process(false)
		return

	if reveal_finished:
		return

	visible_chars += reveal_speed * delta
	body.visible_characters = mini(int(visible_chars), DIRECTIVE_TEXT.length())

	if body.visible_characters >= DIRECTIVE_TEXT.length():
		_finish_reveal()


func _on_reveal_gui_input(event: InputEvent, source: Control) -> void:
	if reveal_finished:
		return

	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		reveal_clicks += 1

		if reveal_clicks == 1:
			reveal_speed = BASE_CHARS_PER_SECOND * FAST_MULTIPLIER
		else:
			_finish_reveal()

		source.accept_event()


func _finish_reveal() -> void:
	reveal_finished = true
	body.visible_characters = -1
	dialog.get_ok_button().disabled = false
	set_process(false)


func _begin_tutorial() -> void:
	# Hide the main menu
	var menu_control := get_owner()
	if menu_control:
		menu_control.hide()

	_close_dialog()

	# Start the new Tutorial System!
	# User Autoloads are children of the root node
	var tut_dir = get_node_or_null("/root/TutDirAutoload")
	if tut_dir:
		tut_dir.start_tutorial()
	else:
		print("WARNING: TutDirAutoload Autoload not found! Falling back to raw time stop.")
		var app_shell := get_tree().get_first_node_in_group("app_shell")
		if app_shell and app_shell.has_method("stop_game_time"):
			app_shell.call("stop_game_time")



func _close_dialog() -> void:
	set_process(false)

	if dialog and is_instance_valid(dialog):
		dialog.queue_free()
