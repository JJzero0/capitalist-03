extends Control

const PortraitCatalog := preload("res://UI/Components/Portrait/PortraitCatalog.gd")
const CharacterPresetStore := preload("res://UI/Components/Portrait/CharacterPresetStore.gd")

## CharacterEditor.gd
## Interactive 3.5:4.5 head-and-shoulders character portrait editor with:
## - Save/Load character presets (user://characters/)
## - Biological Sex, Modern Era surgical transition gate, Post-Op flag (forces Sterile), and Fertility Index
## - Sex-aware default randomizer (no beard for biological or post-op females) while manual controls stay free

@onready var back_to_menu_btn: Button = %BackToMenuButton
@onready var main_portrait: Node = %MainPortraitView
@onready var mini_portrait: Node = %MiniPortraitView
@onready var recap_label: Label = %RecapLabel

@onready var face_code_edit: LineEdit = %FaceCodeEdit
@onready var apply_face_btn: Button = %ApplyFaceCodeButton
@onready var copy_face_btn: Button = %CopyFaceCodeButton

@onready var appearance_code_edit: LineEdit = %AppearanceCodeEdit
@onready var apply_appearance_btn: Button = %ApplyAppearanceCodeButton
@onready var copy_appearance_btn: Button = %CopyAppearanceCodeButton

@onready var free_style_check: CheckBox = %FreeStyleCheck
@onready var random_all_btn: Button = %RandomAllButton
@onready var random_face_btn: Button = %RandomFaceButton
@onready var random_appearance_btn: Button = %RandomAppearanceButton
@onready var save_char_btn: Button = %SaveCharacterButton
@onready var load_char_btn: Button = %LoadCharacterButton
@onready var status_label: Label = %StatusLabel
@onready var controls_vbox: VBoxContainer = %ControlsVBox

var _rng := RandomNumberGenerator.new()
var _face: Dictionary = {}
var _appearance: Dictionary = {}
var _locks: Dictionary = {}

# Explicit biological & era-gated simulation properties
var _biological_sex: String = "male"
var _modern_era_enabled: bool = false
var _post_op_transition: bool = false
var _fertility_index: float = 0.85
var _non_post_op_fertility: float = 0.85
var _current_character_name: String = ""

# UI bindings
var _field_widgets: Dictionary = {}
var _bio_sex_opt: OptionButton
var _bio_sex_lock_btn: Button
var _modern_era_check: CheckButton
var _post_op_check: CheckButton
var _fertility_slider: HSlider
var _fertility_val_label: Label
var _fertility_lock_btn: Button
var _rule_hint_label: Label
var _syncing_ui: bool = false

# Save / Load dialogs
var _save_dialog: ConfirmationDialog
var _save_name_edit: LineEdit
var _save_overwrite_check: CheckBox
var _load_dialog: ConfirmationDialog
var _load_list: ItemList
var _delete_preset_btn: Button


func _ready() -> void:
	_rng.randomize()
	PortraitCatalog.ensure_loaded()
	_face = PortraitCatalog.default_face()
	_appearance = PortraitCatalog.default_appearance()

	_build_controls()
	_build_dialogs()
	_connect_signals()
	_sync_ui_and_render()


func _connect_signals() -> void:
	back_to_menu_btn.pressed.connect(func():
		get_tree().change_scene_to_file("res://UI/Menus/MainMenu.tscn")
	)
	random_all_btn.pressed.connect(_on_random_all_pressed)
	random_face_btn.pressed.connect(_on_random_face_pressed)
	random_appearance_btn.pressed.connect(_on_random_appearance_pressed)
	free_style_check.toggled.connect(func(_v): _update_biology_ui())

	save_char_btn.pressed.connect(_on_save_character_pressed)
	load_char_btn.pressed.connect(_on_load_character_pressed)

	apply_face_btn.pressed.connect(_on_apply_face_code)
	face_code_edit.text_submitted.connect(func(_t): _on_apply_face_code())
	copy_face_btn.pressed.connect(func():
		DisplayServer.clipboard_set(face_code_edit.text)
		_set_status("Copied Face Code: " + face_code_edit.text)
	)

	apply_appearance_btn.pressed.connect(_on_apply_appearance_code)
	appearance_code_edit.text_submitted.connect(func(_t): _on_apply_appearance_code())
	copy_appearance_btn.pressed.connect(func():
		DisplayServer.clipboard_set(appearance_code_edit.text)
		_set_status("Copied Appearance Code: " + appearance_code_edit.text)
	)


