extends Window

const COMPASS_SCENE := preload("res://UI/Components/Compass.tscn")

# Planetary Surface Elevation Palette (matches planet_surface.gdshader & RegionTerrainPreview exactly)
const COLOR_OCEAN_DEEP := Color(0.035, 0.094, 0.200, 1.0)     # Abyss Midnight Navy
const COLOR_OCEAN_MID := Color(0.090, 0.320, 0.550, 1.0)      # Open Ocean Royal Blue
const COLOR_OCEAN_SHALLOW := Color(0.250, 0.720, 0.850, 1.0)  # Coastal Shelf Aqua Cyan
const COLOR_LAND_BEACH := Color(0.820, 0.740, 0.440, 1.0)     # Thin Sandy Golden Shore
const COLOR_LAND_COAST := Color(0.380, 0.560, 0.200, 1.0)     # Warm Yellowish Green Lowlands
const COLOR_LAND_PLAINS := Color(0.440, 0.620, 0.280, 1.0)    # Prairie / Farmland
const COLOR_LAND_FOOTHILLS := Color(0.680, 0.580, 0.320, 1.0) # Savanna / Foothills Tan
const COLOR_LAND_MOUNTAINS := Color(0.480, 0.320, 0.200, 1.0) # Rocky Highlands Brown
const COLOR_LAND_ALPINE := Color(0.380, 0.380, 0.420, 1.0)    # Exposed Slate Crags
const COLOR_LAND_SNOW := Color(0.950, 0.970, 1.000, 1.0)      # Glacial Snow Peak White

static func sample_elevation_color(h: float, sea_lvl: float) -> Color:
	if h < sea_lvl:
		var depth_ratio := clampf(h / maxf(sea_lvl, 0.0001), 0.0, 1.0)
		if depth_ratio < 0.60:
			var t := depth_ratio / 0.60
			return COLOR_OCEAN_DEEP.lerp(COLOR_OCEAN_MID, t)
		else:
			var t := (depth_ratio - 0.60) / 0.40
			return COLOR_OCEAN_MID.lerp(COLOR_OCEAN_SHALLOW, t)
	else:
		var elev_range := maxf(1.0 - sea_lvl, 0.0001)
		var elev_ratio := clampf((h - sea_lvl) / elev_range, 0.0, 1.0)
		if elev_ratio < 0.0035:
			# Tiny strip of yellow beach right at the waterline
			var t := elev_ratio / 0.0035
			return COLOR_LAND_BEACH.lerp(COLOR_LAND_COAST, t)
		elif elev_ratio < 0.06:
			# Warm yellowish-green coastal lowlands
			var t := (elev_ratio - 0.0035) / (0.06 - 0.0035)
			return COLOR_LAND_COAST.lerp(COLOR_LAND_PLAINS, t)
		elif elev_ratio < 0.28:
			# Prairie & interior plains
			var t := (elev_ratio - 0.06) / (0.28 - 0.06)
			return COLOR_LAND_PLAINS.lerp(COLOR_LAND_FOOTHILLS, t)
		elif elev_ratio < 0.55:
			# Savanna foothills to mountain slopes
			var t := (elev_ratio - 0.28) / (0.55 - 0.28)
			return COLOR_LAND_FOOTHILLS.lerp(COLOR_LAND_MOUNTAINS, t)
		elif elev_ratio < 0.82:
			# Rocky highlands crags
			var t := (elev_ratio - 0.55) / (0.82 - 0.55)
			return COLOR_LAND_MOUNTAINS.lerp(COLOR_LAND_ALPINE, t)
		else:
			# Snow-capped summits
			var t := (elev_ratio - 0.82) / (1.0 - 0.82)
			return COLOR_LAND_ALPINE.lerp(COLOR_LAND_SNOW, t)

