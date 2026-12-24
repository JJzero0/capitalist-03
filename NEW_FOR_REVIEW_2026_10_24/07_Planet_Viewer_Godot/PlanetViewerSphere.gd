@tool
class_name PlanetViewerSphere
extends MeshInstance3D

const PlanetDataLoader := preload("res://NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetDataLoader.gd")

## 3D Interactive Planet Sphere with dynamic Sea Level range coloring.
## Triangles dynamically update from Deep Ocean Cyan to Coast Green/Mountain Brown.

signal stats_updated(ocean_pct: float, land_pct: float, current_sea_level: float, planet_name: String)

@export_dir var planet_folder: String = "<PLANET_DATA_DIR>/Earth":
	set(val):
		planet_folder = val
		if is_inside_tree():
			load_planet_data()

@export_range(0.0, 1.0, 0.001) var sea_level: float = 0.559:
	set(val):
		sea_level = clampf(val, 0.0, 1.0)
		_update_mesh_colors()

@export_range(1, 6, 1) var subdivisions: int = 4:
	set(val):
		subdivisions = clampi(val, 1, 6)
		if is_inside_tree():
			rebuild_sphere()

@export var sphere_radius: float = 2.0:
	set(val):
		sphere_radius = maxf(val, 0.1)
		if is_inside_tree():
			rebuild_sphere()

# Color Palette Constants
const COLOR_DEEP_OCEAN := Color(0.035, 0.094, 0.200)    # Deep Midnight Navy
const COLOR_SHALLOW_OCEAN := Color(0.250, 0.720, 0.850) # Light Aqua / Cyan
const COLOR_COAST_LOWLAND := Color(0.180, 0.500, 0.230) # Lush Coastline Green
const COLOR_PLAINS := Color(0.480, 0.650, 0.260)        # Prairie / Farmland Green
const COLOR_FOOTHILLS := Color(0.680, 0.580, 0.320)     # Savanna / Foothills Tan
const COLOR_MOUNTAINS := Color(0.480, 0.320, 0.200)     # Mountain Brown
const COLOR_ALPINE_ROCK := Color(0.380, 0.380, 0.420)   # Dark Slate Crag
const COLOR_SNOW := Color(0.950, 0.970, 1.000)          # Snow Peak White

var planet_data: PlanetDataLoader.PlanetFolderData
var sc_default_sea_level: float = 0.559
var planet_name: String = "Earth"

# Cached geometry for ultra-fast color recomputation (0.1ms)
var _cached_vertices: PackedVector3Array
var _cached_normals: PackedVector3Array
var _cached_heights: PackedFloat32Array
var _cached_weights: PackedFloat32Array
var _total_weight: float = 0.0
var _surface_material: StandardMaterial3D


func _ready() -> void:
	_setup_material()
	load_planet_data()


func _setup_material() -> void:
	_surface_material = StandardMaterial3D.new()
	_surface_material.shading_mode = BaseMaterial3D.SHADING_MODE_PER_VERTEX
	_surface_material.vertex_color_use_as_albedo = true
	_surface_material.roughness = 0.85
	_surface_material.cull_mode = BaseMaterial3D.CULL_DISABLED
	material_override = _surface_material


func load_planet_data() -> void:
	if planet_folder == "":
		return

	planet_data = PlanetDataLoader.load_from_folder(planet_folder)
	if planet_data.error_message != "":
		push_warning("PlanetViewer: " + planet_data.error_message)
		return

	planet_name = planet_data.planet_name
	sc_default_sea_level = planet_data.sc_default_sea_level
	sea_level = sc_default_sea_level

	rebuild_sphere()


func reset_to_sc_default() -> void:
	sea_level = sc_default_sea_level


