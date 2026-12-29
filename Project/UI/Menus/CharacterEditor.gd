extends Control

const CharacterPresetStore := preload("res://UI/Components/Portrait/CharacterPresetStore.gd")
const CharacterAppearanceStore := preload("res://UI/Components/Portrait/CharacterAppearanceStore.gd")
const CapitalRangeSliderScript := preload("res://UI/Components/Portrait/CapitalRangeSlider.gd")

signal mode_state_changed(has_character: bool, godseye_enabled: bool)

## CharacterEditor.gd
## 3-column 3.5:4.5 Character Editor (usable standalone or embedded inside the Starting Menu's YOU tab):
## - Left column: Preview + Face/Appearance codes + Save/Load plain-text Appearance file
## - Middle column: Procedural FACE & APPEARANCE feature dropdowns
## - Right column: Character Metadata (Name + Biology & Era), saved/loaded as JSON
## - Supports custom portrait images (freezes procedural codes while active; X clears back to editor)
## - Supports Character / GODSEYE rule: Character OFF forces GODSEYE ON and freezes the whole editor

@onready var background_rect: ColorRect = %Background
@onready var root_margin: MarginContainer = %RootMargin
@onready var back_to_menu_btn: Button = %BackToMenuButton
@onready var mode_checks_row: HBoxContainer = %ModeChecksRow
@onready var godseye_check: CheckBox = %GodseyeCheck
@onready var character_check: CheckBox = %CharacterCheck
@onready var load_custom_btn: Button = %LoadCustomButton
@onready var clear_custom_btn: Button = %ClearCustomButton
@onready var load_metadata_btn: Button = %LoadMetadataButton
@onready var save_metadata_btn: Button = %SaveMetadataButton

@onready var left_panel: PanelContainer = %LeftPanel
@onready var features_panel: PanelContainer = %FeaturesPanel
@onready var metadata_panel: PanelContainer = %MetadataPanel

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
@onready var save_appearance_btn: Button = %SaveAppearanceButton
@onready var load_appearance_btn: Button = %LoadAppearanceButton
@onready var status_label: Label = %StatusLabel
@onready var controls_vbox: VBoxContainer = %ControlsVBox
@onready var metadata_vbox: VBoxContainer = %MetadataVBox

var _rng := RandomNumberGenerator.new()
var _face: Dictionary = {}
var _appearance: Dictionary = {}
var _locks: Dictionary = {}

# Appearance state (plain-text file)
var _custom_portrait_enabled: bool = false
var _custom_portrait_path: String = ""
var _custom_portrait_texture: Texture2D = null

# Metadata & mode state (JSON)
var _has_character: bool = true
var _godseye_enabled: bool = false
var _superman_enabled: bool = false
var _character_locked_on: bool = false
var _embedded_mode: bool = false

var _biological_sex: String = "male"
var _modern_era_enabled: bool = false
var _post_op_transition: bool = false
var _fertility_index: float = 0.85
var _non_post_op_fertility: float = 0.85
var _current_character_name: String = ""
var _age_years: int = 25
var _capital_mode: String = "random" # "random" (100..1) or "range"
var _capital_high: int = 100         # left handle (richest, 1..100)
var _capital_low: int = 1            # right handle (poorest, 1..100)

# UI bindings
var _field_widgets: Dictionary = {}
var _meta_name_edit: LineEdit
var _meta_age_spin: SpinBox
var _cap_random_btn: Button
var _cap_tier_btns: Dictionary = {}
var _cap_slider: Control
var _cap_range_label: Label
var _cap_odds_label: Label
var _cap_roll_btn: Button
var _cap_roll_result_label: Label
var _bio_sex_opt: OptionButton
var _bio_sex_lock_btn: Button
var _modern_era_check: CheckButton
var _post_op_check: CheckButton
var _fertility_slider: HSlider
var _fertility_val_label: Label
var _fertility_lock_btn: Button
var _rule_hint_label: Label
var _syncing_ui: bool = false

# Dialogs
var _custom_image_dialog: FileDialog
var _save_meta_dialog: ConfirmationDialog
var _save_meta_name_edit: LineEdit
var _save_meta_overwrite_check: CheckBox
var _load_meta_dialog: ConfirmationDialog
var _load_meta_list: ItemList
var _delete_meta_btn: Button
var _confirm_delete_meta_dialog: ConfirmationDialog
var _pending_delete_meta_path: String = ""
var _pending_delete_meta_name: String = ""

var _save_app_dialog: ConfirmationDialog
var _save_app_name_edit: LineEdit
var _save_app_overwrite_check: CheckBox
var _load_app_dialog: ConfirmationDialog
var _load_app_list: ItemList
var _delete_app_btn: Button
var _confirm_delete_app_dialog: ConfirmationDialog
var _pending_delete_app_path: String = ""
var _pending_delete_app_name: String = ""


func _ready() -> void:
	_rng.randomize()
	PortraitCatalog.ensure_loaded()
	_face = PortraitCatalog.default_face()
	_appearance = PortraitCatalog.default_appearance()

	_build_feature_controls()
	_build_metadata_controls()
	_build_dialogs()
	_apply_clear_checkbox_icons()
	_connect_signals()
	_apply_mode_ui()
	_sync_ui_and_render()


func _make_checkbox_texture(symbol: String, border_hex: String, fill_hex: String, fg_hex: String) -> ImageTexture:
	var svg := ""
	if symbol == "check":
		svg = '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 18 18">' \
			+ '<rect x="1.5" y="1.5" width="15" height="15" rx="3" fill="%s" stroke="%s" stroke-width="1.8"/>' % [fill_hex, border_hex] \
			+ '<path d="M4.5 9.2 L7.6 12.4 L13.6 5.6" fill="none" stroke="%s" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>' % fg_hex \
			+ '</svg>'
	else:
		svg = '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 18 18">' \
			+ '<rect x="1.5" y="1.5" width="15" height="15" rx="3" fill="%s" stroke="%s" stroke-width="1.8"/>' % [fill_hex, border_hex] \
			+ '<path d="M5.4 5.4 L12.6 12.6 M12.6 5.4 L5.4 12.6" fill="none" stroke="%s" stroke-width="2.0" stroke-linecap="round"/>' % fg_hex \
			+ '</svg>'
	var img := Image.new()
	img.load_svg_from_string(svg, 1.0)
	return ImageTexture.create_from_image(img)


