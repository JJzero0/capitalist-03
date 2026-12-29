extends VBoxContainer

const SESSION_CONFIG := preload("res://src/ui/SessionConfig.gd")

var folder_path := "user://saves/"

var group: ButtonGroup
var selected_state: String = ""
var selected_header: Dictionary = {}
var version_banner_label: Label = null

func _ready():
	group = ButtonGroup.new()
	_ensure_version_banner()
	populate_list()

func _ensure_version_banner() -> void:
	var win := get_parent().get_parent() if get_parent() != null else null
	if win == null:
		return
	var existing := win.find_child("SaveVersionBanner", true, false) as Label
	if existing != null:
		version_banner_label = existing
		return
	var lbl := Label.new()
	lbl.name = "SaveVersionBanner"
	lbl.anchor_left = 0.0
	lbl.anchor_top = 1.0
	lbl.anchor_right = 1.0
	lbl.anchor_bottom = 1.0
	lbl.offset_left = 10.0
	lbl.offset_top = -30.0
	lbl.offset_right = -152.0
	lbl.offset_bottom = -4.0
	lbl.add_theme_font_size_override("font_size", 12)
	lbl.clip_text = true
	lbl.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	lbl.text = "Current save version: v%d (Planetary)" % SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION
	lbl.add_theme_color_override("font_color", Color(0.76, 0.84, 0.90, 0.9))
	win.add_child.call_deferred(lbl)
	version_banner_label = lbl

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

func _update_banner_for_header(header: Dictionary) -> void:
	if version_banner_label == null:
		return
	if header.is_empty() or not bool(header.get("valid", false)):
		version_banner_label.text = "Current save version: v%d (Planetary)" % SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION
		version_banner_label.add_theme_color_override("font_color", Color(0.76, 0.84, 0.90, 0.9))
		return
	var gsv := int(header.get("game_save_version", 1))
	if bool(header.get("is_outdated", false)):
		version_banner_label.text = "⚠ Older save (v%d vs current v%d) — missing planetary climate seed; auto-upgrades on save" % [
			gsv, SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION
		]
		version_banner_label.add_theme_color_override("font_color", Color(1.0, 0.78, 0.30, 1.0))
	elif bool(header.get("is_newer", false)):
		version_banner_label.text = "⚠ Newer save format (v%d > current v%d)" % [gsv, SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION]
		version_banner_label.add_theme_color_override("font_color", Color(1.0, 0.55, 0.35, 1.0))
	else:
		var body := str(header.get("body_name", ""))
		var seed_val := int(header.get("climate_seed", 0))
		var seed_tag := (" · Climate Seed %d" % seed_val) if seed_val > 0 else ""
		version_banner_label.text = "✔ Save v%d (Planetary)%s%s" % [
			gsv, (" · " + body) if not body.is_empty() else "", seed_tag
		]
		version_banner_label.add_theme_color_override("font_color", Color(0.45, 0.92, 0.62, 1.0))

func _add_item(filename: String):
	var base_name := filename.get_basename()
	var full_path := folder_path + filename
	var header := SESSION_CONFIG.inspect_save_file_header(full_path)
	var is_outdated := bool(header.get("is_outdated", false))
	var is_newer := bool(header.get("is_newer", false))
	var gsv := int(header.get("game_save_version", 1))
	var body := str(header.get("body_name", ""))
	var seed_val := int(header.get("climate_seed", 0))

	var btn := Button.new()
	btn.set_meta("save_basename", base_name)
	btn.set_meta("save_header", header)
	btn.alignment = HORIZONTAL_ALIGNMENT_LEFT

	var meta_parts := PackedStringArray()
	if is_outdated:
		meta_parts.append("OLD v%d" % gsv)
	elif is_newer:
		meta_parts.append("NEW v%d" % gsv)
	else:
		meta_parts.append("v%d" % gsv)
	if not body.is_empty():
		meta_parts.append(body)
	if seed_val > 0:
		meta_parts.append("Seed %d" % seed_val)

	var prefix := "⚠ " if (is_outdated or is_newer) else ""
	btn.text = "%s%s   [%s]" % [prefix, base_name, " · ".join(meta_parts)]
	if is_outdated:
		btn.add_theme_color_override("font_color", Color(1.0, 0.80, 0.34, 1.0))
		btn.add_theme_color_override("font_hover_color", Color(1.0, 0.88, 0.50, 1.0))
		btn.tooltip_text = "Older save format (v%d — pre-planetary). Current format is v%d (Planetary).\nLoads safely with default climate seed and upgrades to v%d when saved." % [
			gsv, SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION, SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION
		]
	elif is_newer:
		btn.add_theme_color_override("font_color", Color(1.0, 0.52, 0.36, 1.0))
		btn.tooltip_text = "Created by a newer save version (v%d > current v%d)." % [gsv, SESSION_CONFIG.CURRENT_GAME_SAVE_VERSION]
	else:
		btn.add_theme_color_override("font_color", Color(0.90, 0.96, 0.92, 1.0))
		btn.tooltip_text = "Save v%d (Planetary) · Planet: %s · Climate Seed: %d" % [
			gsv, body if not body.is_empty() else "Unknown", seed_val
		]

	btn.toggle_mode = true
	btn.button_group = group
	btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL

	btn.pressed.connect(func():
		selected_state = base_name
		selected_header = header
		_update_banner_for_header(header)
	)

	btn.gui_input.connect(func(event: InputEvent):
		if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT and event.double_click:
			selected_state = base_name
			selected_header = header
			btn.button_pressed = true
			_update_banner_for_header(header)
			var load_btn: Button = owner.find_child("Load_execute", true, false) as Button
			if load_btn != null and load_btn.has_method("_on_pressed"):
				load_btn.call("_on_pressed")
	)

	add_child(btn)

func get_selected_state() -> String:
	var btn := group.get_pressed_button()
	if btn == null:
		return ""
	if btn.has_meta("save_basename"):
		return str(btn.get_meta("save_basename"))
	return btn.text