func rebuild_sphere() -> void:
	var phi := (1.0 + sqrt(5.0)) / 2.0
	var points: Array[Vector3] = [
		Vector3(-1,  phi, 0), Vector3( 1,  phi, 0), Vector3(-1, -phi, 0), Vector3( 1, -phi, 0),
		Vector3(0, -1,  phi), Vector3(0,  1,  phi), Vector3(0, -1, -phi), Vector3(0,  1, -phi),
		Vector3( phi, 0, -1), Vector3( phi, 0,  1), Vector3(-phi, 0, -1), Vector3(-phi, 0,  1),
	]

	for i in points.size():
		points[i] = points[i].normalized()

	var triangles: Array[Array] = [
		[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11],
		[1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8],
		[3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9],
		[4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1],
	]

	# Subdivide
	for s in subdivisions:
		var midpoint_cache := {}
		var new_triangles: Array[Array] = []
		for tri in triangles:
			var a: int = tri[0]
			var b: int = tri[1]
			var c: int = tri[2]

			var ab := _get_midpoint_index(points, midpoint_cache, a, b)
			var bc := _get_midpoint_index(points, midpoint_cache, b, c)
			var ca := _get_midpoint_index(points, midpoint_cache, c, a)

			new_triangles.append([a, ab, ca])
			new_triangles.append([b, bc, ab])
			new_triangles.append([c, ca, bc])
			new_triangles.append([ab, bc, ca])
		triangles = new_triangles

	# Build flat shaded triangle arrays
	var num_verts := triangles.size() * 3
	_cached_vertices.resize(num_verts)
	_cached_normals.resize(num_verts)
	_cached_heights.resize(num_verts)
	_cached_weights.resize(triangles.size())

	var v_idx := 0
	_total_weight = 0.0

	var has_img := (planet_data != null and planet_data.heightmap_image != null)

	for t_idx in triangles.size():
		var tri := triangles[t_idx]
		var v0 := points[tri[0]]
		var v1 := points[tri[1]]
		var v2 := points[tri[2]]

		# Centroid for height & area-weighting
		var centroid := ((v0 + v1 + v2) / 3.0).normalized()
		var lat := asin(clampf(centroid.y, -1.0, 1.0))
		var w := maxf(cos(lat), 1e-4)
		_cached_weights[t_idx] = w
		_total_weight += w

		var h0 := PlanetDataLoader.sample_height_from_normal(planet_data.heightmap_image, v0) if has_img else 0.5
		var h1 := PlanetDataLoader.sample_height_from_normal(planet_data.heightmap_image, v1) if has_img else 0.5
		var h2 := PlanetDataLoader.sample_height_from_normal(planet_data.heightmap_image, v2) if has_img else 0.5

		# Compute triangle face normal
		var p0 := v0 * sphere_radius
		var p1 := v1 * sphere_radius
		var p2 := v2 * sphere_radius
		var face_norm := (p1 - p0).cross(p2 - p0).normalized()

		_cached_vertices[v_idx] = p0
		_cached_normals[v_idx] = face_norm
		_cached_heights[v_idx] = h0
		v_idx += 1

		_cached_vertices[v_idx] = p1
		_cached_normals[v_idx] = face_norm
		_cached_heights[v_idx] = h1
		v_idx += 1

		_cached_vertices[v_idx] = p2
		_cached_normals[v_idx] = face_norm
		_cached_heights[v_idx] = h2
		v_idx += 1

	_update_mesh_colors()


func _update_mesh_colors() -> void:
	var num_verts := _cached_vertices.size()
	if num_verts == 0:
		return

	var colors := PackedColorArray()
	colors.resize(num_verts)

	var num_triangles := num_verts / 3
	var ocean_weight := 0.0

	for t in num_triangles:
		var idx := t * 3
		var h0 := _cached_heights[idx]
		var h1 := _cached_heights[idx + 1]
		var h2 := _cached_heights[idx + 2]
		var avg_h := (h0 + h1 + h2) / 3.0

		# Check if triangle is ocean
		if avg_h <= sea_level:
			ocean_weight += _cached_weights[t]

		colors[idx] = _compute_elevation_color(h0, sea_level)
		colors[idx + 1] = _compute_elevation_color(h1, sea_level)
		colors[idx + 2] = _compute_elevation_color(h2, sea_level)

	var ocean_pct := (ocean_weight / maxf(_total_weight, 1e-4)) * 100.0
	var land_pct := 100.0 - ocean_pct

	# Commit surface to ArrayMesh
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = _cached_vertices
	arrays[Mesh.ARRAY_NORMAL] = _cached_normals
	arrays[Mesh.ARRAY_COLOR] = colors

	var new_mesh := ArrayMesh.new()
	new_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh = new_mesh

	stats_updated.emit(ocean_pct, land_pct, sea_level, planet_name)


func _compute_elevation_color(h: float, S: float) -> Color:
	if h <= S:
		# Ocean: depth from abyss (0) to water line (S)
		var t := h / maxf(S, 0.0001)
		return COLOR_DEEP_OCEAN.lerp(COLOR_SHALLOW_OCEAN, clampf(t, 0.0, 1.0))
	else:
		# Land: elevation from coastline (S) to highest peak (1.0)
		var t := (h - S) / maxf(1.0 - S, 0.0001)
		t = clampf(t, 0.0, 1.0)

		if t < 0.25:
			return COLOR_COAST_LOWLAND.lerp(COLOR_PLAINS, t / 0.25)
		elif t < 0.55:
			return COLOR_PLAINS.lerp(COLOR_FOOTHILLS, (t - 0.25) / 0.30)
		elif t < 0.80:
			return COLOR_FOOTHILLS.lerp(COLOR_MOUNTAINS, (t - 0.55) / 0.25)
		elif t < 0.95:
			return COLOR_MOUNTAINS.lerp(COLOR_ALPINE_ROCK, (t - 0.80) / 0.15)
		else:
			return COLOR_ALPINE_ROCK.lerp(COLOR_SNOW, (t - 0.95) / 0.05)


func _get_midpoint_index(points: Array[Vector3], cache: Dictionary, a: int, b: int) -> int:
	var low := mini(a, b)
	var high := maxi(a, b)
	var key := str(low) + "_" + str(high)

	if cache.has(key):
		return cache[key]

	var mid := ((points[a] + points[b]) * 0.5).normalized()
	points.append(mid)
	var idx := points.size() - 1
	cache[key] = idx
	return idx