static func get_biome_name(h: float, sea_lvl: float) -> String:
	if h < sea_lvl:
		var depth_ratio := clampf(h / maxf(sea_lvl, 0.0001), 0.0, 1.0)
		if depth_ratio < 0.60:
			return "Deep Ocean"
		else:
			return "Coastal Shelf Water"
	else:
		var elev_range := maxf(1.0 - sea_lvl, 0.0001)
		var elev_ratio := clampf((h - sea_lvl) / elev_range, 0.0, 1.0)
		if elev_ratio < 0.0035:
			return "Sandy Shoreline"
		elif elev_ratio < 0.06:
			return "Coastal Lowland"
		elif elev_ratio < 0.28:
			return "Plains / Prairie"
		elif elev_ratio < 0.55:
			return "Savanna Foothills"
		elif elev_ratio < 0.82:
			return "Rocky Highlands"
		elif elev_ratio < 0.94:
			return "Exposed Slate Alpine"
		else:
			return "Glacial Snow Peak"

var source: Node
var region_index := -1
var tile_id := -1

var terrain := MeshInstance3D.new()
var terrain_collider: StaticBody3D = null
var terrain_collision_shape: CollisionShape3D = null

var grid_mesh := MeshInstance3D.new()
var hover_cell_mesh := MeshInstance3D.new()
var selected_cell_mesh := MeshInstance3D.new()

var viewport: SubViewport = null
var camera := Camera3D.new()
var pivot := Node3D.new()
var status := Label.new()
var distance := 14000.0
var dragging := false
var mouse_down_pos := Vector2.ZERO
var north_direction := Vector3(0, 0, -1)
var compass_widget: Control

var tile_data: Dictionary = {}
var tile_center := Vector3.ZERO
var tile_corners: PackedVector3Array = PackedVector3Array()
var tile_size_m := 10000.0
var cell_size_m := 10.0 # 10 meters per cell
var target_sea_level: float = 0.559
var current_height_range: float = 10000.0
var planet_name: String = ""
var triangle_id: int = -1

var cached_vertices: PackedVector3Array = PackedVector3Array()
var cached_height_factors: PackedFloat32Array = PackedFloat32Array()

var hovered_cell_coords := Vector2i(-1, -1)
var selected_cell_coords := Vector2i(-1, -1)
var show_grid := true
var selection_pulse_time: float = 0.0

var move_forward := false
var move_backward := false
var move_left := false
var move_right := false

func _ready() -> void:
	title = "City View · 10m per cell"
	size = Vector2i(1100, 760)
	close_requested.connect(queue_free)
	focus_exited.connect(func(): move_forward = false; move_backward = false; move_left = false; move_right = false)

	var layout := VBoxContainer.new()
	layout.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(layout)

	var help := Label.new()
	help.text = "Left drag: Orbit · Right/Middle drag or WASD/Arrows: Pan · Wheel: Zoom · '0': Center on city tile · Click: Select 10m cell"
	layout.add_child(help)

	var controls := HBoxContainer.new()
	controls.add_theme_constant_override("separation", 8)
	layout.add_child(controls)

	var caption := Label.new()
	caption.text = "Bump range (metres):"
	controls.add_child(caption)

	var height := SpinBox.new()
	height.min_value = 0
	height.max_value = 100000
	height.step = 1000
	height.value = 10000
	height.custom_minimum_size.x = 140
	controls.add_child(height)
	height.value_changed.connect(func(val: float):
		current_height_range = val
		rebuild(val)
	)

	var grid_toggle := CheckBox.new()
	grid_toggle.text = "Show 10m grid"
	grid_toggle.button_pressed = true
	grid_toggle.toggled.connect(func(pressed: bool):
		show_grid = pressed
		grid_mesh.visible = pressed
	)
	controls.add_child(grid_toggle)

	controls.add_child(status)

	var viewport_wrapper := Control.new()
	viewport_wrapper.size_flags_vertical = Control.SIZE_EXPAND_FILL
	viewport_wrapper.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	layout.add_child(viewport_wrapper)

	var container := SubViewportContainer.new()
	container.stretch = true
	container.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	viewport_wrapper.add_child(container)

	compass_widget = COMPASS_SCENE.instantiate()
	compass_widget.position = Vector2(24, 20)
	compass_widget.mouse_filter = Control.MOUSE_FILTER_IGNORE
	viewport_wrapper.add_child(compass_widget)

	viewport = SubViewport.new()
	viewport.own_world_3d = true
	viewport.use_hdr_2d = true
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	container.add_child(viewport)

	var world := Node3D.new()
	viewport.add_child(world)
	world.add_child(terrain)
	world.add_child(grid_mesh)
	world.add_child(hover_cell_mesh)
	world.add_child(selected_cell_mesh)
	world.add_child(pivot)
	pivot.add_child(camera)

	camera.near = 5
	camera.far = 1000000
	camera.current = true
	pivot.rotation_degrees = Vector3(-45, 15, 0)

	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-45, -30, 0)
	light.light_energy = 1.4
	world.add_child(light)

	var environment := WorldEnvironment.new()
	var settings := Environment.new()
	settings.background_mode = Environment.BG_COLOR
	settings.background_color = Color(0.015, 0.018, 0.025)
	settings.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	settings.ambient_light_color = Color(0.18, 0.20, 0.25)
	settings.ambient_light_energy = 0.8
	environment.environment = settings
	world.add_child(environment)

	container.gui_input.connect(orbit_input)
	status.text = "  Loading city tile terrain…"
	call_deferred("rebuild", height.value)

