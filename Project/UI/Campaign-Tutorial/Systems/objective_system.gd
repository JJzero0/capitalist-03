extends Node
# Tip: Make this script an Autoload (Singleton) named "ObjectiveSystem" so the whole game can access it

signal objective_added(id: String, description: String)
signal objective_completed(id: String)
signal objective_failed(id: String)

enum State { ACTIVE, COMPLETED, FAILED }
var active_objectives: Dictionary = {} # Dictionary mapping objective_id -> State

func add_objective(obj: ObjectiveData) -> void:
	if active_objectives.has(obj.objective_id):
		return
		
	active_objectives[obj.objective_id] = State.ACTIVE
	
	if not obj.is_hidden_at_start:
		objective_added.emit(obj.objective_id, obj.description)

func complete_objective(id: String) -> void:
	if active_objectives.has(id) and active_objectives[id] == State.ACTIVE:
		active_objectives[id] = State.COMPLETED
		objective_completed.emit(id)
		
		# e.g., CampaignManager.check_win_condition()

func are_all_objectives_completed() -> bool:
	if active_objectives.is_empty():
		return false
	
	for state in active_objectives.values():
		if state != State.COMPLETED:
			return false
			
	return true
