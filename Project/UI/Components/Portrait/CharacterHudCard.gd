extends PanelContainer

const CharacterPresetStoreScript := preload("res://UI/Components/Portrait/CharacterPresetStore.gd")
const CharacterAppearanceStoreScript := preload("res://UI/Components/Portrait/CharacterAppearanceStore.gd")
const PortraitCatalogScript := preload("res://UI/Components/Portrait/PortraitCatalog.gd")
const CharacterEditorScene := preload("res://UI/Menus/CharacterEditor.tscn")

## CharacterHudCard.gd
## Upper-left in-game HUD card supporting two modes:
## 1) Active Character: shows portrait (custom image or procedural SVG), name, bio meta, optional GODSEYE badge.
## 2) Observer (GODSEYE-only): hides portrait, shows "Снизойти на мир" button + "Keep GODSEYE" checkbox.

@onready var godseye_badge: Label = %GodseyeBadge
@onready var observer_box: VBoxContainer = %ObserverBox
@onready var portrait_view = %PortraitView
@onready var name_label: Label = %NameLabel
@onready var meta_label: Label = %MetaLabel
@onready var nav_row: HBoxContainer = %NavRow
@onready var prev_btn: Button = %PrevButton
@onready var index_label: Label = %IndexLabel
@onready var next_btn: Button = %NextButton

var _presets: Array[Dictionary] = []
var _current_index: int = 0
var _observer_mode: bool = false
var _descend_btn: Button
var _keep_godseye_check: CheckBox
var _descend_overlay: PanelContainer


func _ready() -> void:
	prev_btn.pressed.connect(_on_prev_pressed)
	next_btn.pressed.connect(_on_next_pressed)
	_build_observer_controls()

	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg != null and bool(session_cfg.get("session_configured")):
		if session_cfg.has_method("is_observer_mode") and session_cfg.is_observer_mode():
			set_observer_mode(true)
		else:
			set_observer_mode(false)
			nav_row.visible = false
			godseye_badge.visible = bool(session_cfg.get("godseye_enabled"))
			set_character(session_cfg.get_player_character_state())
	else:
		refresh_presets()


func _build_observer_controls() -> void:
	for child in observer_box.get_children():
		child.queue_free()

	var title := Label.new()
	title.text = "OBSERVER"
	title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	title.add_theme_font_size_override("font_size", 12)
	title.add_theme_color_override("font_color", Color(0.90, 0.94, 1.0, 1.0))
	observer_box.add_child(title)

	var hint := Label.new()
	hint.text = "No personal body.\nTrue figures visible."
	hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	hint.add_theme_font_size_override("font_size", 10)
	hint.add_theme_color_override("font_color", Color(0.92, 0.89, 0.82, 0.95))
	hint.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	observer_box.add_child(hint)

	_descend_btn = Button.new()
	_descend_btn.text = "Descend to World"
	_descend_btn.add_theme_font_size_override("font_size", 13)
	_descend_btn.custom_minimum_size = Vector2(0, 34)
	_descend_btn.tooltip_text = "Enter the world as a human character"
	_descend_btn.pressed.connect(_on_descend_pressed)
	observer_box.add_child(_descend_btn)

	_keep_godseye_check = CheckBox.new()
	_keep_godseye_check.text = "Keep GODSEYE"
	_keep_godseye_check.button_pressed = false
	_keep_godseye_check.add_theme_font_size_override("font_size", 11)
	var svg_x := '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 18 18"><rect x="1.5" y="1.5" width="15" height="15" rx="3" fill="#131922" stroke="#6e7f98" stroke-width="1.8"/><path d="M5.4 5.4 L12.6 12.6 M12.6 5.4 L5.4 12.6" fill="none" stroke="#d96b6b" stroke-width="2.0" stroke-linecap="round"/></svg>'
	var svg_ok := '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 18 18"><rect x="1.5" y="1.5" width="15" height="15" rx="3" fill="#332812" stroke="#f5c84c" stroke-width="1.8"/><path d="M4.5 9.2 L7.6 12.4 L13.6 5.6" fill="none" stroke="#ffe28a" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/></svg>'
	var ix := Image.new()
	ix.load_svg_from_string(svg_x, 1.0)
	var iok := Image.new()
	iok.load_svg_from_string(svg_ok, 1.0)
	_keep_godseye_check.add_theme_icon_override("unchecked", ImageTexture.create_from_image(ix))
	_keep_godseye_check.add_theme_icon_override("checked", ImageTexture.create_from_image(iok))
	observer_box.add_child(_keep_godseye_check)