func rebuild(height_range: float) -> void:
	current_height_range = height_range
	if not is_instance_valid(source) or not source.has_method("get_city_tile_terrain"):
		status.text = "City backend unavailable."
		return

	tile_data = source.call("get_city_tile_terrain", region_index, tile_id, height_range)
	if tile_data.is_empty():
		status.text = "Tile data unavailable."
		return

	var vertices: PackedVector3Array = tile_data.get("vertices", PackedVector3Array())
	var normals: PackedVector3Array = tile_data.get("normals", PackedVector3Array())
	var indices: PackedInt32Array = tile_data.get("indices", PackedInt32Array())
	var height_factors: PackedFloat32Array = tile_data.get("height_factors", PackedFloat32Array())

	tile_center = tile_data.get("center", Vector3.ZERO)
	tile_corners = tile_data.get("corners", PackedVector3Array())
	var is_edge: bool = bool(tile_data.get("is_edge", false))
	tile_size_m = 5000.0 if is_edge else 10000.0
	target_sea_level = float(tile_data.get("sea_level", 0.559))
	north_direction = tile_data.get("north_direction", Vector3(0, 0, -1))
	planet_name = str(tile_data.get("body_name", ""))
	triangle_id = int(tile_data.get("triangle_id", -1))

	cached_vertices = vertices
	cached_height_factors = height_factors

	# Color vertices using the exact planetary elevation palette matching globe & region
	var colors := PackedColorArray()
	colors.resize(vertices.size())
	for i in vertices.size():
		var hf: float = height_factors[i] if i < height_factors.size() else 0.5
		colors[i] = sample_elevation_color(hf, target_sea_level)

	var divs := 100
	var stride := divs + 1
	var uvs := PackedVector2Array()
	uvs.resize(vertices.size())
	for j in range(stride):
		var v_frac := float(j) / float(divs)
		var row_offset := j * stride
		for i in range(stride):
			var u_frac := float(i) / float(divs)
			uvs[row_offset + i] = Vector2(u_frac, v_frac)

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_COLOR] = colors
	arrays[Mesh.ARRAY_INDEX] = indices

	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var material := StandardMaterial3D.new()
	material.vertex_color_use_as_albedo = true
	material.roughness = 0.82
	material.metallic_specular = 0.35
	mesh.surface_set_material(0, material)
	terrain.mesh = mesh

	# Create / update physics collision for pixel-accurate 3D surface picking
	if terrain_collider == null:
		terrain_collider = StaticBody3D.new()
		terrain_collision_shape = CollisionShape3D.new()
		terrain_collider.add_child(terrain_collision_shape)
		terrain.add_child(terrain_collider)
	terrain_collision_shape.shape = mesh.create_trimesh_shape()

	# Position camera pivot at tile center
	pivot.position = tile_center
	camera.position = Vector3(0, 0, distance)

	rebuild_grid_lines()
	update_selected_cell_mesh()
	update_hover_cell_mesh()

	title = "City View · %s L2 #%d · Tile %d (%s) · 10m grid" % [
		planet_name, triangle_id, tile_id, "5 km edge" if is_edge else "10 km"
	]
	status.text = "  Tile #%d · Area: %.0f km² · Datum: %.5f · 10m resolution (%d cells/side)" % [
		tile_id, (tile_size_m / 1000.0) * (tile_size_m / 1000.0), target_sea_level, int(tile_size_m / cell_size_m)
	]
	update_compass()