func _build_controls() -> void:
	for child in controls_vbox.get_children():
		child.queue_free()
	_field_widgets.clear()

	_add_section_header("BIOLOGY & ERA  (Reproduction & Transition State)")
	_build_biology_controls()
	controls_vbox.add_child(HSeparator.new())

	_add_section_header("FACE  (Identity / Genetics)")
	for field in PortraitCatalog.FACE_FIELDS:
		_add_field_row(field, true)

	controls_vbox.add_child(HSeparator.new())
	_add_section_header("APPEARANCE  (Style / Disguise — Unrestricted)")
	for field in PortraitCatalog.APPEARANCE_FIELDS:
		_add_field_row(field, false)

	var note := Label.new()
	note.text = "Clothes / shoulders layer reserved for future update (appends to Appearance Code cleanly)."
	note.add_theme_color_override("font_color", Color(0.50, 0.56, 0.65, 1.0))
	note.add_theme_font_size_override("font_size", 11)
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	controls_vbox.add_child(note)


func _build_biology_controls() -> void:
	# Biological Sex row
	var sex_row := HBoxContainer.new()
	sex_row.add_theme_constant_override("separation", 6)
	controls_vbox.add_child(sex_row)

	var sex_lbl := Label.new()
	sex_lbl.text = "Bio Sex"
	sex_lbl.custom_minimum_size = Vector2(78, 0)
	sex_row.add_child(sex_lbl)

	_bio_sex_lock_btn = _make_lock_button("bio_sex")
	sex_row.add_child(_bio_sex_lock_btn)

	_bio_sex_opt = OptionButton.new()
	_bio_sex_opt.custom_minimum_size = Vector2(140, 28)
	_bio_sex_opt.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_bio_sex_opt.add_item("Male (Biological)", 0)
	_bio_sex_opt.add_item("Female (Biological)", 1)
	_bio_sex_opt.item_selected.connect(func(idx: int):
		if _syncing_ui:
			return
		_biological_sex = "female" if idx == 1 else "male"
		_apply_sex_presentation_cues()
		_sync_ui_and_render()
		_set_status("Biological Sex set to %s." % _biological_sex.capitalize())
	)
	sex_row.add_child(_bio_sex_opt)

	# Modern Era + Post-Op Transition row
	var era_row := HBoxContainer.new()
	era_row.add_theme_constant_override("separation", 12)
	controls_vbox.add_child(era_row)

	_modern_era_check = CheckButton.new()
	_modern_era_check.text = "Modern Era (Trans Tech)"
	_modern_era_check.tooltip_text = "Before modern surgical tech, post-op transition is unavailable."
	_modern_era_check.toggled.connect(func(pressed: bool):
		if _syncing_ui:
			return
		_modern_era_enabled = pressed
		if not _modern_era_enabled and _post_op_transition:
			_set_post_op(false)
			_apply_sex_presentation_cues()
		_sync_ui_and_render()
	)
	era_row.add_child(_modern_era_check)

	_post_op_check = CheckButton.new()
	_post_op_check.text = "Post-Op Transitioned"
	_post_op_check.tooltip_text = "Post-surgical sex transition. Guarantees Sterile (Fertility 0.00)."
	_post_op_check.toggled.connect(func(pressed: bool):
		if _syncing_ui:
			return
		_set_post_op(pressed)
		_apply_sex_presentation_cues()
		_sync_ui_and_render()
	)
	era_row.add_child(_post_op_check)

	# Fertility Index row
	var fert_row := HBoxContainer.new()
	fert_row.add_theme_constant_override("separation", 6)
	controls_vbox.add_child(fert_row)

	var fert_lbl := Label.new()
	fert_lbl.text = "Fertility"
	fert_lbl.custom_minimum_size = Vector2(78, 0)
	fert_row.add_child(fert_lbl)

	_fertility_lock_btn = _make_lock_button("fertility")
	fert_row.add_child(_fertility_lock_btn)

	_fertility_slider = HSlider.new()
	_fertility_slider.min_value = 0.0
	_fertility_slider.max_value = 1.0
	_fertility_slider.step = 0.01
	_fertility_slider.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_fertility_slider.custom_minimum_size = Vector2(110, 24)
	_fertility_slider.value_changed.connect(func(val: float):
		if _syncing_ui or _post_op_transition:
			return
		_fertility_index = snappedf(val, 0.01)
		_non_post_op_fertility = _fertility_index
		_update_biology_ui()
	)
	fert_row.add_child(_fertility_slider)

	_fertility_val_label = Label.new()
	_fertility_val_label.custom_minimum_size = Vector2(128, 0)
	_fertility_val_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	fert_row.add_child(_fertility_val_label)

	_rule_hint_label = Label.new()
	_rule_hint_label.add_theme_color_override("font_color", Color(0.58, 0.66, 0.76, 1.0))
	_rule_hint_label.add_theme_font_size_override("font_size", 11)
	_rule_hint_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	controls_vbox.add_child(_rule_hint_label)


