extends VBoxContainer

var folder_path := "user://saves/"

var group: ButtonGroup
var selected_state: String = ""

func _ready():
	group = ButtonGroup.new()
	populate_list()

func populate_list():
	if not DirAccess.dir_exists_absolute(folder_path):
		DirAccess.make_dir_recursive_absolute(folder_path)

	var dir := DirAccess.open(folder_path)
	if dir == null:
		push_error("Cannot open folder: " + folder_path)
		return

	var files: Array[String] = []
	dir.list_dir_begin()
	var file := dir.get_next()

	while file != "":
		if not dir.current_is_dir() and file.to_lower().ends_with(".json"):
			files.append(file)
		file = dir.get_next()

	dir.list_dir_end()
	files.sort()

	if files.is_empty():
		var empty_label := Label.new()
		empty_label.text = "No saved games found."
		empty_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		empty_label.add_theme_color_override("font_color", Color(0.7, 0.7, 0.7, 0.8))
		add_child(empty_label)
		return

	for f in files:
		_add_item(f)

func _add_item(filename: String):
	var btn := Button.new()
	btn.text = filename.get_basename()   # no .json
	btn.toggle_mode = true
	btn.button_group = group
	btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	btn.pressed.connect(func():
		selected_state = btn.text
	)

	btn.gui_input.connect(func(event: InputEvent):
		if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT and event.double_click:
			selected_state = btn.text
			btn.button_pressed = true
			var load_btn: Button = owner.find_child("Load_execute", true, false) as Button
			if load_btn != null and load_btn.has_method("_on_pressed"):
				load_btn.call("_on_pressed")
	)

	add_child(btn)

func get_selected_state() -> String:
	var btn := group.get_pressed_button()
	return btn.text if btn else ""
