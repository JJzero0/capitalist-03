extends MultiMeshInstance3D

@export var star_count: int = 800
@export var radius: float = 80.0
@export var star_size: float = 0.035

func _ready() -> void:
	var mesh := SphereMesh.new()
	mesh.radius = star_size
	mesh.height = star_size * 2.0
	mesh.radial_segments = 6
	mesh.rings = 3

	var material := StandardMaterial3D.new()
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.albedo_color = Color.WHITE
	material.emission_enabled = true
	material.emission = Color.WHITE
	material.emission_energy_multiplier = 1.5
	mesh.material = material

	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.mesh = mesh
	mm.instance_count = star_count

	for i in range(star_count):
		var dir := Vector3(
			randf_range(-1.0, 1.0),
			randf_range(-1.0, 1.0),
			randf_range(-1.0, 1.0)
		).normalized()

		var distance := randf_range(radius * 0.65, radius)
		var pos := dir * distance

		var t := Transform3D(Basis(), pos)
		mm.set_instance_transform(i, t)

	multimesh = mm