func set_observer_mode(enabled: bool) -> void:
	_observer_mode = enabled
	observer_box.visible = enabled
	portrait_view.visible = not enabled
	name_label.visible = not enabled
	meta_label.visible = not enabled
	if enabled:
		godseye_badge.visible = true
		nav_row.visible = false
	else:
		var session_cfg = get_node_or_null("/root/SessionConfig")
		godseye_badge.visible = (session_cfg != null and bool(session_cfg.get("godseye_enabled")))


func is_observer_mode() -> bool:
	return _observer_mode


func refresh_presets() -> void:
	set_observer_mode(false)
	nav_row.visible = true
	_presets = CharacterPresetStoreScript.list_presets()
	if _presets.is_empty():
		_current_index = 0
		prev_btn.disabled = true
		next_btn.disabled = true
		index_label.text = "0/0"
		name_label.text = "Default Character"
		name_label.tooltip_text = name_label.text
		meta_label.text = "M · Fert 0.85"
		portrait_view.set_portrait(
			PortraitCatalogScript.default_face(),
			PortraitCatalogScript.default_appearance()
		)
		return

	_current_index = clampi(_current_index, 0, _presets.size() - 1)
	var multiple := _presets.size() > 1
	prev_btn.disabled = not multiple
	next_btn.disabled = not multiple
	set_character(_presets[_current_index])
	index_label.text = "%d/%d" % [_current_index + 1, _presets.size()]


func set_character(preset: Dictionary) -> void:
	if preset.is_empty():
		return
	var char_name := str(preset.get("name", "Unnamed")).strip_edges()
	if char_name.is_empty():
		char_name = "Unnamed"
	name_label.text = char_name
	name_label.tooltip_text = char_name

	var sex_raw := str(preset.get("biological_sex", "male")).to_lower()
	var sex_short := "F" if sex_raw == "female" else "M"
	var post_op := bool(preset.get("post_op_transition", false))
	var fert := 0.0 if post_op else clampf(float(preset.get("fertility_index", 0.85)), 0.0, 1.0)
	var fert_text := "Sterile" if fert <= 0.0001 else ("Fert %.2f" % fert)
	var parts: PackedStringArray = []
	if preset.has("age_years"):
		parts.append("%dy" % int(preset.get("age_years", 25)))
	parts.append(sex_short)
	parts.append(fert_text)
	if post_op:
		parts.append("Post-Op")
	var meta := " · ".join(parts)
	if preset.has("capital_min") and preset.has("capital_max"):
		var ch := clampi(maxi(int(preset.get("capital_max", 100)), int(preset.get("capital_min", 1))), 1, 100)
		var cl := clampi(mini(int(preset.get("capital_max", 100)), int(preset.get("capital_min", 1))), 1, 100)
		meta += ("\nCap: Random (100–1)" if (ch == 100 and cl == 1) else ("\nCap: %d–%d" % [ch, cl]))
	elif preset.has("balance_cents"):
		var cents := maxi(0, int(preset.get("balance_cents", 0)))
		@warning_ignore("integer_division")
		meta += "\n$%d.%02d" % [cents / 100, cents % 100]
	meta_label.text = meta
	meta_label.tooltip_text = meta

	if preset.has("appearance") and preset["appearance"] is Dictionary:
		var app: Dictionary = preset["appearance"]
		if bool(app.get("custom_portrait", false)):
			var img_res := CharacterAppearanceStoreScript.load_custom_image(str(app.get("custom_portrait_path", "")))
			if img_res.get("ok", false):
				portrait_view.set_custom_texture(img_res["texture"])
				return
		var fc := str(app.get("face_code", preset.get("face_code", "")))
		var ac := str(app.get("appearance_code", preset.get("appearance_code", "")))
		if not fc.is_empty() or not ac.is_empty():
			portrait_view.set_codes(fc, ac)
			return

	var face_code := str(preset.get("face_code", ""))
	var app_code := str(preset.get("appearance_code", ""))
	if face_code.is_empty() and app_code.is_empty():
		portrait_view.set_portrait(
			PortraitCatalogScript.default_face(),
			PortraitCatalogScript.default_appearance()
		)
	else:
		portrait_view.set_codes(face_code, app_code)


