extends Control

## MainMenu.gd
## Main Menu for Capitalist:
## - Tabbed in-game Starting Menu window (YOU tab + World & Date tab; add new tabs anytime)
## - Direct access to the Planet Editor & standalone Character Editor
## - Load Game session support

@onready var new_game_btn: Button = %NewGameButton
@onready var campaign_tutorial_btn: Button = %CampaignTutorialButton
@onready var planet_editor_btn: Button = %PlanetEditorButton
@onready var character_editor_btn: Button = %CharacterEditorButton
@onready var load_game_btn: Button = %LoadGameButton
@onready var exit_btn: Button = %ExitButton

# Tabbed Starting Menu Overlay (in-game Control, not OS Window)
@onready var settings_modal: PanelContainer = %NewGameSettingsModal
@onready var settings_tabs: TabContainer = %SettingsTabs
@onready var you_character_editor: Control = %YOU
@onready var mode_summary_label: Label = %ModeSummaryLabel

@onready var planet_config_option: OptionButton = %PlanetConfigOption
@onready var config_details_label: Label = %ConfigDetailsLabel
@onready var climate_seed_input: LineEdit = %ClimateSeedInput
@onready var random_climate_seed_btn: Button = %RandomClimateSeedButton
@onready var starting_date_input: LineEdit = %StartingDateInput
@onready var date_validation_label: Label = %DateValidationLabel
@onready var start_game_btn: Button = %StartGameButton
@onready var cancel_settings_btn: Button = %CancelSettingsButton

const SESSION_CONFIG := preload("res://src/ui/SessionConfig.gd")
const DICE_ICON_SVG := '<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24"><rect x="2.5" y="2.5" width="19" height="19" rx="4" fill="#f3ede0" stroke="#3a2c1e" stroke-width="2"/><circle cx="8" cy="8" r="1.9" fill="#2b2016"/><circle cx="16" cy="8" r="1.9" fill="#2b2016"/><circle cx="12" cy="12" r="1.9" fill="#2b2016"/><circle cx="8" cy="16" r="1.9" fill="#2b2016"/><circle cx="16" cy="16" r="1.9" fill="#2b2016"/></svg>'

# State
var available_configs: Array[Dictionary] = []
var current_selected_config: Dictionary = {}
var current_date_result: Dictionary = {}


func _ready() -> void:
	settings_modal.hide()
	if you_character_editor and you_character_editor.has_method("set_embedded_mode"):
		you_character_editor.set_embedded_mode(true)
	_apply_dice_icon()
	_connect_signals()
	_populate_planet_configs()
	_roll_random_climate_seed()
	_validate_current_date()
	_update_mode_summary()


func _apply_dice_icon() -> void:
	if random_climate_seed_btn == null:
		return
	var img := Image.new()
	if img.load_svg_from_string(DICE_ICON_SVG, 1.0) == OK:
		random_climate_seed_btn.icon = ImageTexture.create_from_image(img)
		random_climate_seed_btn.text = ""
	else:
		random_climate_seed_btn.text = "🎲"


func _roll_random_climate_seed() -> void:
	if climate_seed_input == null:
		return
	climate_seed_input.text = str(SESSION_CONFIG.generate_random_climate_seed())


func _connect_signals() -> void:
	new_game_btn.pressed.connect(_on_new_game_pressed)
	campaign_tutorial_btn.pressed.connect(func(): get_tree().change_scene_to_file("res://UI/Campaign-Tutorial/CampaignMenu.tscn"))
	planet_editor_btn.pressed.connect(_on_planet_editor_pressed)
	character_editor_btn.pressed.connect(_on_character_editor_pressed)
	load_game_btn.pressed.connect(_on_load_game_pressed)
	exit_btn.pressed.connect(func(): get_tree().quit())

	if you_character_editor and you_character_editor.has_signal("mode_state_changed"):
		you_character_editor.mode_state_changed.connect(func(_has_char: bool, _godseye: bool):
			_update_mode_summary()
		)

	planet_config_option.item_selected.connect(_on_planet_config_selected)
	if random_climate_seed_btn != null:
		random_climate_seed_btn.pressed.connect(_roll_random_climate_seed)
	starting_date_input.text_changed.connect(_on_starting_date_changed)
	starting_date_input.text_submitted.connect(func(_t: String):
		if start_game_btn.is_visible_in_tree() and not start_game_btn.disabled:
			_on_start_game_pressed()
	)

	start_game_btn.pressed.connect(_on_start_game_pressed)
	cancel_settings_btn.pressed.connect(func(): settings_modal.hide())