func _set_post_op(enabled: bool) -> void:
	if enabled and not _modern_era_enabled:
		_post_op_transition = false
		return
	if enabled and not _post_op_transition:
		_non_post_op_fertility = _fertility_index
		_post_op_transition = true
		_fertility_index = 0.0
	elif not enabled and _post_op_transition:
		_post_op_transition = false
		_fertility_index = _non_post_op_fertility


func _build_dialogs() -> void:
	# Save Dialog
	_save_dialog = ConfirmationDialog.new()
	_save_dialog.title = "Save Character Preset"
	_save_dialog.ok_button_text = "Save"
	var sv := VBoxContainer.new()
	sv.custom_minimum_size = Vector2(360, 0)
	sv.add_theme_constant_override("separation", 8)
	var slbl := Label.new()
	slbl.text = "Character Name:"
	sv.add_child(slbl)
	_save_name_edit = LineEdit.new()
	_save_name_edit.placeholder_text = "e.g. Kira Vance"
	sv.add_child(_save_name_edit)
	_save_overwrite_check = CheckBox.new()
	_save_overwrite_check.text = "Replace existing file if same name"
	_save_overwrite_check.button_pressed = false
	sv.add_child(_save_overwrite_check)
	_save_dialog.add_child(sv)
	_save_dialog.confirmed.connect(_on_save_confirmed)
	_save_name_edit.text_submitted.connect(func(_t):
		_save_dialog.hide()
		_on_save_confirmed()
	)
	add_child(_save_dialog)

	# Load Dialog
	_load_dialog = ConfirmationDialog.new()
	_load_dialog.title = "Load Saved Character"
	_load_dialog.ok_button_text = "Load Selected"
	var lv := VBoxContainer.new()
	lv.custom_minimum_size = Vector2(480, 280)
	lv.add_theme_constant_override("separation", 8)
	_load_list = ItemList.new()
	_load_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_load_list.item_activated.connect(func(_idx):
		_load_dialog.hide()
		_on_load_confirmed()
	)
	lv.add_child(_load_list)
	_delete_preset_btn = Button.new()
	_delete_preset_btn.text = "Delete Selected"
	_delete_preset_btn.pressed.connect(_on_delete_preset_pressed)
	lv.add_child(_delete_preset_btn)
	_load_dialog.add_child(lv)
	_load_dialog.confirmed.connect(_on_load_confirmed)
	add_child(_load_dialog)