func _on_descend_pressed() -> void:
	if _descend_overlay != null and is_instance_valid(_descend_overlay):
		_descend_overlay.queue_free()

	var overlay := PanelContainer.new()
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.5128452, 0.45253986, 0.37200227, 0.99)
	sb.border_width_left = 2
	sb.border_width_top = 2
	sb.border_width_right = 2
	sb.border_width_bottom = 2
	sb.border_color = Color(0.30409876, 0.20481926, 0.1435858, 1.0)
	sb.corner_radius_top_left = 10
	sb.corner_radius_top_right = 10
	sb.corner_radius_bottom_right = 10
	sb.corner_radius_bottom_left = 10
	overlay.add_theme_stylebox_override("panel", sb)

	overlay.set_anchors_preset(Control.PRESET_CENTER)
	overlay.offset_left = -750
	overlay.offset_top = -420
	overlay.offset_right = 750
	overlay.offset_bottom = 420

	var margin := MarginContainer.new()
	for side in ["margin_left", "margin_top", "margin_right", "margin_bottom"]:
		margin.add_theme_constant_override(side, 10)
	overlay.add_child(margin)

	var vb := VBoxContainer.new()
	vb.add_theme_constant_override("separation", 8)
	margin.add_child(vb)

	var editor := CharacterEditorScene.instantiate()
	editor.size_flags_vertical = Control.SIZE_EXPAND_FILL
	editor.set_embedded_mode(true, true)
	var keep_ge := _keep_godseye_check != null and _keep_godseye_check.button_pressed
	editor.set_mode_state(true, keep_ge)
	vb.add_child(editor)

	var footer := HBoxContainer.new()
	footer.alignment = BoxContainer.ALIGNMENT_END
	footer.add_theme_constant_override("separation", 10)
	vb.add_child(footer)

	var cancel_btn := Button.new()
	cancel_btn.text = "Cancel"
	cancel_btn.custom_minimum_size = Vector2(100, 34)
	cancel_btn.pressed.connect(func(): overlay.queue_free())
	footer.add_child(cancel_btn)

	var confirm_btn := Button.new()
	confirm_btn.text = "Descend"
	confirm_btn.custom_minimum_size = Vector2(140, 34)
	confirm_btn.pressed.connect(func():
		var meta: Dictionary = editor.get_character_metadata()
		var final_keep_ge := bool(meta.get("godseye_enabled", keep_ge))
		var session_cfg = get_node_or_null("/root/SessionConfig")
		if session_cfg != null and session_cfg.has_method("descend_as_character"):
			session_cfg.descend_as_character(meta, final_keep_ge)
		set_observer_mode(false)
		nav_row.visible = false
		godseye_badge.visible = final_keep_ge
		set_character(meta)
		overlay.queue_free()
	)
	footer.add_child(confirm_btn)

	var host: Node = get_parent() if get_parent() != null else self
	host.add_child(overlay)
	_descend_overlay = overlay


func _on_prev_pressed() -> void:
	if _presets.size() <= 1:
		return
	_current_index = (_current_index - 1 + _presets.size()) % _presets.size()
	set_character(_presets[_current_index])
	index_label.text = "%d/%d" % [_current_index + 1, _presets.size()]


func _on_next_pressed() -> void:
	if _presets.size() <= 1:
		return
	_current_index = (_current_index + 1) % _presets.size()
	set_character(_presets[_current_index])
	index_label.text = "%d/%d" % [_current_index + 1, _presets.size()]
