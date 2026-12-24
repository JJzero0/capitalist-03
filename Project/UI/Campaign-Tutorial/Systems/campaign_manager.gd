extends Node
class_name CampaignManager
# Tip: Make this an Autoload (Singleton) in Project Settings -> AutoLoad

signal scenario_started(scenario_id)
signal scenario_completed(scenario_id)
signal scenario_failed(scenario_id, reason)

var current_scenario: CampaignScenario
var is_campaign_active := false

func start_scenario(scenario: CampaignScenario) -> void:
	current_scenario = scenario
	is_campaign_active = true
	
	# Emit signal so the rest of the game knows to adjust states/UI
	scenario_started.emit(scenario.scenario_id)
	
	# Feed objectives to the Objective System
	for obj in scenario.initial_objectives:
		# Assuming ObjectiveSystem is another Autoload
		if Engine.has_singleton("ObjectiveSystem"):
			var os = Engine.get_singleton("ObjectiveSystem") # fallback logic if needed
			# Usually you can just call ObjectiveSystem.add_objective(obj) directly
			pass

func check_win_condition() -> void:
	if not is_campaign_active: return
	
	# Evaluate via ObjectiveSystem
	# if ObjectiveSystem.are_all_objectives_completed():
	# 	is_campaign_active = false
	# 	scenario_completed.emit(current_scenario.scenario_id)
	pass