func _add_section_header(title: String) -> void:
	var lbl := Label.new()
	lbl.text = title
	lbl.add_theme_font_size_override("font_size", 14)
	lbl.add_theme_color_override("font_color", Color(0.68, 0.80, 0.96, 1.0))
	controls_vbox.add_child(lbl)


func _make_lock_button(lock_key: String) -> Button:
	var lock_btn := Button.new()
	lock_btn.text = "Lock"
	lock_btn.toggle_mode = true
	lock_btn.custom_minimum_size = Vector2(48, 28)
	lock_btn.tooltip_text = "Keep this trait unchanged when randomizing"
	lock_btn.toggled.connect(func(pressed: bool):
		_locks[lock_key] = pressed
		lock_btn.text = "Locked" if pressed else "Lock"
	)
	return lock_btn


func _add_field_row(field: Dictionary, is_face: bool) -> void:
	var key: String = field["key"]
	var min_v: int = int(field["min"])
	var max_v: int = maxi(min_v, PortraitCatalog.get_field_max(field))

	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 4)
	controls_vbox.add_child(box)

	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 6)
	box.add_child(row)

	var lbl := Label.new()
	lbl.text = str(field["label"])
	lbl.custom_minimum_size = Vector2(78, 0)
	lbl.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	row.add_child(lbl)

	var lock_btn := _make_lock_button(key)
	row.add_child(lock_btn)

	var prev_btn := Button.new()
	prev_btn.text = "<"
	prev_btn.custom_minimum_size = Vector2(28, 28)
	prev_btn.pressed.connect(func(): _step_field(key, is_face, min_v, max_v, -1))
	row.add_child(prev_btn)

	var opt_btn := OptionButton.new()
	opt_btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	opt_btn.custom_minimum_size = Vector2(140, 28)
	var labels := PortraitCatalog.get_option_labels(field)
	for i in range(labels.size()):
		var val := min_v + i
		opt_btn.add_item(labels[i], val)
	opt_btn.item_selected.connect(func(idx: int):
		if _syncing_ui:
			return
		_set_field_value(key, is_face, opt_btn.get_item_id(idx))
	)
	row.add_child(opt_btn)

	var next_btn := Button.new()
	next_btn.text = ">"
	next_btn.custom_minimum_size = Vector2(28, 28)
	next_btn.pressed.connect(func(): _step_field(key, is_face, min_v, max_v, 1))
	row.add_child(next_btn)

	var swatch_btns: Array[Button] = []
	if field.has("palette"):
		var swatch_row := HBoxContainer.new()
		swatch_row.add_theme_constant_override("separation", 4)
		var spacer := Control.new()
		spacer.custom_minimum_size = Vector2(134, 0)
		swatch_row.add_child(spacer)

		var pal := _get_palette(str(field["palette"]))
		for i in range(pal.size()):
			var swatch_val := i + 1
			var sw := _make_swatch_button(str(pal[i]["hex"]), str(pal[i]["name"]))
			sw.pressed.connect(func(): _set_field_value(key, is_face, swatch_val))
			swatch_row.add_child(sw)
			swatch_btns.append(sw)
		box.add_child(swatch_row)

	_field_widgets[key] = {
		"field": field,
		"is_face": is_face,
		"option_btn": opt_btn,
		"lock_btn": lock_btn,
		"swatch_btns": swatch_btns,
	}