func refresh_from_session() -> void:
	if not is_instance_valid(source):
		return
	var date_str := ""
	if source.has_method("get_game_date_text"):
		date_str = str(source.call("get_game_date_text"))
	if selected_cell_coords.x >= 0:
		var s := get_cell_sample(selected_cell_coords.x, selected_cell_coords.y)
		var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
		var biome_str: String = str(s.get("biome", ""))
		var prefix := ("  [%s] · " % date_str) if not date_str.is_empty() else "  "
		status.text = "%sTile #%d · Cell (%d, %d) · Elevation: %s · %s" % [
			prefix, tile_id, selected_cell_coords.x, selected_cell_coords.y, elev_str, biome_str
		]
	elif not date_str.is_empty():
		status.text = "  [%s] · Tile #%d · Area: %.0f km² · Datum: %.5f · 10m resolution (%d cells/side)" % [
			date_str, tile_id, (tile_size_m / 1000.0) * (tile_size_m / 1000.0), target_sea_level, int(tile_size_m / cell_size_m)
		]

var grid_shader_mat: ShaderMaterial = null

func _get_or_create_grid_material() -> ShaderMaterial:
	if grid_shader_mat != null:
		return grid_shader_mat

	var shader := Shader.new()
	shader.code = """
shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, blend_mix;

uniform vec4 grid_color_10m : source_color = vec4(0.35, 0.60, 0.85, 0.22);
uniform vec4 grid_color_100m : source_color = vec4(0.40, 0.70, 0.98, 0.38);
uniform float cells_per_side = 1000.0;
uniform float line_width = 1.0;

void vertex() {
	VERTEX += NORMAL * 0.30;
}

void fragment() {
	vec2 uv_10m = UV * cells_per_side;
	vec2 uv_100m = uv_10m * 0.1;

	// Anti-aliased 10m grid lines
	vec2 d_10m = fwidth(uv_10m);
	vec2 g_10m = abs(fract(uv_10m - 0.5) - 0.5) / max(d_10m, vec2(0.00001));
	float line_10m = min(g_10m.x, g_10m.y);
	float a_10m = 1.0 - clamp(line_10m / line_width, 0.0, 1.0);

	// Anti-aliased 100m major grid lines
	vec2 d_100m = fwidth(uv_100m);
	vec2 g_100m = abs(fract(uv_100m - 0.5) - 0.5) / max(d_100m, vec2(0.00001));
	float line_100m = min(g_100m.x, g_100m.y);
	float a_100m = 1.0 - clamp(line_100m / line_width, 0.0, 1.0);

	// Smoothly fade 10m lines when cells become sub-pixel at distance to avoid screen clutter
	float density_fade = clamp(1.0 - length(d_10m) * 0.30, 0.0, 1.0);
	a_10m *= density_fade;

	float a10 = a_10m * grid_color_10m.a;
	float a100 = a_100m * grid_color_100m.a;
	float final_alpha = max(a10, a100);

	if (final_alpha < 0.008) {
		discard;
	}

	vec3 col = mix(grid_color_10m.rgb, grid_color_100m.rgb, a100 / max(final_alpha, 0.0001));
	ALBEDO = col;
	ALPHA = final_alpha;
}
"""
	grid_shader_mat = ShaderMaterial.new()
	grid_shader_mat.shader = shader
	grid_shader_mat.render_priority = 2
	return grid_shader_mat

func rebuild_grid_lines() -> void:
	if terrain.mesh == null:
		grid_mesh.mesh = null
		return

	var mat := _get_or_create_grid_material()
	var cells_side := tile_size_m / cell_size_m
	mat.set_shader_parameter("cells_per_side", cells_side)
	grid_mesh.mesh = terrain.mesh
	grid_mesh.material_override = mat
	grid_mesh.visible = show_grid

