@tool
class_name PlanetOrbitCamera
extends Camera3D

@export var target: Node3D
@export var distance: float = 6.0:
	set(val):
		distance = clampf(val, min_distance, max_distance)
		_update_camera_transform()

@export var min_distance: float = 2.4
@export var max_distance: float = 25.0
@export var orbit_speed: float = 0.006
@export var zoom_speed: float = 0.6

var yaw: float = 0.5
var pitch: float = 0.3
var dragging: bool = false
var last_mouse_pos: Vector2 = Vector2.ZERO


func _ready() -> void:
	current = true
	_update_camera_transform()


func _input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_LEFT or mb.button_index == MOUSE_BUTTON_RIGHT:
			dragging = mb.pressed
			last_mouse_pos = mb.position
		elif mb.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = clampf(distance - zoom_speed, min_distance, max_distance)
		elif mb.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = clampf(distance + zoom_speed, min_distance, max_distance)

	elif event is InputEventMouseMotion and dragging:
		var mm := event as InputEventMouseMotion
		yaw -= mm.relative.x * orbit_speed
		pitch = clampf(pitch - mm.relative.y * orbit_speed, -1.45, 1.45)
		_update_camera_transform()


func _update_camera_transform() -> void:
	var target_pos := target.global_position if target != null else Vector3.ZERO
	var rot_y := Transform3D().rotated(Vector3.UP, yaw)
	var rot_x := Transform3D().rotated(Vector3.RIGHT, pitch)
	var offset := (rot_y * rot_x) * Vector3(0, 0, distance)

	global_position = target_pos + offset
	look_at(target_pos, Vector3.UP)