func _update_mode_summary() -> void:
	if mode_summary_label == null or you_character_editor == null:
		return
	var has_char := true
	var godseye := false
	if you_character_editor.has_method("get_has_character"):
		has_char = bool(you_character_editor.get_has_character())
	if you_character_editor.has_method("get_godseye_enabled"):
		godseye = bool(you_character_editor.get_godseye_enabled())

	if not has_char:
		mode_summary_label.text = "Mode: Observer (GODSEYE — no character, sees true figures)"
		mode_summary_label.add_theme_color_override("font_color", Color(1.0, 0.90, 0.55, 1.0))
	elif godseye:
		mode_summary_label.text = "Mode: In-World Character + GODSEYE"
		mode_summary_label.add_theme_color_override("font_color", Color(1.0, 0.93, 0.68, 1.0))
	else:
		mode_summary_label.text = "Mode: Ordinary In-World Character"
		mode_summary_label.add_theme_color_override("font_color", Color(0.96, 0.94, 0.88, 1.0))


func _populate_planet_configs() -> void:
	planet_config_option.clear()
	available_configs.clear()

	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg == null:
		return

	available_configs = session_cfg.get_saved_planet_configs()
	for i in range(available_configs.size()):
		var cfg := available_configs[i]
		var name_str := str(cfg.get("name", "Unknown Config"))
		var body := str(cfg.get("body_name", "Earth"))
		var datum := float(cfg.get("sea_level", 0.559))
		planet_config_option.add_item("%s  (%s | Datum: %.5f)" % [name_str, body, datum])

	if not available_configs.is_empty():
		planet_config_option.selected = 0
		_on_planet_config_selected(0)


func _on_planet_config_selected(index: int) -> void:
	if index >= 0 and index < available_configs.size():
		current_selected_config = available_configs[index]
		var body := str(current_selected_config.get("body_name", "Earth"))
		var radius := float(current_selected_config.get("radius_km", 6378.14))
		var datum := float(current_selected_config.get("sea_level", 0.559))
		var folder := str(current_selected_config.get("folder", ""))

		var is_locked := bool(current_selected_config.get("is_tidally_locked", false))
		var day_info := "Tidally Locked (Circadian 24h Shift)" if is_locked else ("Solar Day: %.1fh" % [float(current_selected_config.get("rotation_period_hours", 23.93))])
		var yr_info := "Year: %.1fd" % [float(current_selected_config.get("orbital_period_days", 365.25))]
		config_details_label.text = "Body: %s  |  Radius: %.1f km  |  Committed Sea Level: %.5f\n%s  |  %s\nFolder: %s" % [
			body, radius, datum, day_info, yr_info, folder
		]
	_update_start_button_state()


func _on_starting_date_changed(_new_text: String) -> void:
	_validate_current_date()


func _validate_current_date() -> void:
	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg == null:
		return

	var text := starting_date_input.text.strip_edges()
	current_date_result = session_cfg.validate_date_string(text)

	if current_date_result.get("valid", false):
		date_validation_label.text = "✔ Valid Date: %s" % str(current_date_result.get("verbose", ""))
		date_validation_label.add_theme_color_override("font_color", Color(0.35, 0.95, 0.55, 1.0))
	else:
		date_validation_label.text = "✖ %s" % str(current_date_result.get("error", "Invalid date format."))
		date_validation_label.add_theme_color_override("font_color", Color(0.95, 0.40, 0.40, 1.0))

	_update_start_button_state()


func _update_start_button_state() -> void:
	var date_valid: bool = current_date_result.get("valid", false)
	var config_valid: bool = not current_selected_config.is_empty()
	start_game_btn.disabled = not (date_valid and config_valid)


func _on_new_game_pressed() -> void:
	_populate_planet_configs()
	_roll_random_climate_seed()
	starting_date_input.text = "01/01/12025"
	_validate_current_date()
	_update_mode_summary()
	settings_tabs.current_tab = 0
	settings_modal.show()


func _on_planet_editor_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Menus/PlanetEditor.tscn")


func _on_character_editor_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Menus/CharacterEditor.tscn")


func _on_load_game_pressed() -> void:
	var load_scene := preload("res://UI/Menus/loadables_list.tscn")
	if load_scene:
		var dlg = load_scene.instantiate()
		add_child(dlg)


func _on_start_game_pressed() -> void:
	if not current_date_result.get("valid", false) or current_selected_config.is_empty():
		return

	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg != null:
		var seed_text := climate_seed_input.text.strip_edges() if climate_seed_input != null else ""
		session_cfg.set_session_parameters(current_selected_config, current_date_result, seed_text)
		if you_character_editor and you_character_editor.has_method("get_character_metadata"):
			session_cfg.set_player_character_state(you_character_editor.get_character_metadata())

	get_tree().change_scene_to_file("res://UI/background.tscn")