func get_cell_corners(cell_x: int, cell_y: int) -> PackedVector3Array:
	var max_cells := int(tile_size_m / cell_size_m)
	if cell_x < 0 or cell_x >= max_cells or cell_y < 0 or cell_y >= max_cells:
		return PackedVector3Array()

	var divs := 100
	var stride := divs + 1
	if cached_vertices.size() != stride * stride:
		# Fallback to corner interpolation if vertex cache not available
		if tile_corners.size() < 4:
			return PackedVector3Array()
		var fb_c0 := tile_corners[0]
		var fb_c1 := tile_corners[1]
		var fb_c2 := tile_corners[2]
		var fb_c3 := tile_corners[3]
		var fb_u0 := float(cell_x) / max_cells
		var fb_u1 := float(cell_x + 1) / max_cells
		var fb_v0 := float(cell_y) / max_cells
		var fb_v1 := float(cell_y + 1) / max_cells
		return PackedVector3Array([
			(fb_c0.lerp(fb_c1, fb_u0)).lerp(fb_c3.lerp(fb_c2, fb_u0), fb_v0),
			(fb_c0.lerp(fb_c1, fb_u1)).lerp(fb_c3.lerp(fb_c2, fb_u1), fb_v0),
			(fb_c0.lerp(fb_c1, fb_u1)).lerp(fb_c3.lerp(fb_c2, fb_u1), fb_v1),
			(fb_c0.lerp(fb_c1, fb_u0)).lerp(fb_c3.lerp(fb_c2, fb_u0), fb_v1)
		])

	# Local terrain grid quad coordinates
	var cells_per_quad := float(max_cells) / float(divs) # 10 for 10km, 5 for 5km
	var gx := clampi(int(float(cell_x) / cells_per_quad), 0, divs - 1)
	var gy := clampi(int(float(cell_y) / cells_per_quad), 0, divs - 1)

	var u0 := (float(cell_x) - float(gx) * cells_per_quad) / cells_per_quad
	var u1 := (float(cell_x + 1) - float(gx) * cells_per_quad) / cells_per_quad
	var v0 := (float(cell_y) - float(gy) * cells_per_quad) / cells_per_quad
	var v1 := (float(cell_y + 1) - float(gy) * cells_per_quad) / cells_per_quad

	var v_bl := cached_vertices[gy * stride + gx]
	var v_br := cached_vertices[gy * stride + (gx + 1)]
	var v_tl := cached_vertices[(gy + 1) * stride + gx]
	var v_tr := cached_vertices[(gy + 1) * stride + (gx + 1)]

	var cell_bl := (1.0 - v0) * ((1.0 - u0) * v_bl + u0 * v_br) + v0 * ((1.0 - u0) * v_tl + u0 * v_tr)
	var cell_br := (1.0 - v0) * ((1.0 - u1) * v_bl + u1 * v_br) + v0 * ((1.0 - u1) * v_tl + u1 * v_tr)
	var cell_tr := (1.0 - v1) * ((1.0 - u1) * v_bl + u1 * v_br) + v1 * ((1.0 - u1) * v_tl + u1 * v_tr)
	var cell_tl := (1.0 - v1) * ((1.0 - u0) * v_bl + u0 * v_br) + v1 * ((1.0 - u0) * v_tl + u0 * v_tr)

	return PackedVector3Array([cell_bl, cell_br, cell_tr, cell_tl])

