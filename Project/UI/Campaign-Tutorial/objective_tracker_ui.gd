extends VBoxContainer
class_name ObjectiveTrackerUI

# This UI element would typically sit on the HUD during gameplay.
# It should listen to a global CampaignManager or ObjectiveSystem.

# Uncomment when you create a UI scene for a single objective row (e.g., a checkbox + text)
# @export var objective_row_scene: PackedScene

# Dictionary to keep track of instanced UI rows by objective ID
var _active_objective_rows := {}

func _ready() -> void:
	# Example of connecting to a global system (once you build it):
	# GlobalSignals.objective_added.connect(_on_objective_added)
	# GlobalSignals.objective_completed.connect(_on_objective_completed)
	pass

func clear_tracker() -> void:
	for child in get_children():
		child.queue_free()
	_active_objective_rows.clear()

func _on_objective_added(objective_id: String, text: String) -> void:
	# Instance your row scene here
	# var row = objective_row_scene.instantiate()
	# row.set_text(text)
	# add_child(row)
	# _active_objective_rows[objective_id] = row
	pass

func _on_objective_completed(objective_id: String) -> void:
	if _active_objective_rows.has(objective_id):
		var row = _active_objective_rows[objective_id]
		# Tell the row to show a checkmark or cross it out
		# row.mark_completed()
	pass
