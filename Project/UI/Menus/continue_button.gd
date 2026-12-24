extends Button

func _ready() -> void:
	pressed.connect(_on_pressed)

func _on_pressed() -> void:
	var menu_control := get_owner()
	if menu_control:
		menu_control.hide()