func get_cell_sample(cell_x: int, cell_y: int) -> Dictionary:
	var max_cells := int(tile_size_m / cell_size_m)
	if cell_x < 0 or cell_x >= max_cells or cell_y < 0 or cell_y >= max_cells:
		return {}
	var divs := 100
	var stride := divs + 1
	if cached_height_factors.size() != stride * stride:
		return {}

	var cells_per_quad := float(max_cells) / float(divs)
	var gx := clampi(int(float(cell_x) / cells_per_quad), 0, divs - 1)
	var gy := clampi(int(float(cell_y) / cells_per_quad), 0, divs - 1)
	var u := (float(cell_x) + 0.5 - float(gx) * cells_per_quad) / cells_per_quad
	var v := (float(cell_y) + 0.5 - float(gy) * cells_per_quad) / cells_per_quad

	var h00 := cached_height_factors[gy * stride + gx]
	var h10 := cached_height_factors[gy * stride + (gx + 1)]
	var h01 := cached_height_factors[(gy + 1) * stride + gx]
	var h11 := cached_height_factors[(gy + 1) * stride + (gx + 1)]

	var hf := (1.0 - v) * ((1.0 - u) * h00 + u * h10) + v * ((1.0 - u) * h01 + u * h11)
	var elev_m := (hf - target_sea_level) * current_height_range
	var biome := get_biome_name(hf, target_sea_level)
	return {
		"height_factor": hf,
		"elevation_m": elev_m,
		"biome": biome
	}

func update_hover_cell_mesh() -> void:
	if hovered_cell_coords.x < 0 or hovered_cell_coords == selected_cell_coords:
		hover_cell_mesh.mesh = null
		return

	var corners := get_cell_corners(hovered_cell_coords.x, hovered_cell_coords.y)
	if corners.size() < 4:
		hover_cell_mesh.mesh = null
		return

	var im := ImmediateMesh.new()
	im.surface_begin(Mesh.PRIMITIVE_LINES)
	for i in range(4):
		var p1 := corners[i] + Vector3(0, 1.0, 0)
		var p2 := corners[(i + 1) % 4] + Vector3(0, 1.0, 0)
		im.surface_add_vertex(p1)
		im.surface_add_vertex(p2)
	im.surface_end()

	var hover_mat := StandardMaterial3D.new()
	hover_mat.albedo_color = Color(0.35, 0.85, 1.0, 0.90)
	hover_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	hover_mat.no_depth_test = true
	hover_mat.render_priority = 5
	hover_cell_mesh.mesh = im
	hover_cell_mesh.material_override = hover_mat

func update_selected_cell_mesh() -> void:
	if selected_cell_coords.x < 0:
		selected_cell_mesh.mesh = null
		return

	var corners := get_cell_corners(selected_cell_coords.x, selected_cell_coords.y)
	if corners.size() < 4:
		selected_cell_mesh.mesh = null
		return

	var im := ImmediateMesh.new()
	im.surface_begin(Mesh.PRIMITIVE_LINES)
	for i in range(4):
		var p1 := corners[i] + Vector3(0, 1.2, 0)
		var p2 := corners[(i + 1) % 4] + Vector3(0, 1.2, 0)
		im.surface_add_vertex(p1)
		im.surface_add_vertex(p2)
	im.surface_end()

	var sel_mat := StandardMaterial3D.new()
	sel_mat.albedo_color = Color.WHITE
	sel_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	sel_mat.no_depth_test = true
	sel_mat.render_priority = 10
	selected_cell_mesh.mesh = im
	selected_cell_mesh.material_override = sel_mat

func get_cell_at_mouse(screen_pos: Vector2) -> Vector2i:
	if tile_corners.size() < 4 or not is_instance_valid(camera):
		return Vector2i(-1, -1)

	var c0 := tile_corners[0]
	var c1 := tile_corners[1]
	var c2 := tile_corners[2]
	var c3 := tile_corners[3]

	var from := camera.project_ray_origin(screen_pos)
	var dir := camera.project_ray_normal(screen_pos)

	var hit_pt: Variant = null

	# 1. First attempt physics raycast against actual 3D terrain surface
	var space_state: PhysicsDirectSpaceState3D = null
	if is_instance_valid(viewport) and viewport.find_world_3d() != null:
		space_state = viewport.find_world_3d().direct_space_state
	elif get_world_3d() != null:
		space_state = get_world_3d().direct_space_state

	if space_state != null:
		var query := PhysicsRayQueryParameters3D.create(from, from + dir * 300000.0)
		var res := space_state.intersect_ray(query)
		if not res.is_empty():
			hit_pt = res.get("position")

	# 2. Fallback to corner triangle plane if raycast misses
	if hit_pt == null:
		var t1 = ray_intersects_tri(from, dir, c0, c1, c2)
		if t1 != null:
			hit_pt = from + dir * t1
		else:
			var t2 = ray_intersects_tri(from, dir, c0, c2, c3)
			if t2 != null:
				hit_pt = from + dir * t2

	if hit_pt == null:
		return Vector2i(-1, -1)

	var p: Vector3 = hit_pt
	var u_axis := (c1 - c0).normalized()
	var v_axis := (c3 - c0).normalized()
	var rel := p - c0

	var u_dist := rel.dot(u_axis)
	var v_dist := rel.dot(v_axis)

	var max_cells := int(tile_size_m / cell_size_m)
	var cx := clampi(int(u_dist / cell_size_m), 0, max_cells - 1)
	var cy := clampi(int(v_dist / cell_size_m), 0, max_cells - 1)

	return Vector2i(cx, cy)