func _apply_clear_checkbox_icons() -> void:
	var unchecked_tex := _make_checkbox_texture("x", "#6e7f98", "#131922", "#d96b6b")
	var unchecked_dis := _make_checkbox_texture("x", "#4a5568", "#10141b", "#7a4a4a")
	var checked_green := _make_checkbox_texture("check", "#5bd183", "#153224", "#8cf5ad")
	var checked_green_dis := _make_checkbox_texture("check", "#4c8f64", "#12241b", "#6db584")
	var checked_gold := _make_checkbox_texture("check", "#f5c84c", "#332812", "#ffe28a")
	var checked_gold_dis := _make_checkbox_texture("check", "#e0b545", "#2d2310", "#f7d778")

	for cb in [character_check, free_style_check]:
		if cb == null:
			continue
		cb.add_theme_icon_override("unchecked", unchecked_tex)
		cb.add_theme_icon_override("unchecked_disabled", unchecked_dis)
		cb.add_theme_icon_override("checked", checked_green)
		cb.add_theme_icon_override("checked_disabled", checked_green_dis)

	if godseye_check != null:
		godseye_check.add_theme_icon_override("unchecked", unchecked_tex)
		godseye_check.add_theme_icon_override("unchecked_disabled", unchecked_dis)
		godseye_check.add_theme_icon_override("checked", checked_gold)
		godseye_check.add_theme_icon_override("checked_disabled", checked_gold_dis)


func set_embedded_mode(embedded: bool, lock_character_on: bool = false) -> void:
	_embedded_mode = embedded
	_character_locked_on = lock_character_on
	if not is_node_ready():
		call_deferred("_apply_mode_ui")
		return
	_apply_mode_ui()


func set_mode_state(has_character: bool, godseye_enabled: bool) -> void:
	_has_character = true if _character_locked_on else has_character
	_godseye_enabled = true if not _has_character else godseye_enabled
	if is_node_ready():
		_apply_mode_ui()
		_update_freeze_state()


func get_has_character() -> bool:
	return _has_character


func get_godseye_enabled() -> bool:
	return (not _has_character) or _godseye_enabled


func _apply_mode_ui() -> void:
	if back_to_menu_btn:
		back_to_menu_btn.visible = not _embedded_mode
	if background_rect:
		background_rect.visible = not _embedded_mode
	if mode_checks_row:
		mode_checks_row.visible = _embedded_mode
	if root_margin:
		var pad := 4 if _embedded_mode else 12
		root_margin.add_theme_constant_override("margin_left", pad)
		root_margin.add_theme_constant_override("margin_top", pad)
		root_margin.add_theme_constant_override("margin_right", pad)
		root_margin.add_theme_constant_override("margin_bottom", pad)
	_syncing_ui = true
	if character_check:
		character_check.button_pressed = _has_character
		character_check.disabled = _character_locked_on
	if godseye_check:
		if not _has_character:
			_godseye_enabled = true
			godseye_check.button_pressed = true
			godseye_check.disabled = true
		else:
			godseye_check.disabled = false
			godseye_check.button_pressed = _godseye_enabled
	_syncing_ui = false
	_update_freeze_state()


func _connect_signals() -> void:
	back_to_menu_btn.pressed.connect(func():
		get_tree().change_scene_to_file("res://UI/Menus/MainMenu.tscn")
	)
	character_check.toggled.connect(_on_character_check_toggled)
	godseye_check.toggled.connect(_on_godseye_check_toggled)
	load_custom_btn.pressed.connect(func(): _custom_image_dialog.popup_centered_ratio(0.6))
	clear_custom_btn.pressed.connect(_on_clear_custom_portrait)
	load_metadata_btn.pressed.connect(_on_load_metadata_pressed)
	save_metadata_btn.pressed.connect(_on_save_metadata_pressed)

	random_all_btn.pressed.connect(_on_random_all_pressed)
	random_face_btn.pressed.connect(_on_random_face_pressed)
	random_appearance_btn.pressed.connect(_on_random_appearance_pressed)
	free_style_check.toggled.connect(func(_v): _update_biology_ui())

	save_appearance_btn.pressed.connect(_on_save_appearance_pressed)
	load_appearance_btn.pressed.connect(_on_load_appearance_pressed)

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


func _on_character_check_toggled(pressed: bool) -> void:
	if _syncing_ui:
		return
	if _character_locked_on and not pressed:
		_syncing_ui = true
		character_check.button_pressed = true
		_syncing_ui = false
		return
	_has_character = pressed
	if not _has_character:
		_godseye_enabled = true
	_apply_mode_ui()
	_set_status(
		"Character enabled." if _has_character
		else "Observer mode: Character disabled, GODSEYE forced ON (editor frozen)."
	)
	mode_state_changed.emit(_has_character, get_godseye_enabled())


func _on_godseye_check_toggled(pressed: bool) -> void:
	if _syncing_ui:
		return
	if not _has_character:
		_syncing_ui = true
		godseye_check.button_pressed = true
		_syncing_ui = false
		return
	_godseye_enabled = pressed
	_set_status("GODSEYE %s." % ("ON" if _godseye_enabled else "OFF"))
	mode_state_changed.emit(_has_character, get_godseye_enabled())


func _build_feature_controls() -> void:
	for child in controls_vbox.get_children():
		child.queue_free()
	_field_widgets.clear()

	_add_section_header(controls_vbox, "FACE  (Identity / Genetics)")
	for field in PortraitCatalog.FACE_FIELDS:
		_add_field_row(controls_vbox, field, true)

	controls_vbox.add_child(HSeparator.new())
	_add_section_header(controls_vbox, "APPEARANCE  (Style / Disguise — Unrestricted)")
	for field in PortraitCatalog.APPEARANCE_FIELDS:
		_add_field_row(controls_vbox, field, false)

	var note := Label.new()
	note.text = "Clothes / shoulders layer reserved for future update (appends to Appearance Code cleanly)."
	note.add_theme_color_override("font_color", Color(0.90, 0.86, 0.78, 1.0))
	note.add_theme_font_size_override("font_size", 11)
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	controls_vbox.add_child(note)


