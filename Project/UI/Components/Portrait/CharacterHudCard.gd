extends PanelContainer

const CharacterPresetStoreScript := preload("res://UI/Components/Portrait/CharacterPresetStore.gd")
const PortraitCatalogScript := preload("res://UI/Components/Portrait/PortraitCatalog.gd")

## CharacterHudCard.gd
## Compact upper-left in-game portrait card that displays saved characters (or a fallback default)
## and exposes set_character() / refresh_presets() for future entity/lot selection.

@onready var portrait_view = %PortraitView
@onready var name_label: Label = %NameLabel
@onready var meta_label: Label = %MetaLabel
@onready var prev_btn: Button = %PrevButton
@onready var index_label: Label = %IndexLabel
@onready var next_btn: Button = %NextButton

var _presets: Array[Dictionary] = []
var _current_index: int = 0


func _ready() -> void:
	prev_btn.pressed.connect(_on_prev_pressed)
	next_btn.pressed.connect(_on_next_pressed)
	refresh_presets()


func refresh_presets() -> void:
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
	var meta := "%s · %s" % [sex_short, fert_text]
	if post_op:
		meta += " · Post-Op"
	meta_label.text = meta
	meta_label.tooltip_text = meta

	var face_code := str(preset.get("face_code", ""))
	var app_code := str(preset.get("appearance_code", ""))
	if face_code.is_empty() and app_code.is_empty():
		portrait_view.set_portrait(
			PortraitCatalogScript.default_face(),
			PortraitCatalogScript.default_appearance()
		)
	else:
		portrait_view.set_codes(face_code, app_code)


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