func ray_intersects_tri(from: Vector3, dir: Vector3, v0: Vector3, v1: Vector3, v2: Vector3) -> Variant:
	var edge1 := v1 - v0
	var edge2 := v2 - v0
	var h := dir.cross(edge2)
	var a := edge1.dot(h)
	if absf(a) < 1e-7:
		return null
	var f := 1.0 / a
	var s := from - v0
	var u := f * s.dot(h)
	if u < 0.0 or u > 1.0:
		return null
	var q := s.cross(edge1)
	var v := f * dir.dot(q)
	if v < 0.0 or u + v > 1.0:
		return null
	var t := f * edge2.dot(q)
	if t > 1e-4:
		return t
	return null

func update_compass() -> void:
	if not is_instance_valid(compass_widget) or not is_instance_valid(camera):
		return
	if north_direction.length_squared() < 0.0001:
		return
	var cam_basis := camera.global_transform.basis
	var x_cam := north_direction.dot(cam_basis.x)
	var y_cam := north_direction.dot(cam_basis.y)
	var angle := atan2(x_cam, y_cam)
	if compass_widget.has_method("set_angle"):
		compass_widget.set_angle(angle)

func orbit_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_LEFT:
			if event.pressed:
				mouse_down_pos = event.position
				dragging = true
			else:
				if dragging and event.position.distance_to(mouse_down_pos) < 6.0:
					var hit := get_cell_at_mouse(event.position)
					if hit.x >= 0:
						selected_cell_coords = hit
						update_selected_cell_mesh()
						update_hover_cell_mesh()
						var s := get_cell_sample(hit.x, hit.y)
						var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
						var biome_str: String = str(s.get("biome", ""))
						status.text = "  Tile #%d · Cell (%d, %d) · Elevation: %s · %s" % [
							tile_id, hit.x, hit.y, elev_str, biome_str
						]
				dragging = false

		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = maxf(100.0, distance * 0.82)
			camera.position = Vector3(0, 0, distance)
			update_compass()
		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = minf(80000.0, distance / 0.82)
			camera.position = Vector3(0, 0, distance)
			update_compass()

	if event is InputEventMouseMotion:
		# Left drag: Orbit
		if (event.button_mask & MOUSE_BUTTON_MASK_LEFT) != 0 and dragging:
			pivot.rotation.y -= event.relative.x * 0.006
			pivot.rotation.x = clampf(pivot.rotation.x - event.relative.y * 0.006, -1.5, -0.05)
			update_compass()
		# Right / Middle drag: Pan pivot
		elif (event.button_mask & (MOUSE_BUTTON_MASK_RIGHT | MOUSE_BUTTON_MASK_MIDDLE)) != 0:
			var cam_basis := camera.global_transform.basis
			var pan_speed := distance * 0.001
			pivot.position -= cam_basis.x * event.relative.x * pan_speed
			pivot.position += cam_basis.y * event.relative.y * pan_speed
		elif not dragging:
			var hit := get_cell_at_mouse(event.position)
			if hit != hovered_cell_coords:
				hovered_cell_coords = hit
				update_hover_cell_mesh()
				if hit.x >= 0 and selected_cell_coords.x < 0:
					var s := get_cell_sample(hit.x, hit.y)
					var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
					var biome_str: String = str(s.get("biome", ""))
					status.text = "  Tile #%d · Hover Cell (%d, %d) · %s · %s" % [
						tile_id, hit.x, hit.y, elev_str, biome_str
					]