func _make_swatch_button(hex: String, tooltip: String) -> Button:
	var btn := Button.new()
	btn.custom_minimum_size = Vector2(22, 18)
	btn.tooltip_text = tooltip
	var col := Color.html("#" + hex)

	var sb := StyleBoxFlat.new()
	sb.bg_color = col
	sb.border_width_left = 1
	sb.border_width_top = 1
	sb.border_width_right = 1
	sb.border_width_bottom = 1
	sb.border_color = Color(0.20, 0.24, 0.30, 1.0)
	sb.corner_radius_top_left = 3
	sb.corner_radius_top_right = 3
	sb.corner_radius_bottom_right = 3
	sb.corner_radius_bottom_left = 3

	var sb_active := sb.duplicate() as StyleBoxFlat
	sb_active.border_width_left = 2
	sb_active.border_width_top = 2
	sb_active.border_width_right = 2
	sb_active.border_width_bottom = 2
	sb_active.border_color = Color(0.95, 0.97, 1.0, 1.0)

	btn.add_theme_stylebox_override("normal", sb)
	btn.add_theme_stylebox_override("hover", sb_active)
	btn.add_theme_stylebox_override("pressed", sb_active)
	return btn


func _get_palette(pal_name: String) -> Array[Dictionary]:
	match pal_name:
		"skin": return PortraitCatalog.SKIN_PALETTE
		"hair": return PortraitCatalog.HAIR_PALETTE
		"backdrop": return PortraitCatalog.BACKDROP_PALETTE
	return []


func _step_field(key: String, is_face: bool, min_v: int, max_v: int, delta: int) -> void:
	var store := _face if is_face else _appearance
	var cur := int(store.get(key, min_v))
	var span := max_v - min_v + 1
	if span <= 0:
		return
	var next_val := min_v + posmod((cur - min_v) + delta, span)
	_set_field_value(key, is_face, next_val)


func _set_field_value(key: String, is_face: bool, val: int) -> void:
	if is_face:
		_face[key] = val
	else:
		_appearance[key] = val
	_sync_ui_and_render()


func _on_random_all_pressed() -> void:
	if not _locks.get("bio_sex", false):
		_biological_sex = "female" if _rng.randf() < 0.5 else "male"
	if _modern_era_enabled and _rng.randf() < 0.04:
		_set_post_op(true)
	elif not _modern_era_enabled:
		_set_post_op(false)
	elif not _locks.get("fertility", false) and _post_op_transition and _rng.randf() < 0.95:
		_set_post_op(false)

	if not _locks.get("fertility", false) and not _post_op_transition:
		_fertility_index = snappedf(_rng.randf_range(0.15, 1.0), 0.01)
		_non_post_op_fertility = _fertility_index

	_face = PortraitCatalog.randomize_face(_rng, _face, _locks)
	_appearance = PortraitCatalog.randomize_appearance(
		_rng, _appearance, _locks, _biological_sex, _post_op_transition, free_style_check.button_pressed
	)
	_sync_ui_and_render()
	_set_status("Randomized unlocked Biology, Face & Appearance traits.")


func _on_random_face_pressed() -> void:
	_face = PortraitCatalog.randomize_face(_rng, _face, _locks)
	_sync_ui_and_render()
	_set_status("Randomized Face traits.")


func _on_random_appearance_pressed() -> void:
	_appearance = PortraitCatalog.randomize_appearance(
		_rng, _appearance, _locks, _biological_sex, _post_op_transition, free_style_check.button_pressed
	)
	_sync_ui_and_render()
	_set_status("Randomized Appearance traits.")


func _on_apply_face_code() -> void:
	_face = PortraitCatalog.decode_face(face_code_edit.text, _face)
	_sync_ui_and_render()
	_set_status("Applied Face Code: " + face_code_edit.text)


func _on_apply_appearance_code() -> void:
	_appearance = PortraitCatalog.decode_appearance(appearance_code_edit.text, _appearance)
	_sync_ui_and_render()
	_set_status("Applied Appearance Code: " + appearance_code_edit.text)