func _build_metadata_controls() -> void:
	for child in metadata_vbox.get_children():
		child.queue_free()

	_add_section_header(metadata_vbox, "IDENTITY")
	var name_row := HBoxContainer.new()
	name_row.add_theme_constant_override("separation", 6)
	metadata_vbox.add_child(name_row)

	var name_lbl := Label.new()
	name_lbl.text = "Name"
	name_lbl.custom_minimum_size = Vector2(60, 0)
	name_row.add_child(name_lbl)

	_meta_name_edit = LineEdit.new()
	_meta_name_edit.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_meta_name_edit.placeholder_text = "Player character name..."
	_meta_name_edit.text_changed.connect(func(new_text: String):
		if _syncing_ui:
			return
		_current_character_name = new_text.strip_edges()
		_update_biology_ui()
	)
	name_row.add_child(_meta_name_edit)

	# Age (integer years)
	var age_row := HBoxContainer.new()
	age_row.add_theme_constant_override("separation", 6)
	metadata_vbox.add_child(age_row)

	var age_lbl := Label.new()
	age_lbl.text = "Age"
	age_lbl.custom_minimum_size = Vector2(60, 0)
	age_row.add_child(age_lbl)

	_meta_age_spin = SpinBox.new()
	_meta_age_spin.min_value = 0
	_meta_age_spin.max_value = 150
	_meta_age_spin.step = 1
	_meta_age_spin.value = _age_years
	_meta_age_spin.suffix = " yrs"
	_meta_age_spin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_meta_age_spin.value_changed.connect(func(v: float):
		if _syncing_ui:
			return
		_age_years = clampi(int(round(v)), 0, 150)
		_update_biology_ui()
	)
	age_row.add_child(_meta_age_spin)

	metadata_vbox.add_child(HSeparator.new())
	_add_section_header(metadata_vbox, "STARTING CAPITAL  (Scale-Free · 100→1)")

	_cap_random_btn = Button.new()
	_cap_random_btn.text = "Fully Random  (Real Population Odds)"
	_cap_random_btn.toggle_mode = true
	_cap_random_btn.button_pressed = true
	_cap_random_btn.custom_minimum_size = Vector2(0, 30)
	_cap_random_btn.tooltip_text = "Selects full 100–1 range and all 4 tiers. Rolling samples by real population weights."
	_cap_random_btn.toggled.connect(func(pressed: bool):
		if _syncing_ui:
			return
		if pressed:
			_capital_mode = "random"
			_capital_high = 100
			_capital_low = 1
		else:
			_capital_mode = "range"
		_update_capital_ui()
	)
	metadata_vbox.add_child(_cap_random_btn)

	var tier_row := HBoxContainer.new()
	tier_row.add_theme_constant_override("separation", 4)
	metadata_vbox.add_child(tier_row)

	_cap_tier_btns.clear()
	for td in CapitalRangeSliderScript.TIER_DEFS:
		var tid: String = str(td["id"])
		var btn := Button.new()
		btn.text = str(td["label"])
		btn.toggle_mode = true
		btn.button_pressed = true
		btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		btn.custom_minimum_size = Vector2(0, 26)
		btn.add_theme_font_size_override("font_size", 11)
		btn.tooltip_text = "%s (%d–%d)" % [str(td["label"]), int(td["max"]), int(td["min"])]
		var col: Color = td["color"]
		var sb_on := StyleBoxFlat.new()
		sb_on.bg_color = Color(col.r * 0.45, col.g * 0.45, col.b * 0.45, 0.95)
		sb_on.border_width_left = 1
		sb_on.border_width_top = 1
		sb_on.border_width_right = 1
		sb_on.border_width_bottom = 1
		sb_on.border_color = col
		sb_on.corner_radius_top_left = 4
		sb_on.corner_radius_top_right = 4
		sb_on.corner_radius_bottom_right = 4
		sb_on.corner_radius_bottom_left = 4
		btn.add_theme_stylebox_override("pressed", sb_on)
		btn.toggled.connect(func(_p: bool):
			if _syncing_ui:
				return
			_on_capital_tier_toggled(tid)
		)
		tier_row.add_child(btn)
		_cap_tier_btns[tid] = btn

	_cap_slider = CapitalRangeSliderScript.new()
	_cap_slider.set_range(_capital_high, _capital_low, false)
	_cap_slider.range_changed.connect(func(new_h: int, new_l: int):
		if _syncing_ui:
			return
		_capital_high = new_h
		_capital_low = new_l
		_capital_mode = "random" if (_capital_high == 100 and _capital_low == 1) else "range"
		_update_capital_ui()
	)
	metadata_vbox.add_child(_cap_slider)

	_cap_range_label = Label.new()
	_cap_range_label.add_theme_color_override("font_color", Color(0.98, 0.95, 0.88, 1.0))
	_cap_range_label.add_theme_font_size_override("font_size", 11)
	metadata_vbox.add_child(_cap_range_label)

	_cap_odds_label = Label.new()
	_cap_odds_label.add_theme_color_override("font_color", Color(0.92, 0.88, 0.80, 1.0))
	_cap_odds_label.add_theme_font_size_override("font_size", 10)
	_cap_odds_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	metadata_vbox.add_child(_cap_odds_label)

	var roll_row := HBoxContainer.new()
	roll_row.add_theme_constant_override("separation", 6)
	metadata_vbox.add_child(roll_row)

	_cap_roll_btn = Button.new()
	_cap_roll_btn.text = "Test Roll"
	_cap_roll_btn.custom_minimum_size = Vector2(84, 24)
	_cap_roll_btn.pressed.connect(func():
		var lv: int = CapitalRangeSliderScript.sample_weighted_level(_rng, _capital_high, _capital_low)
		var usd: float = CapitalRangeSliderScript.level_to_usd_2025(lv)
		var tname: String = CapitalRangeSliderScript.tier_name_for_level(lv)
		_cap_roll_result_label.text = "Rolled: %d (%s ≈ %s)" % [lv, tname, CapitalRangeSliderScript.format_short_usd(usd)]
	)
	roll_row.add_child(_cap_roll_btn)

	_cap_roll_result_label = Label.new()
	_cap_roll_result_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_cap_roll_result_label.text = "No negative wealth (>= 0)."
	_cap_roll_result_label.add_theme_color_override("font_color", Color(0.92, 0.88, 0.80, 1.0))
	_cap_roll_result_label.add_theme_font_size_override("font_size", 10)
	_cap_roll_result_label.clip_text = true
	_cap_roll_result_label.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	roll_row.add_child(_cap_roll_result_label)

	_update_capital_ui()

	metadata_vbox.add_child(HSeparator.new())
	_add_section_header(metadata_vbox, "BIOLOGY & ERA  (Reproduction & Transition State)")

	# Biological Sex row
	var sex_row := HBoxContainer.new()
	sex_row.add_theme_constant_override("separation", 6)
	metadata_vbox.add_child(sex_row)

	var sex_lbl := Label.new()
	sex_lbl.text = "Bio Sex"
	sex_lbl.custom_minimum_size = Vector2(68, 0)
	sex_row.add_child(sex_lbl)

	_bio_sex_lock_btn = _make_lock_button("bio_sex")
	sex_row.add_child(_bio_sex_lock_btn)

	_bio_sex_opt = OptionButton.new()
	_bio_sex_opt.custom_minimum_size = Vector2(130, 28)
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

	# Modern Era + Post-Op Transition rows (compact wrap for 390px column)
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
	metadata_vbox.add_child(_modern_era_check)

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
	metadata_vbox.add_child(_post_op_check)

	# Fertility Index row
	var fert_row := HBoxContainer.new()
	fert_row.add_theme_constant_override("separation", 6)
	metadata_vbox.add_child(fert_row)

	var fert_lbl := Label.new()
	fert_lbl.text = "Fertility"
	fert_lbl.custom_minimum_size = Vector2(68, 0)
	fert_row.add_child(fert_lbl)

	_fertility_lock_btn = _make_lock_button("fertility")
	fert_row.add_child(_fertility_lock_btn)

	_fertility_slider = HSlider.new()
	_fertility_slider.min_value = 0.0
	_fertility_slider.max_value = 1.0
	_fertility_slider.step = 0.01
	_fertility_slider.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_fertility_slider.custom_minimum_size = Vector2(96, 24)
	_fertility_slider.value_changed.connect(func(val: float):
		if _syncing_ui or _post_op_transition:
			return
		_fertility_index = snappedf(val, 0.01)
		_non_post_op_fertility = _fertility_index
		_update_biology_ui()
	)
	fert_row.add_child(_fertility_slider)

	_fertility_val_label = Label.new()
	_fertility_val_label.custom_minimum_size = Vector2(118, 0)
	_fertility_val_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	fert_row.add_child(_fertility_val_label)

	_rule_hint_label = Label.new()
	_rule_hint_label.add_theme_color_override("font_color", Color(0.92, 0.88, 0.80, 1.0))
	_rule_hint_label.add_theme_font_size_override("font_size", 11)
	_rule_hint_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	metadata_vbox.add_child(_rule_hint_label)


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
	# Custom portrait image picker
	_custom_image_dialog = FileDialog.new()
	_custom_image_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	_custom_image_dialog.access = FileDialog.ACCESS_FILESYSTEM
	_custom_image_dialog.title = "Select Custom Portrait Image"
	_custom_image_dialog.filters = PackedStringArray(["*.png, *.jpg, *.jpeg, *.webp, *.bmp ; Image Files"])
	_custom_image_dialog.file_selected.connect(_on_custom_image_selected)
	add_child(_custom_image_dialog)

	# Save Metadata (JSON) dialog
	_save_meta_dialog = ConfirmationDialog.new()
	_save_meta_dialog.title = "Save Character Metadata (JSON)"
	_save_meta_dialog.ok_button_text = "Save"
	var sv := VBoxContainer.new()
	sv.custom_minimum_size = Vector2(360, 0)
	sv.add_theme_constant_override("separation", 8)
	var slbl := Label.new()
	slbl.text = "Character Name:"
	sv.add_child(slbl)
	_save_meta_name_edit = LineEdit.new()
	_save_meta_name_edit.placeholder_text = "e.g. Kira Vance"
	sv.add_child(_save_meta_name_edit)
	_save_meta_overwrite_check = CheckBox.new()
	_save_meta_overwrite_check.text = "Replace existing file if same name"
	sv.add_child(_save_meta_overwrite_check)
	_save_meta_dialog.add_child(sv)
	_save_meta_dialog.confirmed.connect(_on_save_metadata_confirmed)
	_save_meta_name_edit.text_submitted.connect(func(_t):
		_save_meta_dialog.hide()
		_on_save_metadata_confirmed()
	)
	add_child(_save_meta_dialog)

	# Load Metadata (JSON) dialog
	_load_meta_dialog = ConfirmationDialog.new()
	_load_meta_dialog.title = "Load Character Metadata (JSON)"
	_load_meta_dialog.ok_button_text = "Load Selected"
	var lv := VBoxContainer.new()
	lv.custom_minimum_size = Vector2(500, 280)
	lv.add_theme_constant_override("separation", 8)
	_load_meta_list = ItemList.new()
	_load_meta_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_load_meta_list.item_activated.connect(func(_idx):
		_load_meta_dialog.hide()
		_on_load_metadata_confirmed()
	)
	lv.add_child(_load_meta_list)
	_delete_meta_btn = Button.new()
	_delete_meta_btn.text = "Delete Selected"
	_delete_meta_btn.pressed.connect(_on_delete_metadata_pressed)
	lv.add_child(_delete_meta_btn)
	_load_meta_dialog.add_child(lv)
	_load_meta_dialog.confirmed.connect(_on_load_metadata_confirmed)
	add_child(_load_meta_dialog)

	# Confirm delete Metadata (JSON) dialog
	_confirm_delete_meta_dialog = ConfirmationDialog.new()
	_confirm_delete_meta_dialog.title = "Confirm Delete"
	_confirm_delete_meta_dialog.ok_button_text = "Delete"
	_confirm_delete_meta_dialog.cancel_button_text = "Cancel"
	_confirm_delete_meta_dialog.dialog_text = "Are you sure you want to delete this character?"
	_confirm_delete_meta_dialog.confirmed.connect(_on_delete_metadata_confirmed)
	add_child(_confirm_delete_meta_dialog)

	# Save Appearance (plain text) dialog
	_save_app_dialog = ConfirmationDialog.new()
	_save_app_dialog.title = "Save Appearance File (.txt)"
	_save_app_dialog.ok_button_text = "Save"
	var av := VBoxContainer.new()
	av.custom_minimum_size = Vector2(360, 0)
	av.add_theme_constant_override("separation", 8)
	var albl := Label.new()
	albl.text = "Appearance File Name:"
	av.add_child(albl)
	_save_app_name_edit = LineEdit.new()
	_save_app_name_edit.placeholder_text = "e.g. default_look"
	av.add_child(_save_app_name_edit)
	_save_app_overwrite_check = CheckBox.new()
	_save_app_overwrite_check.text = "Replace existing file if same name"
	av.add_child(_save_app_overwrite_check)
	_save_app_dialog.add_child(av)
	_save_app_dialog.confirmed.connect(_on_save_appearance_confirmed)
	_save_app_name_edit.text_submitted.connect(func(_t):
		_save_app_dialog.hide()
		_on_save_appearance_confirmed()
	)
	add_child(_save_app_dialog)

	# Load Appearance (plain text) dialog
	_load_app_dialog = ConfirmationDialog.new()
	_load_app_dialog.title = "Load Appearance File (.txt)"
	_load_app_dialog.ok_button_text = "Load Selected"
	var alv := VBoxContainer.new()
	alv.custom_minimum_size = Vector2(500, 260)
	alv.add_theme_constant_override("separation", 8)
	_load_app_list = ItemList.new()
	_load_app_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_load_app_list.item_activated.connect(func(_idx):
		_load_app_dialog.hide()
		_on_load_appearance_confirmed()
	)
	alv.add_child(_load_app_list)
	_delete_app_btn = Button.new()
	_delete_app_btn.text = "Delete Selected"
	_delete_app_btn.pressed.connect(_on_delete_appearance_pressed)
	alv.add_child(_delete_app_btn)
	_load_app_dialog.add_child(alv)
	_load_app_dialog.confirmed.connect(_on_load_appearance_confirmed)
	add_child(_load_app_dialog)

	# Confirm delete Appearance (.txt) dialog
	_confirm_delete_app_dialog = ConfirmationDialog.new()
	_confirm_delete_app_dialog.title = "Confirm Delete"
	_confirm_delete_app_dialog.ok_button_text = "Delete"
	_confirm_delete_app_dialog.cancel_button_text = "Cancel"
	_confirm_delete_app_dialog.dialog_text = "Are you sure you want to delete this appearance file?"
	_confirm_delete_app_dialog.confirmed.connect(_on_delete_appearance_confirmed)
	add_child(_confirm_delete_app_dialog)


