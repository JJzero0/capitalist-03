extends Control
class_name MissionBriefingDialog

# Emitted when the player clicks "Begin Expedition" or similar
signal mission_accepted(scenario_data)

@export var title_label: Label
@export var body_label: RichTextLabel
@export var accept_button: Button

# This could be typed strongly as a Resource later (e.g., CampaignScenario)
var current_scenario

func _ready() -> void:
	if accept_button:
		accept_button.pressed.connect(_on_accept_pressed)
	hide()

# Called by whatever manages the menu to populate this dialog
func setup_briefing(scenario_data) -> void:
	current_scenario = scenario_data
	
	if title_label:
		title_label.text = scenario_data.get("title", "UNKNOWN DIRECTIVE")
	
	if body_label:
		body_label.text = scenario_data.get("description", "")
		# Setup typewriter effect variables here (similar to start_tutorial_button.gd)
		body_label.visible_characters = 0
		
	show()

func _on_accept_pressed() -> void:
	mission_accepted.emit(current_scenario)
	hide()
