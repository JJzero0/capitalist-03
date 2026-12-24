extends Control

@onready var window: Window = $Window

func _ready() -> void:
	window.close_requested.connect(_return_to_pause_menu)

func _return_to_pause_menu() -> void:
	var overlay := get_parent()

	if overlay:
		for child in overlay.get_children():
			if child != self and child.name == "Menu_control":
				child.show()
				break

	queue_free()