func _add_section_header(parent: VBoxContainer, title: String) -> void:
	var lbl := Label.new()
	lbl.text = title
	lbl.add_theme_font_size_override("font_size", 13)
	lbl.add_theme_color_override("font_color", Color(0.98, 0.95, 0.88, 1.0))
	parent.add_child(lbl)


func _make_lock_button(lock_key: String) -> Button:
	var lock_btn := Button.new()
	lock_btn.text = "Lock"
	lock_btn.toggle_mode = true
	lock_btn.custom_minimum_size = Vector2(46, 26)
	lock_btn.tooltip_text = "Keep this trait unchanged when randomizing"
	lock_btn.toggled.connect(func(pressed: bool):
		_locks[lock_key] = pressed
		lock_btn.text = "Locked" if pressed else "Lock"
	)
	return lock_btn


func _add_field_row(parent: VBoxContainer, field: Dictionary, is_face: bool) -> void:
	var key: String = field["key"]
	var min_v: int = int(field["min"])
	var max_v: int = maxi(min_v, PortraitCatalog.get_field_max(field))

	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 3)
	parent.add_child(box)

	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 5)
	box.add_child(row)

	var lbl := Label.new()
	lbl.text = str(field["label"])
	lbl.custom_minimum_size = Vector2(72, 0)
	lbl.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	row.add_child(lbl)

	var lock_btn := _make_lock_button(key)
	row.add_child(lock_btn)

	var prev_btn := Button.new()
	prev_btn.text = "<"
	prev_btn.custom_minimum_size = Vector2(26, 26)
	prev_btn.pressed.connect(func(): _step_field(key, is_face, min_v, max_v, -1))
	row.add_child(prev_btn)

	var opt_btn := OptionButton.new()
	opt_btn.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	opt_btn.custom_minimum_size = Vector2(120, 26)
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
	next_btn.custom_minimum_size = Vector2(26, 26)
	next_btn.pressed.connect(func(): _step_field(key, is_face, min_v, max_v, 1))
	row.add_child(next_btn)

	var swatch_btns: Array[Button] = []
	if field.has("palette"):
		var swatch_row := HBoxContainer.new()
		swatch_row.add_theme_constant_override("separation", 4)
		var spacer := Control.new()
		spacer.custom_minimum_size = Vector2(124, 0)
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
		"prev_btn": prev_btn,
		"next_btn": next_btn,
		"swatch_btns": swatch_btns,
	}


