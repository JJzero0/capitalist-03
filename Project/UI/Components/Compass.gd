@tool
extends Control

@export_range(-180.0, 180.0, 0.1) var test_angle_deg: float = 0.0:
	set(val):
		test_angle_deg = val
		set_angle(deg_to_rad(val))

@onready var needle_pivot: Control = $NeedlePivot

func _ready() -> void:
	set_angle(deg_to_rad(test_angle_deg))

func set_angle(angle_rad: float) -> void:
	if needle_pivot != null:
		needle_pivot.rotation = angle_rad

func set_angle_degrees(angle_deg: float) -> void:
	set_angle(deg_to_rad(angle_deg))
