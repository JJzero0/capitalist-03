extends Button

func _ready() -> void:
	pressed.connect(_on_pressed)

func _on_pressed() -> void:
	var loadables_list := preload("res://UI/Menus/loadables_list.tscn").instantiate()

	var menu_control := get_owner()
	var overlay := menu_control.get_parent()

	overlay.add_child(loadables_list)
	menu_control.hide()