func _make_swatch_button(hex: String, tooltip: String) -> Button:
	var btn := Button.new()
	btn.custom_minimum_size = Vector2(20, 17)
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


# -----------------------------------------------------------------------------
# CUSTOM PORTRAIT IMAGE
# -----------------------------------------------------------------------------

func _on_custom_image_selected(path: String) -> void:
	var res := CharacterAppearanceStore.load_custom_image(path)
	if not res.get("ok", false):
		_custom_portrait_enabled = false
		_custom_portrait_path = ""
		_custom_portrait_texture = null
		_update_freeze_state()
		_set_status("Custom image failed: " + str(res.get("error", "invalid image")))
		return

	_custom_portrait_enabled = true
	_custom_portrait_path = str(res["path"])
	_custom_portrait_texture = res["texture"]
	_sync_ui_and_render()
	_set_status("Loaded custom portrait: %s (codes frozen)" % _custom_portrait_path.get_file())


func _on_clear_custom_portrait() -> void:
	_custom_portrait_enabled = false
	_custom_portrait_path = ""
	_custom_portrait_texture = null
	_sync_ui_and_render()
	_set_status("Cleared custom portrait — procedural editor re-enabled.")


func is_custom_portrait_active() -> bool:
	return _custom_portrait_enabled and _custom_portrait_texture != null


func _apply_custom_or_fallback(use_custom: bool, path: String) -> String:
	if not use_custom:
		_custom_portrait_enabled = false
		_custom_portrait_path = ""
		_custom_portrait_texture = null
		return ""
	var res := CharacterAppearanceStore.load_custom_image(path)
	if res.get("ok", false):
		_custom_portrait_enabled = true
		_custom_portrait_path = str(res["path"])
		_custom_portrait_texture = res["texture"]
		return ""
	_custom_portrait_enabled = false
	_custom_portrait_path = path
	_custom_portrait_texture = null
	return str(res.get("error", "Custom image missing; fell back to codes."))


