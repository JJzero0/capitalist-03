extends Button

@export var list_node: VBoxContainer

func _ready() -> void:
	pressed.connect(_on_pressed)

func _on_pressed() -> void:
	if list_node == null:
		push_error("Load_execute has no list_node assigned.")
		return

	var selected_state: String = list_node.call("get_selected_state")

	if selected_state == "":
		print("Please select a world state first!")
		return

	var json_path: String = str(list_node.get("folder_path")) + selected_state + ".json"

	if not FileAccess.file_exists(json_path):
		push_error("Save file does not exist: " + json_path)
		return

	var loadables_root := owner

	var app_shell := get_tree().get_first_node_in_group("app_shell")
	if app_shell != null:
		# In-game pause menu flow: active session exists
		if not app_shell.has_method("initialize_session"):
			push_error("Active game session cannot load saves.")
			return

		var ok := bool(app_shell.call("initialize_session", json_path))
		if not ok:
			push_error("Failed to load save: " + json_path)
			return

		if loadables_root:
			loadables_root.queue_free()
		return

	# Main Menu flow: no active game session yet
	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg != null:
		if session_cfg.has_method("set_pending_load"):
			session_cfg.call("set_pending_load", json_path)
		else:
			session_cfg.pending_load_save_path = json_path

	if loadables_root:
		loadables_root.queue_free()

	get_tree().call_deferred("change_scene_to_file", "res://UI/background.tscn")