func is_topmost_window() -> bool:
	if not visible:
		return false

	var vp := get_viewport()
	if vp != null and vp.has_method("get_embedded_subwindows"):
		var subwins: Array = vp.get_embedded_subwindows()
		for i in range(subwins.size() - 1, -1, -1):
			var win = subwins[i]
			if win is Window and win.visible:
				return win == self

	var root_vp := get_tree().root
	if root_vp != null and root_vp.has_method("get_embedded_subwindows"):
		var subwins: Array = root_vp.get_embedded_subwindows()
		for i in range(subwins.size() - 1, -1, -1):
			var win = subwins[i]
			if win is Window and win.visible:
				return win == self

	var p := get_parent()
	if p != null:
		var last_win: Window = null
		for child in p.get_children():
			if child is Window and child.visible:
				last_win = child
		if last_win != null:
			return last_win == self

	return has_focus()

func _input(event: InputEvent) -> void:
	if not is_topmost_window():
		move_forward = false
		move_backward = false
		move_left = false
		move_right = false
		return

	if event is InputEventKey:
		var key_event := event as InputEventKey
		var is_press: bool = key_event.pressed
		var handled := false
		match key_event.keycode:
			KEY_W, KEY_UP:
				move_forward = is_press
				handled = true
			KEY_S, KEY_DOWN:
				move_backward = is_press
				handled = true
			KEY_A, KEY_LEFT:
				move_left = is_press
				handled = true
			KEY_D, KEY_RIGHT:
				move_right = is_press
				handled = true
		if is_press and not key_event.echo:
			if key_event.keycode == KEY_0 or key_event.keycode == KEY_KP_0 or key_event.key_label == KEY_0 or key_event.key_label == KEY_KP_0:
				centralize_view()
				handled = true
		if handled:
			get_viewport().set_input_as_handled()

func centralize_view() -> void:
	pivot.position = tile_center
	update_compass()

func _handle_keyboard_navigation(delta: float) -> void:
	if not is_topmost_window():
		move_forward = false
		move_backward = false
		move_left = false
		move_right = false
		return

	var move_x := 0.0
	var move_y := 0.0

	if Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP) or move_forward:
		move_y += 1.0
	if Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN) or move_backward:
		move_y -= 1.0
	if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT) or move_left:
		move_x -= 1.0
	if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT) or move_right:
		move_x += 1.0

	if move_x == 0.0 and move_y == 0.0:
		return

	var move_dir := Vector2(move_x, move_y).normalized()

	var cam_basis := camera.global_transform.basis
	var fwd := -cam_basis.z
	fwd.y = 0.0
	if fwd.length_squared() > 0.0001:
		fwd = fwd.normalized()
	else:
		fwd = -cam_basis.y
		fwd.y = 0.0
		fwd = fwd.normalized()

	var right := cam_basis.x
	right.y = 0.0
	if right.length_squared() > 0.0001:
		right = right.normalized()
	else:
		right = Vector3(1, 0, 0)

	var pan_speed := distance * 0.8
	if Input.is_key_pressed(KEY_SHIFT):
		pan_speed *= 2.5

	pivot.position += (right * move_dir.x + fwd * move_dir.y) * pan_speed * delta
	update_compass()

func _process(delta: float) -> void:
	if selected_cell_coords.x >= 0 and selected_cell_mesh.material_override != null:
		selection_pulse_time += delta
		var wave: float = 0.5 + 0.5 * sin((selection_pulse_time / 2.0) * TAU - PI * 0.5)
		var factor: float = lerpf(0.65, 1.45, wave)
		(selected_cell_mesh.material_override as StandardMaterial3D).albedo_color = Color(factor, factor, factor, 1.0)

	_handle_keyboard_navigation(delta)