func _update_freeze_state() -> void:
	if not is_node_ready():
		return
	var char_frozen := not _has_character
	var custom_active := is_custom_portrait_active()
	var codes_frozen := char_frozen or custom_active

	var dim_all := Color(0.55, 0.55, 0.55, 0.65)
	var normal_col := Color(1, 1, 1, 1)

	left_panel.modulate = dim_all if char_frozen else normal_col
	features_panel.modulate = dim_all if codes_frozen else normal_col
	metadata_panel.modulate = dim_all if char_frozen else normal_col

	load_custom_btn.disabled = char_frozen
	load_custom_btn.text = ("Custom: %s" % _custom_portrait_path.get_file()) if custom_active else "Load Custom:"
	clear_custom_btn.visible = custom_active
	clear_custom_btn.disabled = char_frozen
	load_metadata_btn.disabled = char_frozen
	save_metadata_btn.disabled = char_frozen

	# Procedural portrait controls (frozen when Character OFF OR valid Custom image active)
	face_code_edit.editable = not codes_frozen
	apply_face_btn.disabled = codes_frozen
	copy_face_btn.disabled = char_frozen
	appearance_code_edit.editable = not codes_frozen
	apply_appearance_btn.disabled = codes_frozen
	copy_appearance_btn.disabled = char_frozen
	free_style_check.disabled = codes_frozen
	random_all_btn.disabled = codes_frozen
	random_face_btn.disabled = codes_frozen
	random_appearance_btn.disabled = codes_frozen
	save_appearance_btn.disabled = char_frozen
	load_appearance_btn.disabled = char_frozen

	for key in _field_widgets.keys():
		var w: Dictionary = _field_widgets[key]
		(w["option_btn"] as OptionButton).disabled = codes_frozen
		(w["lock_btn"] as Button).disabled = codes_frozen
		(w["prev_btn"] as Button).disabled = codes_frozen
		(w["next_btn"] as Button).disabled = codes_frozen
		for sw in w["swatch_btns"]:
			(sw as Button).disabled = codes_frozen

	# Metadata controls (frozen only when Character OFF)
	if _meta_name_edit:
		_meta_name_edit.editable = not char_frozen
	if _meta_age_spin:
		_meta_age_spin.editable = not char_frozen
	if _cap_random_btn:
		_cap_random_btn.disabled = char_frozen
	for tid in _cap_tier_btns.keys():
		(_cap_tier_btns[tid] as Button).disabled = char_frozen
	if _cap_slider:
		_cap_slider.set_editable(not char_frozen)
	if _cap_roll_btn:
		_cap_roll_btn.disabled = char_frozen
	if _bio_sex_opt:
		_bio_sex_opt.disabled = char_frozen
	if _bio_sex_lock_btn:
		_bio_sex_lock_btn.disabled = char_frozen
	if _modern_era_check:
		_modern_era_check.disabled = char_frozen
	if _post_op_check:
		_post_op_check.disabled = char_frozen or (not _modern_era_enabled)
	if _fertility_slider:
		_fertility_slider.editable = (not char_frozen) and (not _post_op_transition)
	if _fertility_lock_btn:
		_fertility_lock_btn.disabled = char_frozen


# -----------------------------------------------------------------------------
# RANDOMIZERS & CODE APPLY
# -----------------------------------------------------------------------------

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


# -----------------------------------------------------------------------------
# APPEARANCE SAVE / LOAD (PLAIN TEXT .txt)
# -----------------------------------------------------------------------------

func get_appearance_data() -> Dictionary:
	return {
		"custom_portrait": is_custom_portrait_active(),
		"custom_portrait_path": _custom_portrait_path if is_custom_portrait_active() else "",
		"face_code": PortraitCatalog.encode_face(_face),
		"appearance_code": PortraitCatalog.encode_appearance(_appearance),
	}


func _on_save_appearance_pressed() -> void:
	_save_app_name_edit.text = (
		_current_character_name if not _current_character_name.is_empty()
		else "look_%s" % PortraitCatalog.encode_face(_face).substr(0, 6)
	)
	_save_app_overwrite_check.button_pressed = false
	_save_app_dialog.popup_centered()
	_save_app_name_edit.grab_focus()
	_save_app_name_edit.select_all()


func _on_save_appearance_confirmed() -> void:
	var res := CharacterAppearanceStore.save_appearance(
		_save_app_name_edit.text.strip_edges(),
		get_appearance_data(),
		_save_app_overwrite_check.button_pressed
	)
	if res.get("ok", false):
		_set_status("Saved appearance '%s.txt'." % str(res["name"]))
	else:
		_set_status("Appearance save failed: " + str(res.get("error", "unknown error")))


func _on_load_appearance_pressed() -> void:
	_refresh_appearance_list()
	_load_app_dialog.popup_centered()


func _refresh_appearance_list() -> void:
	_load_app_list.clear()
	for entry in CharacterAppearanceStore.list_appearances():
		var custom_tag := "Custom: %s" % str(entry.get("custom_portrait_path", "")).get_file() if bool(entry.get("custom_portrait", false)) else ("F:%s A:%s" % [str(entry.get("face_code", "")), str(entry.get("appearance_code", ""))])
		_load_app_list.add_item("%s  [%s]" % [str(entry.get("name", "Unnamed")), custom_tag])
		_load_app_list.set_item_metadata(_load_app_list.item_count - 1, entry)


func _on_load_appearance_confirmed() -> void:
	var sel := _load_app_list.get_selected_items()
	if sel.is_empty():
		return
	var data: Variant = _load_app_list.get_item_metadata(sel[0])
	if not (data is Dictionary):
		return
	var warn := _apply_appearance_dict(data)
	_sync_ui_and_render()
	if warn.is_empty():
		_set_status("Loaded appearance '%s'." % str(data.get("name", "")))
	else:
		_set_status("Loaded appearance (fallback): " + warn)


func _on_delete_appearance_pressed() -> void:
	var sel := _load_app_list.get_selected_items()
	if sel.is_empty():
		return
	var data: Variant = _load_app_list.get_item_metadata(sel[0])
	if not (data is Dictionary):
		return
	_pending_delete_app_path = str(data.get("_file_path", ""))
	_pending_delete_app_name = str(data.get("name", "appearance"))
	if _pending_delete_app_path.is_empty():
		return
	_confirm_delete_app_dialog.dialog_text = "Are you sure you want to delete '%s.txt'?\nThis cannot be undone." % _pending_delete_app_name
	_confirm_delete_app_dialog.popup_centered()


func _on_delete_appearance_confirmed() -> void:
	if _pending_delete_app_path.is_empty():
		return
	if CharacterAppearanceStore.delete_appearance(_pending_delete_app_path) == OK:
		_refresh_appearance_list()
		_set_status("Deleted appearance '%s.txt'." % _pending_delete_app_name)
	_pending_delete_app_path = ""
	_pending_delete_app_name = ""


