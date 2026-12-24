extends Button

func _ready() -> void:
	pressed.connect(_on_pressed)

func _on_pressed() -> void:
	var session := UIHelpers.find_parent_with_method(self, "open_entity_table")

	if session == null:
		return

	session.call("open_entity_table")
