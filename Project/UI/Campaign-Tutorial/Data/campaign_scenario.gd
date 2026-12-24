extends Resource
class_name CampaignScenario

@export var scenario_id: String
@export var title: String
@export_multiline var description: String

@export_group("Starting Conditions")
@export var starting_food: int = 30
@export var starting_personnel: int = 5

@export_group("Objectives")
# Array of ObjectiveData resources that are granted when this scenario starts
@export var initial_objectives: Array[Resource] = []