func _apply_appearance_dict(data: Dictionary) -> String:
	var f_code := str(data.get("face_code", ""))
	var a_code := str(data.get("appearance_code", ""))
	if not f_code.is_empty():
		_face = PortraitCatalog.decode_face(f_code, _face)
	if not a_code.is_empty():
		_appearance = PortraitCatalog.decode_appearance(a_code, _appearance)
	var use_custom := bool(data.get("custom_portrait", false))
	var c_path := str(data.get("custom_portrait_path", ""))
	return _apply_custom_or_fallback(use_custom, c_path)


# -----------------------------------------------------------------------------
# METADATA SAVE / LOAD (JSON)
# -----------------------------------------------------------------------------

func get_character_metadata() -> Dictionary:
	var app := get_appearance_data()
	return {
		"name": _current_character_name if not _current_character_name.is_empty() else "Unnamed",
		"age_years": _age_years,
		"capital_mode": _capital_mode,
		"capital_min": _capital_low,
		"capital_max": _capital_high,
		"biological_sex": _biological_sex,
		"modern_era_enabled": _modern_era_enabled,
		"post_op_transition": _post_op_transition,
		"fertility_index": get_effective_fertility(),
		"has_character": _has_character,
		"godseye_enabled": get_godseye_enabled(),
		"superman_enabled": _superman_enabled if _has_character else false,
		"face_code": app["face_code"],
		"appearance_code": app["appearance_code"],
		"appearance": app,
	}


func _on_capital_tier_toggled(toggled_id: String) -> void:
	var new_h := -1
	var new_l := 101
	var active_count := 0
	for td in CapitalRangeSliderScript.TIER_DEFS:
		var tid: String = str(td["id"])
		var btn: Button = _cap_tier_btns.get(tid)
		if btn != null and btn.button_pressed:
			active_count += 1
			new_h = maxi(new_h, int(td["max"]))
			new_l = mini(new_l, int(td["min"]))
	if active_count == 0:
		# Never allow an empty range — re-enable the clicked tier alone
		for td in CapitalRangeSliderScript.TIER_DEFS:
			if str(td["id"]) == toggled_id:
				new_h = int(td["max"])
				new_l = int(td["min"])
				break
	_capital_high = clampi(new_h, 1, 100)
	_capital_low = clampi(new_l, 1, _capital_high)
	_capital_mode = "random" if (_capital_high == 100 and _capital_low == 1) else "range"
	_update_capital_ui()


func _update_capital_ui() -> void:
	var prev_sync := _syncing_ui
	_syncing_ui = true
	var is_full := (_capital_high == 100 and _capital_low == 1)
	if is_full:
		_capital_mode = "random"
	if _cap_random_btn:
		_cap_random_btn.button_pressed = is_full
	if _cap_slider:
		_cap_slider.set_range(_capital_high, _capital_low, false)
	for td in CapitalRangeSliderScript.TIER_DEFS:
		var tid: String = str(td["id"])
		var btn: Button = _cap_tier_btns.get(tid)
		if btn == null:
			continue
		var overlaps := (_capital_high >= int(td["min"])) and (_capital_low <= int(td["max"]))
		btn.button_pressed = overlaps
	if _cap_range_label:
		var hi_usd: String = CapitalRangeSliderScript.format_short_usd(CapitalRangeSliderScript.level_to_usd_2025(_capital_high))
		var lo_usd: String = CapitalRangeSliderScript.format_short_usd(CapitalRangeSliderScript.level_to_usd_2025(_capital_low))
		_cap_range_label.text = "Range: %d – %d  (2025 est. %s – %s)" % [_capital_high, _capital_low, hi_usd, lo_usd]
	if _cap_odds_label:
		var odds: Dictionary = CapitalRangeSliderScript.tier_odds_in_range(_capital_high, _capital_low)
		_cap_odds_label.text = "Odds: Bill %s · Mill %s · Mid %s · Poor %s" % [
			CapitalRangeSliderScript.format_prob(float(odds.get("billionaire", 0.0))),
			CapitalRangeSliderScript.format_prob(float(odds.get("millionaire", 0.0))),
			CapitalRangeSliderScript.format_prob(float(odds.get("middle", 0.0))),
			CapitalRangeSliderScript.format_prob(float(odds.get("poor", 0.0))),
		]
	_update_recap_only()
	_syncing_ui = prev_sync


func _on_save_metadata_pressed() -> void:
	if _current_character_name.is_empty():
		_save_meta_name_edit.text = "Char_%s" % PortraitCatalog.encode_face(_face).substr(0, 6)
	else:
		_save_meta_name_edit.text = _current_character_name
	_save_meta_overwrite_check.button_pressed = false
	_save_meta_dialog.popup_centered()
	_save_meta_name_edit.grab_focus()
	_save_meta_name_edit.select_all()


func _on_save_metadata_confirmed() -> void:
	var meta := get_character_metadata()
	meta["name"] = _save_meta_name_edit.text.strip_edges()
	var res := CharacterPresetStore.save_preset(meta, _save_meta_overwrite_check.button_pressed)
	if res.get("ok", false):
		_current_character_name = str(res["name"])
		_sync_ui_and_render()
		_set_status("Saved metadata '%s' to user://characters/." % _current_character_name)
	else:
		_set_status("Metadata save failed: " + str(res.get("error", "unknown error")))


func _on_load_metadata_pressed() -> void:
	_refresh_load_list()
	_load_meta_dialog.popup_centered()


func _refresh_load_list() -> void:
	_load_meta_list.clear()
	var presets := CharacterPresetStore.list_presets()
	for p in presets:
		var pname := str(p.get("name", "Unnamed"))
		var sex := str(p.get("biological_sex", "male")).capitalize()
		var post_op := bool(p.get("post_op_transition", false))
		var fert := 0.0 if post_op else float(p.get("fertility_index", 0.85))
		var post_tag := " | Post-Op" if post_op else ""
		var fert_tag := "Sterile" if fert <= 0.0 else ("Fert %.2f" % fert)
		var f_code := str(p.get("face_code", ""))
		var a_code := str(p.get("appearance_code", ""))
		if p.has("appearance") and p["appearance"] is Dictionary:
			var app: Dictionary = p["appearance"]
			if bool(app.get("custom_portrait", false)):
				_load_meta_list.add_item("%s  [%s%s | %s | Custom]" % [pname, sex, post_tag, fert_tag])
				_load_meta_list.set_item_metadata(_load_meta_list.item_count - 1, p)
				continue
			f_code = str(app.get("face_code", f_code))
			a_code = str(app.get("appearance_code", a_code))
		_load_meta_list.add_item("%s  [%s%s | %s | F:%s A:%s]" % [pname, sex, post_tag, fert_tag, f_code, a_code])
		_load_meta_list.set_item_metadata(_load_meta_list.item_count - 1, p)