func _on_save_character_pressed() -> void:
	if _current_character_name.is_empty():
		_save_name_edit.text = "Char_%s" % PortraitCatalog.encode_face(_face).substr(0, 6)
	else:
		_save_name_edit.text = _current_character_name
	_save_overwrite_check.button_pressed = false
	_save_dialog.popup_centered()
	_save_name_edit.grab_focus()
	_save_name_edit.select_all()


func _on_save_confirmed() -> void:
	var preset := {
		"name": _save_name_edit.text.strip_edges(),
		"biological_sex": _biological_sex,
		"modern_era": _modern_era_enabled,
		"post_op_transition": _post_op_transition,
		"fertility_index": get_effective_fertility(),
		"face_code": PortraitCatalog.encode_face(_face),
		"appearance_code": PortraitCatalog.encode_appearance(_appearance),
	}
	var res := CharacterPresetStore.save_preset(preset, _save_overwrite_check.button_pressed)
	if res.get("ok", false):
		_current_character_name = str(res["name"])
		_update_biology_ui()
		_set_status("Saved '%s' to user://characters/." % _current_character_name)
	else:
		_set_status("Save failed: " + str(res.get("error", "unknown error")))


func _on_load_character_pressed() -> void:
	_refresh_load_list()
	_load_dialog.popup_centered()


func _refresh_load_list() -> void:
	_load_list.clear()
	var presets := CharacterPresetStore.list_presets()
	for p in presets:
		var pname := str(p.get("name", "Unnamed"))
		var sex := str(p.get("biological_sex", "male")).capitalize()
		var post_op := bool(p.get("post_op_transition", false))
		var fert := 0.0 if post_op else float(p.get("fertility_index", 0.85))
		var post_tag := " | Post-Op" if post_op else ""
		var fert_tag := "Sterile" if fert <= 0.0 else ("Fert %.2f" % fert)
		_load_list.add_item("%s  [%s%s | %s | F:%s A:%s]" % [
			pname, sex, post_tag, fert_tag,
			str(p.get("face_code", "")), str(p.get("appearance_code", ""))
		])
		_load_list.set_item_metadata(_load_list.item_count - 1, p)


func _on_load_confirmed() -> void:
	var sel := _load_list.get_selected_items()
	if sel.is_empty():
		return
	var p: Variant = _load_list.get_item_metadata(sel[0])
	if not (p is Dictionary):
		return
	apply_preset_dict(p)
	_set_status("Loaded character '%s'." % _current_character_name)


func _on_delete_preset_pressed() -> void:
	var sel := _load_list.get_selected_items()
	if sel.is_empty():
		return
	var p: Variant = _load_list.get_item_metadata(sel[0])
	if not (p is Dictionary):
		return
	var fpath := str(p.get("_file_path", ""))
	if CharacterPresetStore.delete_preset(fpath) == OK:
		_refresh_load_list()
		_set_status("Deleted saved character.")


func apply_preset_dict(p: Dictionary) -> void:
	_current_character_name = str(p.get("name", ""))
	var sex_raw := str(p.get("biological_sex", "male")).to_lower()
	_biological_sex = "female" if sex_raw == "female" else "male"
	_post_op_transition = bool(p.get("post_op_transition", false))
	_modern_era_enabled = bool(p.get("modern_era", _post_op_transition))
	if _post_op_transition:
		_modern_era_enabled = true
		_fertility_index = 0.0
	else:
		_fertility_index = clampf(float(p.get("fertility_index", 0.85)), 0.0, 1.0)
		_non_post_op_fertility = _fertility_index
	_face = PortraitCatalog.decode_face(str(p.get("face_code", "")), _face)
	_appearance = PortraitCatalog.decode_appearance(str(p.get("appearance_code", "")), _appearance)
	_sync_ui_and_render()


func _apply_sex_presentation_cues() -> void:
	if free_style_check != null and free_style_check.button_pressed:
		return
	if PortraitCatalog.is_presenting_female(_biological_sex, _post_op_transition) and not _locks.get("beard", false):
		_appearance["beard"] = 0


