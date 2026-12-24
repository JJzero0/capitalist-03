extends PanelContainer
class_name TutorialTooltipUI

# A flexible UI component intended to point at things or provide contextual instructions.
# Controlled by your TutorialDirector/Sequencer.

@export var hint_label: Label
@export var dismiss_button: Button

signal tooltip_dismissed

func _ready() -> void:
	if dismiss_button:
		dismiss_button.pressed.connect(_on_dismiss_pressed)
	hide()

# Call this from your tutorial sequencer to guide the player
func show_hint(text: String, screen_position: Vector2 = Vector2.ZERO) -> void:
	if hint_label:
		hint_label.text = text
	
	if screen_position != Vector2.ZERO:
		# Optionally, clamp this position so it doesn't render off-screen
		global_position = screen_position
		
	show()

func _on_dismiss_pressed() -> void:
	tooltip_dismissed.emit()
	hide()