func _on_load_metadata_confirmed() -> void:
	var sel := _load_meta_list.get_selected_items()
	if sel.is_empty():
		return
	var p: Variant = _load_meta_list.get_item_metadata(sel[0])
	if not (p is Dictionary):
		return
	var warn := apply_preset_dict(p)
	if warn.is_empty():
		_set_status("Loaded character '%s'." % _current_character_name)
	else:
		_set_status("Loaded '%s' (portrait fallback: %s)" % [_current_character_name, warn])


func _on_delete_metadata_pressed() -> void:
	var sel := _load_meta_list.get_selected_items()
	if sel.is_empty():
		return
	var p: Variant = _load_meta_list.get_item_metadata(sel[0])
	if not (p is Dictionary):
		return
	_pending_delete_meta_path = str(p.get("_file_path", ""))
	_pending_delete_meta_name = str(p.get("name", "Unnamed"))
	if _pending_delete_meta_path.is_empty():
		return
	_confirm_delete_meta_dialog.dialog_text = "Are you sure you want to delete '%s'?\nThis cannot be undone." % _pending_delete_meta_name
	_confirm_delete_meta_dialog.popup_centered()


func _on_delete_metadata_confirmed() -> void:
	if _pending_delete_meta_path.is_empty():
		return
	if CharacterPresetStore.delete_preset(_pending_delete_meta_path) == OK:
		_refresh_load_list()
		_set_status("Deleted saved character '%s'." % _pending_delete_meta_name)
	_pending_delete_meta_path = ""
	_pending_delete_meta_name = ""


func apply_preset_dict(p: Dictionary) -> String:
	_current_character_name = str(p.get("name", ""))
	_age_years = clampi(int(p.get("age_years", 25)), 0, 150)
	var c_max := clampi(int(p.get("capital_max", 100)), 1, 100)
	var c_min := clampi(int(p.get("capital_min", 1)), 1, 100)
	_capital_high = maxi(c_max, c_min)
	_capital_low = mini(c_max, c_min)
	_capital_mode = "random" if (_capital_high == 100 and _capital_low == 1) else str(p.get("capital_mode", "range"))
	var sex_raw := str(p.get("biological_sex", "male")).to_lower()
	_biological_sex = "female" if sex_raw == "female" else "male"
	_post_op_transition = bool(p.get("post_op_transition", false))
	_modern_era_enabled = bool(p.get("modern_era_enabled", p.get("modern_era", _post_op_transition)))
	if _post_op_transition:
		_modern_era_enabled = true
		_fertility_index = 0.0
	else:
		_fertility_index = clampf(float(p.get("fertility_index", 0.85)), 0.0, 1.0)
		_non_post_op_fertility = _fertility_index
	if p.has("superman_enabled"):
		_superman_enabled = bool(p.get("superman_enabled", false))

	var warn := ""
	if p.has("appearance") and p["appearance"] is Dictionary:
		warn = _apply_appearance_dict(p["appearance"])
	else:
		_face = PortraitCatalog.decode_face(str(p.get("face_code", "")), _face)
		_appearance = PortraitCatalog.decode_appearance(str(p.get("appearance_code", "")), _appearance)
		_custom_portrait_enabled = false
		_custom_portrait_path = ""
		_custom_portrait_texture = null

	_sync_ui_and_render()
	return warn


func _apply_sex_presentation_cues() -> void:
	if free_style_check != null and free_style_check.button_pressed:
		return
	if PortraitCatalog.is_presenting_female(_biological_sex, _post_op_transition) and not _locks.get("beard", false):
		_appearance["beard"] = 0


func get_effective_fertility() -> float:
	return 0.0 if _post_op_transition else _fertility_index


func _update_biology_ui() -> void:
	_syncing_ui = true
	if _meta_name_edit and _meta_name_edit.text != _current_character_name:
		_meta_name_edit.text = _current_character_name
	if _meta_age_spin:
		_meta_age_spin.value = _age_years
	_update_capital_ui()
	_bio_sex_opt.select(1 if _biological_sex == "female" else 0)
	_modern_era_check.button_pressed = _modern_era_enabled
	_post_op_check.disabled = (not _has_character) or (not _modern_era_enabled)
	_post_op_check.button_pressed = _post_op_transition

	var eff_fert := get_effective_fertility()
	_fertility_slider.editable = _has_character and (not _post_op_transition)
	_fertility_slider.value = eff_fert
	if _post_op_transition:
		_fertility_val_label.text = "0.00 (Sterile)"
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

	_update_recap_only()
	_syncing_ui = false


func _update_recap_only() -> void:
	if not recap_label:
		return
	var eff_fert := get_effective_fertility()
	var sex_short := "F" if _biological_sex == "female" else "M"
	var post_short := "Yes" if _post_op_transition else "No"
	var fert_short := "0.00" if eff_fert <= 0.0 else ("%.2f" % eff_fert)
	var era_short := "Modern" if _modern_era_enabled else "Pre-Mod"
	var cap_line := "Cap: Random (100–1)" if (_capital_high == 100 and _capital_low == 1) else ("Cap: %d–%d" % [_capital_high, _capital_low])
	var lines: PackedStringArray = [
		"Age: %d" % _age_years,
		cap_line,
		"Bio-Sex: %s" % sex_short,
		"Fert: %s" % fert_short,
		"Post-Op: %s" % post_short,
		"Era: %s" % era_short,
	]
	if not _current_character_name.is_empty():
		lines.insert(0, _current_character_name)
	recap_label.text = "\n".join(lines)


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

	_update_freeze_state()

	if is_custom_portrait_active():
		main_portrait.set_custom_texture(_custom_portrait_texture)
		mini_portrait.set_custom_texture(_custom_portrait_texture)
	else:
		main_portrait.set_portrait(_face, _appearance)
		mini_portrait.set_portrait(_face, _appearance)


func _set_status(msg: String) -> void:
	if status_label:
		status_label.text = msg
