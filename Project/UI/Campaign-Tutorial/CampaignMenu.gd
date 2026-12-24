extends Control

## CampaignMenu.gd
## Campaign & Tutorial selection screen.
## Offers 2 modules:
## 1. "Learn time control" -> Starts time control tutorial director
## 2. "01 Neolithic era"   -> Launches the Neolithic Era (Year 00025 HE) simulation prototype

@onready var time_control_btn: Button = %LearnTimeControlBtn
@onready var neolithic_btn: Button = %NeolithicEraBtn
@onready var back_btn: Button = %BackButton


func _ready() -> void:
	time_control_btn.pressed.connect(_on_time_control_pressed)
	neolithic_btn.pressed.connect(_on_neolithic_pressed)
	back_btn.pressed.connect(_on_back_pressed)


func _on_time_control_pressed() -> void:
	var tut_dir = get_node_or_null("/root/TutDirAutoload")
	if tut_dir != null:
		tut_dir.pending_start_tutorial = true

	# Ensure default session config is initialized so Earth & date are loaded
	var session_cfg = get_node_or_null("/root/SessionConfig")
	if session_cfg != null:
		var configs: Array = session_cfg.get_saved_planet_configs()
		var earth_cfg = configs[0] if not configs.is_empty() else {}
		var date_res = session_cfg.validate_date_string("30/01/00025")
		session_cfg.set_session_parameters(earth_cfg, date_res)

	# Transition to background desk scene (which will launch tutorial once loaded)
	get_tree().change_scene_to_file("res://UI/background.tscn")


func _on_neolithic_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Campaign-Tutorial/NeolithicEra.tscn")


func _on_back_pressed() -> void:
	get_tree().change_scene_to_file("res://UI/Menus/MainMenu.tscn")
