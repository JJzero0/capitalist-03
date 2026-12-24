extends Control
@onready var days_input: LineEdit = $VBoxContainer/DaysInput
@onready var confirm_button: Button = $VBoxContainer/ConfirmButton
@onready var cancel_button: Button = $VBoxContainer/CancelButton

func _ready() -> void:
	confirm_button.pressed.connect(_on_confirm_pressed)
	cancel_button.pressed.connect(hide)

func _on_confirm_pressed() -> void:
	var days := days_input.text.strip_edges().to_int()
	if days <= 0:
		return

	var background := get_tree().get_first_node_in_group("app_shell")
	background.start_warp_days(days)
	hide()