func get_effective_fertility() -> float:
	return 0.0 if _post_op_transition else _fertility_index


func _update_biology_ui() -> void:
	_syncing_ui = true
	_bio_sex_opt.select(1 if _biological_sex == "female" else 0)
	_modern_era_check.button_pressed = _modern_era_enabled
	_post_op_check.disabled = not _modern_era_enabled
	_post_op_check.button_pressed = _post_op_transition

	var eff_fert := get_effective_fertility()
	_fertility_slider.editable = not _post_op_transition
	_fertility_slider.value = eff_fert
	if _post_op_transition:
		_fertility_val_label.text = "0.00 (Sterile - Post-Op)"
		_fertility_val_label.add_theme_color_override("font_color", Color(0.95, 0.58, 0.45, 1.0))
	elif eff_fert <= 0.0:
		_fertility_val_label.text = "0.00 (Sterile)"
		_fertility_val_label.add_theme_color_override("font_color", Color(0.92, 0.72, 0.45, 1.0))
	else:
		_fertility_val_label.text = "%.2f (Fertile)" % eff_fert
		_fertility_val_label.add_theme_color_override("font_color", Color(0.58, 0.86, 0.65, 1.0))

	if free_style_check.button_pressed:
		_rule_hint_label.text = "Randomizer: Free Style (disguise mode — Beard can roll for anyone). Manual dropdowns are always free."
	elif PortraitCatalog.is_presenting_female(_biological_sex, _post_op_transition):
		var kind := "Post-Op Female" if _post_op_transition else "Biological Female"
		_rule_hint_label.text = "Randomizer [%s]: no Beard (00). Manual dropdowns stay unrestricted." % kind
	else:
		var kind := "Post-Op Male" if _post_op_transition else "Biological Male"
		_rule_hint_label.text = "Randomizer [%s]: Beard allowed (clean-shaven also rolls). Manual dropdowns stay unrestricted." % kind

	if recap_label:
		var sex_short := "F" if _biological_sex == "female" else "M"
		var post_short := "Yes" if _post_op_transition else "No"
		var fert_short := "0.00 (Sterile)" if eff_fert <= 0.0 else ("%.2f" % eff_fert)
		var era_short := "Modern" if _modern_era_enabled else "Pre-Mod"
		var lines: PackedStringArray = [
			"Bio-Sex: %s" % sex_short,
			"Fert: %s" % fert_short,
			"Post-Op: %s" % post_short,
			"Era: %s" % era_short,
		]
		if not _current_character_name.is_empty():
			lines.insert(0, "Name: %s" % _current_character_name)
		recap_label.text = "\n".join(lines)
	_syncing_ui = false


func _sync_ui_and_render() -> void:
	_update_biology_ui()
	_syncing_ui = true
	for key in _field_widgets.keys():
		var w: Dictionary = _field_widgets[key]
		var is_face: bool = w["is_face"]
		var val := int((_face if is_face else _appearance).get(key, 0))
		var opt_btn: OptionButton = w["option_btn"]
		var idx := opt_btn.get_item_index(val)
		if idx >= 0:
			opt_btn.select(idx)

		var swatch_btns: Array = w["swatch_btns"]
		for i in range(swatch_btns.size()):
			var sw: Button = swatch_btns[i]
			var selected := (i + 1 == val)
			sw.scale = Vector2(1.08, 1.08) if selected else Vector2.ONE
			sw.modulate = Color(1, 1, 1, 1) if selected else Color(0.86, 0.86, 0.86, 0.9)

	face_code_edit.text = PortraitCatalog.encode_face(_face)
	appearance_code_edit.text = PortraitCatalog.encode_appearance(_appearance)
	_syncing_ui = false

	main_portrait.set_portrait(_face, _appearance)
	mini_portrait.set_portrait(_face, _appearance)


func _set_status(msg: String) -> void:
	if status_label:
		status_label.text = msg
