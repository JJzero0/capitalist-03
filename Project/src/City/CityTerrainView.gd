extends Window

const COMPASS_SCENE := preload("res://UI/Components/Compass.tscn")
const ERODED_TERRAIN_SHADER := preload("res://UI/Shaders/eroded_terrain.gdshader")
const MAX_SCATTERED_TREES := 18000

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
var rivers_mesh_node := Node3D.new()
var trees_mesh_node := Node3D.new()
var show_rivers := true
var show_trees := true
var tree_density := 1.0
var erosion_strength := 1.0
var cached_render_divs := 100
var cell_res_10m := 0
var cell_heights_10m := PackedFloat32Array()
var cell_bump_10m := PackedFloat32Array()
var cell_slope_10m := PackedByteArray()
var cell_dep_10m := PackedByteArray()
var cell_flow_10m := PackedByteArray()
var cell_river_10m := PackedByteArray()
var last_tree_positions := PackedVector3Array()
var last_pine_count := 0
var last_broadleaf_count := 0
var river_tier_image: Image = null
var river_mask_size := 0
var river_mask_bytes := PackedByteArray()
var river_byte_indices := PackedInt32Array()
var selection_mesh := MeshInstance3D.new()
var hover_cell_mesh := MeshInstance3D.new()
var selected_cell_mesh := MeshInstance3D.new()
var _hover_cell_im: ImmediateMesh = null
var _hover_cell_mat: StandardMaterial3D = null
var _selected_cell_im: ImmediateMesh = null
var _selected_cell_mat: StandardMaterial3D = null

var viewport: SubViewport = null
var camera := Camera3D.new()
var pivot := Node3D.new()
var status := Label.new()
var distance := 14000.0
var dragging := false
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
var selection_anchor_coords := Vector2i(-1, -1)
var active_selection_rect := Rect2i()
var committed_selection_image: Image = null
var committed_bytes := PackedByteArray()
var committed_cell_count := 0
var selection_display_image: Image = null
var selection_texture: ImageTexture = null
var selection_shader_mat: ShaderMaterial = null
var selection_mask_size := 0
var committed_has_cells := false
var selected_cell_count := 0
var show_grid := true
var selection_pulse_time: float = 0.0

var move_forward := false
var move_backward := false
var move_left := false
var move_right := false

func _ready() -> void:
	title = "City View · 10m per cell"
	size = Vector2i(1420, 900)
	close_requested.connect(queue_free)
	focus_exited.connect(func(): dragging = false; move_forward = false; move_backward = false; move_left = false; move_right = false)

	var layout := VBoxContainer.new()
	layout.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(layout)

	var help := Label.new()
	help.text = "Right drag: Orbit · Middle drag/Wheel: Zoom · WASD/Arrows: Pan · '0': Center · Click: Add/Toggle · Shift: Add Rect · Esc: Clear"
	help.clip_text = true
	help.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	help.tooltip_text = help.text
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

	var rivers_toggle := CheckBox.new()
	rivers_toggle.text = "Show rivers"
	rivers_toggle.button_pressed = true
	rivers_toggle.toggled.connect(func(pressed: bool):
		show_rivers = pressed
		var mat := _get_terrain_shader_mat()
		if mat != null:
			mat.set_shader_parameter("show_city_rivers", pressed)
			rivers_mesh_node.visible = false
		else:
			rivers_mesh_node.visible = pressed
	)
	controls.add_child(rivers_toggle)

	var trees_toggle := CheckBox.new()
	trees_toggle.text = "Trees"
	trees_toggle.button_pressed = show_trees
	trees_toggle.toggled.connect(func(pressed: bool):
		show_trees = pressed
		trees_mesh_node.visible = pressed
	)
	controls.add_child(trees_toggle)

	var density_spin := SpinBox.new()
	density_spin.min_value = 0.0
	density_spin.max_value = 2.0
	density_spin.step = 0.25
	density_spin.value = tree_density
	density_spin.custom_minimum_size.x = 72
	density_spin.tooltip_text = "Primitive tree scattering density"
	density_spin.value_changed.connect(func(val: float):
		tree_density = val
		rebuild_trees()
	)
	controls.add_child(density_spin)

	status.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	status.clip_text = true
	status.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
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
	world.add_child(rivers_mesh_node)
	world.add_child(trees_mesh_node)
	world.add_child(selection_mesh)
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

func _get_river_portals() -> Array:
	# Portals are baked onto RegionData in the C++ backend at region activation time;
	# resolve_region_portals() in session_main.cpp reads them regardless of whether GlobeWindow is open.
	return []

func rebuild(height_range: float, _portal_retry: bool = false) -> void:
	current_height_range = height_range
	if not is_instance_valid(source) or not source.has_method("get_city_tile_terrain"):
		status.text = "City backend unavailable."
		return

	var portals := _get_river_portals()
	var using_10m := source.has_method("get_city_tile_10m_data")
	tile_data = {}
	if using_10m:
		tile_data = source.call("get_city_tile_10m_data", region_index, tile_id, height_range, portals, erosion_strength)
		if tile_data.is_empty():
			using_10m = false
	if not using_10m:
		tile_data = source.call("get_city_tile_terrain", region_index, tile_id, height_range)
	if tile_data.is_empty():
		status.text = "Tile data unavailable."
		return

	var loaded_tri_id := int(tile_data.get("triangle_id", -1))
	if triangle_id < 0 and loaded_tri_id >= 0:
		triangle_id = loaded_tri_id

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
	triangle_id = loaded_tri_id

	cached_vertices = vertices
	cached_height_factors = height_factors
	cached_render_divs = int(tile_data.get("render_divisions", 100))

	if using_10m:
		cell_res_10m = int(tile_data.get("cell_res", 0))
		cell_heights_10m = tile_data.get("cell_heights_m", PackedFloat32Array())
		cell_bump_10m = tile_data.get("cell_bump", PackedFloat32Array())
		cell_slope_10m = tile_data.get("cell_slope", PackedByteArray())
		cell_dep_10m = tile_data.get("cell_deposition", PackedByteArray())
		cell_flow_10m = tile_data.get("cell_flow", PackedByteArray())
		cell_river_10m = tile_data.get("cell_river_tier", PackedByteArray())
	else:
		cell_res_10m = 0
		cell_heights_10m = PackedFloat32Array()
		cell_bump_10m = PackedFloat32Array()
		cell_slope_10m = PackedByteArray()
		cell_dep_10m = PackedByteArray()
		cell_flow_10m = PackedByteArray()
		cell_river_10m = PackedByteArray()

	# Color vertices using precomputed C++ elevation palette (or GDScript fallback)
	var colors: PackedColorArray = tile_data.get("colors", PackedColorArray())
	if colors.size() != vertices.size():
		colors = PackedColorArray()
		colors.resize(vertices.size())
		for i in vertices.size():
			var hf: float = height_factors[i] if i < height_factors.size() else 0.5
			colors[i] = sample_elevation_color(hf, target_sea_level)

	var uvs: PackedVector2Array = tile_data.get("uvs", PackedVector2Array())
	if uvs.size() != vertices.size():
		var divs := cached_render_divs
		var stride := divs + 1
		uvs = PackedVector2Array()
		uvs.resize(vertices.size())
		var inv_divs := 1.0 / float(divs)
		for j in range(stride):
			var v_frac := float(j) * inv_divs
			var row_offset := j * stride
			for i in range(stride):
				uvs[row_offset + i] = Vector2(float(i) * inv_divs, v_frac)

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_COLOR] = colors
	arrays[Mesh.ARRAY_INDEX] = indices

	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var normal_rgb: PackedByteArray = tile_data.get("normal_rgb", PackedByteArray())
	var erosion_rgba: PackedByteArray = tile_data.get("erosion_rgba", PackedByteArray())
	if using_10m and cell_res_10m >= 64 and normal_rgb.size() == cell_res_10m * cell_res_10m * 3 and erosion_rgba.size() == cell_res_10m * cell_res_10m * 4:
		var n_img := Image.create_from_data(cell_res_10m, cell_res_10m, false, Image.FORMAT_RGB8, normal_rgb)
		n_img.generate_mipmaps()
		var n_tex := ImageTexture.create_from_image(n_img)
		var e_img := Image.create_from_data(cell_res_10m, cell_res_10m, false, Image.FORMAT_RGBA8, erosion_rgba)
		e_img.generate_mipmaps()
		var e_tex := ImageTexture.create_from_image(e_img)
		var smat := ShaderMaterial.new()
		smat.shader = ERODED_TERRAIN_SHADER
		smat.set_shader_parameter("normal_tex", n_tex)
		smat.set_shader_parameter("erosion_tex", e_tex)
		smat.set_shader_parameter("use_normal_map", true)
		smat.set_shader_parameter("use_erosion_shading", true)
		smat.set_shader_parameter("sea_level", target_sea_level)
		smat.set_shader_parameter("strata_scale_m", 32.0)
		smat.set_shader_parameter("erosion_tint_strength", clampf(erosion_strength, 0.0, 1.5))
		smat.set_shader_parameter("river_tint_mode", 1.0)
		mesh.surface_set_material(0, smat)
	else:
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
	rebuild_city_rivers(height_range)
	rebuild_trees()
	_ensure_selection_buffers()
	update_selection_overlay()
	update_selected_cell_mesh()
	update_hover_cell_mesh()

	var field_tag := " · 10m eroded" if using_10m else ""
	title = "City View · %s L2 #%d · Tile %d (%s)%s · 10m grid" % [
		planet_name, triangle_id, tile_id, "5 km edge" if is_edge else "10 km", field_tag
	]
	_update_selection_status()
	update_compass()

func refresh_from_session() -> void:
	if not is_instance_valid(source):
		return
	_update_selection_status()

func _clip_segment_to_rect(p0: Vector2, p1: Vector2, size_m: float) -> Array:
	# Liang-Barsky clipping to [0, size_m] x [0, size_m]
	var dx := p1.x - p0.x
	var dy := p1.y - p0.y
	var t0 := 0.0
	var t1 := 1.0
	var checks := [
		[-dx, p0.x],
		[dx, size_m - p0.x],
		[-dy, p0.y],
		[dy, size_m - p0.y],
	]
	for ch in checks:
		var p: float = ch[0]
		var q: float = ch[1]
		if absf(p) < 1e-8:
			if q < 0.0:
				return []
		else:
			var r := q / p
			if p < 0.0:
				if r > t1:
					return []
				if r > t0:
					t0 = r
			else:
				if r < t0:
					return []
				if r < t1:
					t1 = r
	return [t0, t1]

func _sample_city_surface_pos(u_dist: float, v_dist: float, y_lift: float) -> Vector3:
	if tile_corners.size() < 4:
		return Vector3.ZERO
	var divs := cached_render_divs
	var stride := divs + 1
	var u_frac := clampf(u_dist / maxf(tile_size_m, 1.0), 0.0, 1.0)
	var v_frac := clampf(v_dist / maxf(tile_size_m, 1.0), 0.0, 1.0)
	if cached_vertices.size() == stride * stride:
		var gx_f := u_frac * float(divs)
		var gy_f := v_frac * float(divs)
		var gx := mini(int(gx_f), divs - 1)
		var gy := mini(int(gy_f), divs - 1)
		var fu := gx_f - float(gx)
		var fv := gy_f - float(gy)
		var v00 := cached_vertices[gy * stride + gx]
		var v10 := cached_vertices[gy * stride + gx + 1]
		var v01 := cached_vertices[(gy + 1) * stride + gx]
		var v11 := cached_vertices[(gy + 1) * stride + gx + 1]
		var pos := (1.0 - fv) * ((1.0 - fu) * v00 + fu * v10) + fv * ((1.0 - fu) * v01 + fu * v11)
		pos.y += y_lift
		return pos
	var c0 := tile_corners[0]
	var c1 := tile_corners[1]
	var c2 := tile_corners[2]
	var c3 := tile_corners[3]
	var fb := (c0.lerp(c1, u_frac)).lerp(c3.lerp(c2, u_frac), v_frac)
	fb.y += y_lift
	return fb

func _rasterize_river_capsule(p0: Vector2, p1: Vector2, half_w_m: float, tier: int, max_cells: int, bytes: PackedByteArray) -> int:
	# Rasterizes a clipped river segment [p0->p1] (in meters) into the per-cell river tier byte array.
	var inv_cell := 1.0 / cell_size_m
	var min_x := clampi(int(floor((minf(p0.x, p1.x) - half_w_m) * inv_cell)), 0, max_cells - 1)
	var max_x := clampi(int(floor((maxf(p0.x, p1.x) + half_w_m) * inv_cell)), 0, max_cells - 1)
	var min_y := clampi(int(floor((minf(p0.y, p1.y) - half_w_m) * inv_cell)), 0, max_cells - 1)
	var max_y := clampi(int(floor((maxf(p0.y, p1.y) + half_w_m) * inv_cell)), 0, max_cells - 1)
	var seg := p1 - p0
	var seg_len_sq := seg.length_squared()
	var hw_sq := half_w_m * half_w_m
	var added := 0

	for cy in range(min_y, max_y + 1):
		var py := (float(cy) + 0.5) * cell_size_m
		var row_off := cy * max_cells
		for cx in range(min_x, max_x + 1):
			var px := (float(cx) + 0.5) * cell_size_m
			var pt := Vector2(px, py)
			var dist_sq := 0.0
			if seg_len_sq < 1e-4:
				dist_sq = pt.distance_squared_to(p0)
			else:
				var proj := clampf((pt - p0).dot(seg) / seg_len_sq, 0.0, 1.0)
				dist_sq = pt.distance_squared_to(p0 + seg * proj)
			if dist_sq <= hw_sq:
				var idx := row_off + cx
				if bytes[idx] < tier:
					if bytes[idx] == 0:
						added += 1
					bytes[idx] = tier
	return added

func get_cell_river_tier(cx: int, cy: int) -> int:
	if cx < 0 or cy < 0 or cx >= river_mask_size or cy >= river_mask_size:
		return 0
	var idx := cy * river_mask_size + cx
	if idx < river_mask_bytes.size():
		return int(river_mask_bytes[idx])
	if river_tier_image == null:
		return 0
	return int(round(river_tier_image.get_pixel(cx, cy).r * 255.0))

static func get_river_tier_name(tier: int) -> String:
	match tier:
		1: return "Creek"
		2: return "River"
		3: return "Major River"
		_: return ""

func count_selected_river_cells() -> int:
	if river_byte_indices.is_empty():
		return 0
	var side := selection_mask_size
	if side <= 0:
		return 0
	var has_rect := active_selection_rect.has_area()
	var rx0 := active_selection_rect.position.x
	var ry0 := active_selection_rect.position.y
	var rx1 := rx0 + active_selection_rect.size.x
	var ry1 := ry0 + active_selection_rect.size.y
	var n := committed_bytes.size()
	var total := 0
	if n == side * side:
		for idx in river_byte_indices:
			if idx >= 0 and idx < n:
				if committed_bytes[idx] >= 128:
					total += 1
				elif has_rect:
					var cx := idx % side
					@warning_ignore("integer_division")
					var cy := idx / side
					if cx >= rx0 and cx < rx1 and cy >= ry0 and cy < ry1:
						total += 1
		return total
	if selection_display_image == null:
		return 0
	var sel_bytes := selection_display_image.get_data()
	var sn := sel_bytes.size()
	for idx in river_byte_indices:
		if idx >= 0 and idx < sn and sel_bytes[idx] >= 128:
			total += 1
	return total

func _get_terrain_shader_mat() -> ShaderMaterial:
	if terrain.mesh != null and terrain.mesh.get_surface_count() > 0:
		var m := terrain.mesh.surface_get_material(0)
		if m is ShaderMaterial:
			return m as ShaderMaterial
	return null

func _apply_river_cell_tex_to_terrain() -> void:
	var smat := _get_terrain_shader_mat()
	if smat == null:
		rivers_mesh_node.visible = show_rivers
		return
	# City View uses crisp 10m voxel-like shader rivers ONLY (no floating blue tape!)
	rivers_mesh_node.visible = false
	smat.set_shader_parameter("show_city_rivers", show_rivers)
	if river_tier_image != null and river_mask_size > 0:
		var rtex := ImageTexture.create_from_image(river_tier_image)
		smat.set_shader_parameter("river_cell_tex", rtex)
		smat.set_shader_parameter("use_river_cell_tex", true)
	else:
		smat.set_shader_parameter("use_river_cell_tex", false)

func rebuild_city_rivers(height_range: float) -> void:
	for child in rivers_mesh_node.get_children():
		child.queue_free()
	rivers_mesh_node.visible = show_rivers

	var max_cells := int(tile_size_m / cell_size_m)
	river_mask_size = max_cells
	river_mask_bytes = PackedByteArray()
	river_byte_indices = PackedInt32Array()
	if max_cells > 0:
		river_tier_image = Image.create(max_cells, max_cells, false, Image.FORMAT_L8)
		river_tier_image.fill(Color.BLACK)
		river_mask_bytes.resize(max_cells * max_cells)
	else:
		river_tier_image = null
		return

	if tile_corners.size() < 4 or not is_instance_valid(source) or not source.has_method("get_region_rivers"):
		_apply_river_cell_tex_to_terrain()
		return

	var portals := _get_river_portals()
	var rivers: Array = []
	if cell_res_10m > 0 and source.has_method("get_region_rivers_seated"):
		rivers = source.call("get_region_rivers_seated", region_index, height_range, portals, erosion_strength)
	else:
		rivers = source.call("get_region_rivers", region_index, height_range, portals)
	if rivers.is_empty():
		_apply_river_cell_tex_to_terrain()
		return

	var river_bytes := river_mask_bytes
	var total_river_cells := 0
	var build_fallback_ribbons := (_get_terrain_shader_mat() == null)

	var c0 := tile_corners[0]
	var u_axis := (tile_corners[1] - c0).normalized()
	var v_axis := (tile_corners[3] - c0).normalized()

	var mat_by_tier := {}
	if build_fallback_ribbons:
		var colors := {
			1: Color(0.20, 0.56, 0.80, 0.82),
			2: Color(0.14, 0.50, 0.78, 0.90),
			3: Color(0.12, 0.46, 0.76, 0.96),
		}
		for tier in [1, 2, 3]:
			var mat := StandardMaterial3D.new()
			mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
			mat.albedo_color = colors[tier]
			mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
			mat.cull_mode = BaseMaterial3D.CULL_DISABLED
			mat.render_priority = 3
			mat_by_tier[tier] = mat

	for tier in [1, 2, 3]:
		var verts := PackedVector3Array()
		var y_lift := 1.2 if tier >= 3 else (1.0 if tier == 2 else 0.8)
		# Thicker continuous City View widths so even creeks are solid multi-cell channels (matches RegionTerrainField.h)
		var city_width_m := 130.0 if tier >= 3 else (56.0 if tier == 2 else 28.0)
		var half_w := city_width_m * 0.5
		for r in rivers:
			if not (r is Dictionary) or int(r.get("tier", 1)) != tier:
				continue
			var pts: PackedVector3Array = r.get("points", PackedVector3Array())
			if pts.size() < 2:
				continue
			for i in range(pts.size() - 1):
				var p0 := pts[i]
				var p1 := pts[i + 1]
				var r0 := p0 - c0
				var r1 := p1 - c0
				var uv0 := Vector2(r0.dot(u_axis), r0.dot(v_axis))
				var uv1 := Vector2(r1.dot(u_axis), r1.dot(v_axis))
				var clip := _clip_segment_to_rect(uv0, uv1, tile_size_m)
				if clip.is_empty():
					continue
				var t0: float = clip[0]
				var t1: float = clip[1]
				var c_uv0 := uv0.lerp(uv1, t0)
				var c_uv1 := uv0.lerp(uv1, t1)
				var seg_len := c_uv0.distance_to(c_uv1)
				if seg_len < 0.5:
					continue
				# Write exact per-cell river tier into cell data mask
				total_river_cells += _rasterize_river_capsule(c_uv0, c_uv1, half_w, tier, max_cells, river_bytes)
				if build_fallback_ribbons:
					# Subdivide clipped span so fallback ribbon hugs City View terrain slopes smoothly
					var sub_steps := maxi(1, int(ceil(seg_len / 120.0)))
					for s in range(sub_steps):
						var f0 := float(s) / float(sub_steps)
						var f1 := float(s + 1) / float(sub_steps)
						var s0 := c_uv0.lerp(c_uv1, f0)
						var s1 := c_uv0.lerp(c_uv1, f1)
						var w0 := _sample_city_surface_pos(s0.x, s0.y, y_lift)
						var w1 := _sample_city_surface_pos(s1.x, s1.y, y_lift)
						var dir := w1 - w0
						dir.y = 0.0
						var dlen := dir.length()
						if dlen < 0.001:
							continue
						var side := Vector3(-dir.z / dlen, 0.0, dir.x / dlen) * half_w
						verts.append(w0 - side)
						verts.append(w0 + side)
						verts.append(w1 + side)
						verts.append(w0 - side)
						verts.append(w1 + side)
						verts.append(w1 - side)
		if build_fallback_ribbons and not verts.is_empty():
			var arrays: Array = []
			arrays.resize(Mesh.ARRAY_MAX)
			arrays[Mesh.ARRAY_VERTEX] = verts
			var mesh := ArrayMesh.new()
			mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
			var mi := MeshInstance3D.new()
			mi.mesh = mesh
			mi.material_override = mat_by_tier[tier]
			rivers_mesh_node.add_child(mi)

	# Merge backend carved 10m river cells so shader water & carved terrain always agree with zero gaps
	if cell_res_10m == max_cells and cell_river_10m.size() == river_bytes.size():
		for idx in range(river_bytes.size()):
			var b := cell_river_10m[idx]
			if b > river_bytes[idx]:
				if river_bytes[idx] == 0:
					total_river_cells += 1
				river_bytes[idx] = b

	river_mask_bytes = river_bytes
	if total_river_cells > 0:
		river_tier_image = Image.create_from_data(max_cells, max_cells, false, Image.FORMAT_L8, river_bytes)
		river_byte_indices.resize(total_river_cells)
		var w := 0
		for idx in range(river_bytes.size()):
			if river_bytes[idx] > 0:
				river_byte_indices[w] = idx
				w += 1
	_apply_river_cell_tex_to_terrain()

func _gcd(a: int, b: int) -> int:
	var x := absi(a)
	var y := absi(b)
	while y != 0:
		var t := x % y
		x = y
		y = t
	return x

func _tree_hash01(ix: int, iy: int, salt: int) -> float:
	var h: int = (ix * 374761393 + iy * 668265263 + triangle_id * 1442695041 + tile_id * 2246822519 + salt * 3266489917) & 0x7FFFFFFF
	h = ((h ^ (h >> 13)) * 1274126177) & 0x7FFFFFFF
	h = (h ^ (h >> 16)) & 0x7FFFFFFF
	return float(h) / 2147483647.0

func _forest_patch_noise(x: float, y: float) -> float:
	# Smooth 2D deterministic value noise for natural forest groves & meadows
	var ix := int(floor(x))
	var iy := int(floor(y))
	var fx := x - float(ix)
	var fy := y - float(iy)
	var ux := fx * fx * (3.0 - 2.0 * fx)
	var uy := fy * fy * (3.0 - 2.0 * fy)
	var a := _tree_hash01(ix, iy, 11)
	var b := _tree_hash01(ix + 1, iy, 11)
	var c := _tree_hash01(ix, iy + 1, 11)
	var d := _tree_hash01(ix + 1, iy + 1, 11)
	return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy)

func rebuild_trees() -> void:
	for child in trees_mesh_node.get_children():
		child.queue_free()
	trees_mesh_node.visible = show_trees
	last_tree_positions = PackedVector3Array()
	last_pine_count = 0
	last_broadleaf_count = 0
	if tile_corners.size() < 4 or tree_density <= 0.001:
		return

	var max_cells := int(tile_size_m / cell_size_m)
	if max_cells <= 0:
		return

	var has_10m := (cell_res_10m == max_cells and cell_heights_10m.size() == max_cells * max_cells and cell_bump_10m.size() == max_cells * max_cells)
	var elev_range := maxf(1.0 - target_sea_level, 0.0001)
	var inv_elev_range := 1.0 / elev_range
	var inv_tile_size := 1.0 / tile_size_m
	var inv_255 := 1.0 / 255.0
	var slope_scale := 1.5 * inv_255
	var sea_cutoff := target_sea_level + 0.0004
	var c0 := tile_corners[0]
	var c1 := tile_corners[1]
	var c2 := tile_corners[2]
	var c3 := tile_corners[3]
	var du_x := (c1.x - c0.x) * inv_tile_size
	var du_z := (c1.z - c0.z) * inv_tile_size
	var dv_x := (c3.x - c0.x) * inv_tile_size
	var dv_z := (c3.z - c0.z) * inv_tile_size
	var total_cells := max_cells * max_cells
	var has_river10 := has_10m and cell_river_10m.size() >= total_cells
	var has_river_bytes := river_mask_size == max_cells and river_mask_bytes.size() == total_cells
	var has_river_img := (not has_river_bytes) and river_tier_image != null and river_mask_size == max_cells
	var has_slope := has_10m and cell_slope_10m.size() >= total_cells
	var has_dep := has_10m and cell_dep_10m.size() >= total_cells
	var has_flow := has_10m and cell_flow_10m.size() >= total_cells
	var base_seed: int = triangle_id * 1442695041 + tile_id * 2246822519
	var salt11_seed: int = base_seed + 11 * 3266489917
	var inv_hash_max := 1.0 / 2147483647.0
	var prob_coeff := 0.52 * tree_density
	var inv_650 := 1.0 / 650.0
	var inv_180 := 1.0 / 180.0
	var max_cell_idx := max_cells - 1

	# Scatter evenly across the ENTIRE tile (never stop halfway in row-major order!)
	# Choose a grid stride so the whole tile fits comfortably under MAX_SCATTERED_TREES.
	var stride_cells := 3 if tree_density >= 1.25 else (4 if tree_density >= 0.75 else 5)
	var stride_f := float(stride_cells)
	var trunk_transforms: Array[Transform3D] = []
	var cone_transforms: Array[Transform3D] = []
	var cone_colors: Array[Color] = []
	var sphere_transforms: Array[Transform3D] = []
	var sphere_colors: Array[Color] = []

	var cells_per_row := int(ceil(float(max_cells) / stride_f))
	var total_candidates := cells_per_row * cells_per_row
	# Coprime linear step visits every cell block in pseudo-random order across the ENTIRE tile,
	# so even if MAX_SCATTERED_TREES is ever reached, density thins uniformly instead of making a hard line!
	var prime_step := 1
	for cand in [15485863, 7919, 104729, 31337, 1009, 131]:
		if cand < total_candidates and _gcd(cand, total_candidates) == 1:
			prime_step = cand
			break

	var total_trees := 0
	var start_idx := int(_tree_hash01(triangle_id, tile_id, 99) * float(maxi(1, total_candidates)))
	var flat := start_idx % maxi(1, total_candidates)
	var s_div := cached_render_divs
	var s_stride := s_div + 1
	var has_cached_hf := (not has_10m) and (cached_height_factors.size() == s_stride * s_stride)

	for k in range(total_candidates):
		if total_trees >= MAX_SCATTERED_TREES:
			break
		var gx_b := flat % cells_per_row
		@warning_ignore("integer_division")
		var gy_b := flat / cells_per_row
		flat += prime_step
		if flat >= total_candidates:
			flat -= total_candidates

		var cx := gx_b * stride_cells
		var cy := gy_b * stride_cells
		var h_base_c: int = cx * 374761393 + cy * 668265263 + base_seed
		var h1: int = (h_base_c + 3266489917) & 0x7FFFFFFF
		h1 = ((h1 ^ (h1 >> 13)) * 1274126177) & 0x7FFFFFFF
		h1 = (h1 ^ (h1 >> 16)) & 0x7FFFFFFF
		var h2: int = (h_base_c + 2 * 3266489917) & 0x7FFFFFFF
		h2 = ((h2 ^ (h2 >> 13)) * 1274126177) & 0x7FFFFFFF
		h2 = (h2 ^ (h2 >> 16)) & 0x7FFFFFFF
		var sx := cx + int(float(h1) * inv_hash_max * stride_f)
		if sx > max_cell_idx:
			sx = max_cell_idx
		var sy := cy + int(float(h2) * inv_hash_max * stride_f)
		if sy > max_cell_idx:
			sy = max_cell_idx
		var idx := sy * max_cells + sx

		# Exclude water, river channels, very steep cliffs, and high alpine/snow
		var r_tier := 0
		if has_river10:
			r_tier = int(cell_river_10m[idx])
		if r_tier == 0:
			if has_river_bytes:
				r_tier = int(river_mask_bytes[idx])
			elif has_river_img:
				r_tier = int(round(river_tier_image.get_pixel(sx, sy).r * 255.0))
		if r_tier > 0:
			continue

		var hf := 0.0
		var elev_ratio := 0.0
		var ground_y := 0.0
		var slp := 0.0
		var dep := 0.45
		var flw := 0.25
		var u_m := (float(sx) + 0.5) * cell_size_m
		var v_m := (float(sy) + 0.5) * cell_size_m

		if has_10m:
			hf = cell_bump_10m[idx]
			if hf <= sea_cutoff:
				continue
			if has_slope:
				slp = float(cell_slope_10m[idx]) * slope_scale
				if slp > 0.56:
					continue
			elev_ratio = clampf((hf - target_sea_level) * inv_elev_range, 0.0, 1.0)
			if elev_ratio > 0.62:
				continue
			ground_y = cell_heights_10m[idx]
			if has_dep:
				dep = float(cell_dep_10m[idx]) * inv_255
			if has_flow:
				flw = float(cell_flow_10m[idx]) * inv_255
		else:
			var u_frac := u_m * inv_tile_size
			var v_frac := v_m * inv_tile_size
			if has_cached_hf:
				var gx := clampi(int(u_frac * float(s_div)), 0, s_div - 1)
				var gy := clampi(int(v_frac * float(s_div)), 0, s_div - 1)
				hf = cached_height_factors[gy * s_stride + gx]
			if hf <= sea_cutoff:
				continue
			elev_ratio = clampf((hf - target_sea_level) * inv_elev_range, 0.0, 1.0)
			if elev_ratio > 0.62:
				continue
			ground_y = _sample_city_surface_pos(u_m, v_m, 0.0).y

		# Smooth coastal fade so trees grow sparser & sparser toward the shoreline (no sharp cutoff!)
		var coast_fade := smoothstep(0.0008, 0.014, elev_ratio)

		# Inline 2-octave smooth 2D value noise (exact parity with _forest_patch_noise)
		var nx1 := u_m * inv_650
		var ny1 := v_m * inv_650
		var ix1 := int(floor(nx1))
		var iy1 := int(floor(ny1))
		var fx1 := nx1 - float(ix1)
		var fy1 := ny1 - float(iy1)
		var ux1 := fx1 * fx1 * (3.0 - 2.0 * fx1)
		var uy1 := fy1 * fy1 * (3.0 - 2.0 * fy1)
		var n1x0 := ix1 * 374761393 + salt11_seed
		var n1x1 := (ix1 + 1) * 374761393 + salt11_seed
		var n1y0 := iy1 * 668265263
		var n1y1 := (iy1 + 1) * 668265263
		var ha := (n1x0 + n1y0) & 0x7FFFFFFF; ha = ((ha ^ (ha >> 13)) * 1274126177) & 0x7FFFFFFF; ha = (ha ^ (ha >> 16)) & 0x7FFFFFFF
		var hb := (n1x1 + n1y0) & 0x7FFFFFFF; hb = ((hb ^ (hb >> 13)) * 1274126177) & 0x7FFFFFFF; hb = (hb ^ (hb >> 16)) & 0x7FFFFFFF
		var hc := (n1x0 + n1y1) & 0x7FFFFFFF; hc = ((hc ^ (hc >> 13)) * 1274126177) & 0x7FFFFFFF; hc = (hc ^ (hc >> 16)) & 0x7FFFFFFF
		var hd := (n1x1 + n1y1) & 0x7FFFFFFF; hd = ((hd ^ (hd >> 13)) * 1274126177) & 0x7FFFFFFF; hd = (hd ^ (hd >> 16)) & 0x7FFFFFFF
		var g1 := lerpf(lerpf(float(ha) * inv_hash_max, float(hb) * inv_hash_max, ux1), lerpf(float(hc) * inv_hash_max, float(hd) * inv_hash_max, ux1), uy1)

		var nx2 := u_m * inv_180
		var ny2 := v_m * inv_180
		var ix2 := int(floor(nx2))
		var iy2 := int(floor(ny2))
		var fx2 := nx2 - float(ix2)
		var fy2 := ny2 - float(iy2)
		var ux2 := fx2 * fx2 * (3.0 - 2.0 * fx2)
		var uy2 := fy2 * fy2 * (3.0 - 2.0 * fy2)
		var n2x0 := ix2 * 374761393 + salt11_seed
		var n2x1 := (ix2 + 1) * 374761393 + salt11_seed
		var n2y0 := iy2 * 668265263
		var n2y1 := (iy2 + 1) * 668265263
		var ha2 := (n2x0 + n2y0) & 0x7FFFFFFF; ha2 = ((ha2 ^ (ha2 >> 13)) * 1274126177) & 0x7FFFFFFF; ha2 = (ha2 ^ (ha2 >> 16)) & 0x7FFFFFFF
		var hb2 := (n2x1 + n2y0) & 0x7FFFFFFF; hb2 = ((hb2 ^ (hb2 >> 13)) * 1274126177) & 0x7FFFFFFF; hb2 = (hb2 ^ (hb2 >> 16)) & 0x7FFFFFFF
		var hc2 := (n2x0 + n2y1) & 0x7FFFFFFF; hc2 = ((hc2 ^ (hc2 >> 13)) * 1274126177) & 0x7FFFFFFF; hc2 = (hc2 ^ (hc2 >> 16)) & 0x7FFFFFFF
		var hd2 := (n2x1 + n2y1) & 0x7FFFFFFF; hd2 = ((hd2 ^ (hd2 >> 13)) * 1274126177) & 0x7FFFFFFF; hd2 = (hd2 ^ (hd2 >> 16)) & 0x7FFFFFFF
		var g2 := lerpf(lerpf(float(ha2) * inv_hash_max, float(hb2) * inv_hash_max, ux2), lerpf(float(hc2) * inv_hash_max, float(hd2) * inv_hash_max, ux2), uy2)

		var grove := g1 * 0.65 + g2 * 0.35
		var riparian_boost := smoothstep(0.35, 0.80, flw) * 0.35
		var soil_boost := dep * 0.25
		var alt_fade := 1.0 - smoothstep(0.40, 0.62, elev_ratio)
		var slope_fade := 1.0 - smoothstep(0.28, 0.56, slp)
		var prob := maxf(0.0, grove - 0.32 + riparian_boost + soil_boost) * coast_fade * alt_fade * slope_fade * prob_coeff

		var h_base_s: int = sx * 374761393 + sy * 668265263 + base_seed
		var h3: int = (h_base_s + 3 * 3266489917) & 0x7FFFFFFF
		h3 = ((h3 ^ (h3 >> 13)) * 1274126177) & 0x7FFFFFFF
		h3 = (h3 ^ (h3 >> 16)) & 0x7FFFFFFF
		if float(h3) * inv_hash_max >= prob:
			continue

		# Slight jitter inside the validated 10m cell (never wanders into adjacent river/cliff/ocean cells)
		var h4: int = (h_base_s + 4 * 3266489917) & 0x7FFFFFFF; h4 = ((h4 ^ (h4 >> 13)) * 1274126177) & 0x7FFFFFFF; h4 = (h4 ^ (h4 >> 16)) & 0x7FFFFFFF
		var h5: int = (h_base_s + 5 * 3266489917) & 0x7FFFFFFF; h5 = ((h5 ^ (h5 >> 13)) * 1274126177) & 0x7FFFFFFF; h5 = (h5 ^ (h5 >> 16)) & 0x7FFFFFFF
		var jit_u := (float(h4) * inv_hash_max - 0.5) * cell_size_m * 0.80
		var jit_v := (float(h5) * inv_hash_max - 0.5) * cell_size_m * 0.80
		var world_pos: Vector3
		if has_10m:
			var u_frac := u_m * inv_tile_size
			var v_frac := v_m * inv_tile_size
			var wxz := (c0.lerp(c1, u_frac)).lerp(c3.lerp(c2, u_frac), v_frac)
			world_pos = Vector3(
				wxz.x + jit_u * du_x + jit_v * dv_x,
				ground_y,
				wxz.z + jit_u * du_z + jit_v * dv_z
			)
		else:
			world_pos = _sample_city_surface_pos(u_m + jit_u, v_m + jit_v, 0.0)

		var h6: int = (h_base_s + 6 * 3266489917) & 0x7FFFFFFF; h6 = ((h6 ^ (h6 >> 13)) * 1274126177) & 0x7FFFFFFF; h6 = (h6 ^ (h6 >> 16)) & 0x7FFFFFFF
		var h7: int = (h_base_s + 7 * 3266489917) & 0x7FFFFFFF; h7 = ((h7 ^ (h7 >> 13)) * 1274126177) & 0x7FFFFFFF; h7 = (h7 ^ (h7 >> 16)) & 0x7FFFFFFF
		var h8: int = (h_base_s + 8 * 3266489917) & 0x7FFFFFFF; h8 = ((h8 ^ (h8 >> 13)) * 1274126177) & 0x7FFFFFFF; h8 = (h8 ^ (h8 >> 16)) & 0x7FFFFFFF
		var h9: int = (h_base_s + 9 * 3266489917) & 0x7FFFFFFF; h9 = ((h9 ^ (h9 >> 13)) * 1274126177) & 0x7FFFFFFF; h9 = (h9 ^ (h9 >> 16)) & 0x7FFFFFFF
		var h10: int = (h_base_s + 10 * 3266489917) & 0x7FFFFFFF; h10 = ((h10 ^ (h10 >> 13)) * 1274126177) & 0x7FFFFFFF; h10 = (h10 ^ (h10 >> 16)) & 0x7FFFFFFF

		var coast_scale := lerpf(0.62, 1.0, coast_fade)
		var scale_f := lerpf(0.80, 1.65, float(h6) * inv_hash_max) * coast_scale
		var yaw := float(h7) * inv_hash_max * TAU
		var cos_y := cos(yaw) * scale_f
		var sin_y := sin(yaw) * scale_f
		var bx := Vector3(cos_y, 0.0, -sin_y)
		var bz := Vector3(sin_y, 0.0, cos_y)
		var sink_y := world_pos.y - 0.9 * scale_f
		var trunk_h := 10.0 * scale_f
		var trunk_b := Basis(bx, Vector3(0.0, scale_f, 0.0), bz)
		trunk_transforms.append(Transform3D(trunk_b, Vector3(world_pos.x, sink_y + trunk_h * 0.5, world_pos.z)))
		last_tree_positions.append(world_pos)

		# Conifers (cones) favor higher cooler elevations; broadleaf (spheres) favor valleys & riverbanks
		var pine_prob := smoothstep(0.16, 0.44, elev_ratio) * (1.0 - riparian_boost * 0.6)
		var is_pine := float(h8) * inv_hash_max < pine_prob
		var shade := lerpf(0.78, 1.18, float(h9) * inv_hash_max)
		if is_pine:
			var ch := 16.0 * scale_f
			var cb := Basis(bx, Vector3(0.0, scale_f * lerpf(0.95, 1.30, float(h10) * inv_hash_max), 0.0), bz)
			cone_transforms.append(Transform3D(cb, Vector3(world_pos.x, sink_y + trunk_h * 0.58 + ch * 0.36, world_pos.z)))
			cone_colors.append(Color(0.11 * shade, 0.28 * shade, 0.14 * shade, 1.0))
		else:
			var sr := 4.8 * scale_f
			var sq_y := lerpf(0.78, 1.12, float(h10) * inv_hash_max)
			var sb := Basis(bx, Vector3(0.0, scale_f * sq_y, 0.0), bz)
			var h12: int = (h_base_s + 12 * 3266489917) & 0x7FFFFFFF; h12 = ((h12 ^ (h12 >> 13)) * 1274126177) & 0x7FFFFFFF; h12 = (h12 ^ (h12 >> 16)) & 0x7FFFFFFF
			var warm := float(h12) * inv_hash_max * 0.08
			sphere_transforms.append(Transform3D(sb, Vector3(world_pos.x, sink_y + trunk_h * 0.80 + sr * 0.45 * sq_y, world_pos.z)))
			sphere_colors.append(Color((0.18 + warm) * shade, (0.40 + warm * 0.5) * shade, 0.13 * shade, 1.0))
		total_trees += 1

	if trunk_transforms.is_empty():
		return
	last_pine_count = cone_transforms.size()
	last_broadleaf_count = sphere_transforms.size()

	# 1. Trunks (primitive cylinders)
	var trunk_mesh := CylinderMesh.new()
	trunk_mesh.top_radius = 0.7
	trunk_mesh.bottom_radius = 1.25
	trunk_mesh.height = 10.0
	trunk_mesh.radial_segments = 6
	var trunk_mat := StandardMaterial3D.new()
	trunk_mat.albedo_color = Color(0.32, 0.21, 0.12, 1.0)
	trunk_mat.roughness = 0.95
	trunk_mesh.surface_set_material(0, trunk_mat)
	var trunk_mm := MultiMesh.new()
	trunk_mm.transform_format = MultiMesh.TRANSFORM_3D
	trunk_mm.mesh = trunk_mesh
	trunk_mm.instance_count = trunk_transforms.size()
	for i in trunk_transforms.size():
		trunk_mm.set_instance_transform(i, trunk_transforms[i])
	var trunk_mmi := MultiMeshInstance3D.new()
	trunk_mmi.multimesh = trunk_mm
	trunk_mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	trees_mesh_node.add_child(trunk_mmi)

	# 2. Pine canopies (primitive cones via CylinderMesh top_radius=0)
	if not cone_transforms.is_empty():
		var cone_mesh := CylinderMesh.new()
		cone_mesh.top_radius = 0.0
		cone_mesh.bottom_radius = 4.6
		cone_mesh.height = 16.0
		cone_mesh.radial_segments = 7
		var cone_mat := StandardMaterial3D.new()
		cone_mat.vertex_color_use_as_albedo = true
		cone_mat.roughness = 0.88
		cone_mesh.surface_set_material(0, cone_mat)
		var cone_mm := MultiMesh.new()
		cone_mm.transform_format = MultiMesh.TRANSFORM_3D
		cone_mm.use_colors = true
		cone_mm.mesh = cone_mesh
		cone_mm.instance_count = cone_transforms.size()
		for i in cone_transforms.size():
			cone_mm.set_instance_transform(i, cone_transforms[i])
			cone_mm.set_instance_color(i, cone_colors[i])
		var cone_mmi := MultiMeshInstance3D.new()
		cone_mmi.multimesh = cone_mm
		cone_mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		trees_mesh_node.add_child(cone_mmi)

	# 3. Broadleaf canopies (primitive spheres)
	if not sphere_transforms.is_empty():
		var sphere_mesh := SphereMesh.new()
		sphere_mesh.radius = 4.8
		sphere_mesh.height = 8.4
		sphere_mesh.radial_segments = 8
		sphere_mesh.rings = 5
		var sphere_mat := StandardMaterial3D.new()
		sphere_mat.vertex_color_use_as_albedo = true
		sphere_mat.roughness = 0.86
		sphere_mesh.surface_set_material(0, sphere_mat)
		var sphere_mm := MultiMesh.new()
		sphere_mm.transform_format = MultiMesh.TRANSFORM_3D
		sphere_mm.use_colors = true
		sphere_mm.mesh = sphere_mesh
		sphere_mm.instance_count = sphere_transforms.size()
		for i in sphere_transforms.size():
			sphere_mm.set_instance_transform(i, sphere_transforms[i])
			sphere_mm.set_instance_color(i, sphere_colors[i])
		var sphere_mmi := MultiMeshInstance3D.new()
		sphere_mmi.multimesh = sphere_mm
		sphere_mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		trees_mesh_node.add_child(sphere_mmi)

func _rect_from_corners(a: Vector2i, b: Vector2i) -> Rect2i:
	var min_x := mini(a.x, b.x)
	var min_y := mini(a.y, b.y)
	var max_x := maxi(a.x, b.x)
	var max_y := maxi(a.y, b.y)
	return Rect2i(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)

func _ensure_selection_buffers() -> void:
	var max_cells := int(tile_size_m / cell_size_m)
	if max_cells <= 0:
		return
	if selection_mask_size != max_cells or committed_selection_image == null or selection_display_image == null:
		selection_mask_size = max_cells
		committed_selection_image = Image.create(max_cells, max_cells, false, Image.FORMAT_L8)
		committed_selection_image.fill(Color.BLACK)
		committed_bytes = PackedByteArray()
		committed_bytes.resize(max_cells * max_cells)
		committed_cell_count = 0
		selection_display_image = Image.create(max_cells, max_cells, false, Image.FORMAT_L8)
		selection_display_image.fill(Color.BLACK)
		selection_texture = ImageTexture.create_from_image(selection_display_image)
		active_selection_rect = Rect2i()
		committed_has_cells = false
		selected_cell_count = 0
		selected_cell_coords = Vector2i(-1, -1)
		selection_anchor_coords = Vector2i(-1, -1)

	if terrain.mesh != null:
		var mat := _get_or_create_selection_material()
		mat.set_shader_parameter("cells_per_side", float(max_cells))
		mat.set_shader_parameter("selection_tex", selection_texture)
		selection_mesh.mesh = terrain.mesh
		selection_mesh.material_override = mat
	else:
		selection_mesh.mesh = null

func _get_or_create_selection_material() -> ShaderMaterial:
	if selection_shader_mat != null:
		return selection_shader_mat

	var shader := Shader.new()
	shader.code = """
shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, blend_mix;

uniform sampler2D selection_tex : filter_nearest, repeat_disable;
uniform float cells_per_side = 1000.0;
uniform vec4 fill_color : source_color = vec4(0.24, 0.72, 1.0, 0.24);
uniform vec4 border_color : source_color = vec4(0.45, 0.88, 1.0, 0.92);

void vertex() {
	VERTEX += NORMAL * 0.60;
}

float is_cell_selected(ivec2 c, int side) {
	if (c.x < 0 || c.y < 0 || c.x >= side || c.y >= side) {
		return 0.0;
	}
	return texelFetch(selection_tex, c, 0).r;
}

void fragment() {
	int side = int(cells_per_side + 0.5);
	vec2 uv_cells = UV * cells_per_side;
	ivec2 cell = clamp(ivec2(floor(uv_cells)), ivec2(0), ivec2(side - 1));
	if (is_cell_selected(cell, side) < 0.5) {
		discard;
	}

	vec2 frac = uv_cells - vec2(cell);
	vec2 fw = max(fwidth(uv_cells), vec2(0.0001));
	float edge_px = 1.6;
	float edge = 0.0;
	if (is_cell_selected(cell + ivec2(-1, 0), side) < 0.5) {
		edge = max(edge, 1.0 - smoothstep(0.0, fw.x * edge_px, frac.x));
	}
	if (is_cell_selected(cell + ivec2(1, 0), side) < 0.5) {
		edge = max(edge, 1.0 - smoothstep(0.0, fw.x * edge_px, 1.0 - frac.x));
	}
	if (is_cell_selected(cell + ivec2(0, -1), side) < 0.5) {
		edge = max(edge, 1.0 - smoothstep(0.0, fw.y * edge_px, frac.y));
	}
	if (is_cell_selected(cell + ivec2(0, 1), side) < 0.5) {
		edge = max(edge, 1.0 - smoothstep(0.0, fw.y * edge_px, 1.0 - frac.y));
	}

	ALBEDO = mix(fill_color.rgb, border_color.rgb, edge);
	ALPHA = mix(fill_color.a, border_color.a, edge);
}
"""
	selection_shader_mat = ShaderMaterial.new()
	selection_shader_mat.shader = shader
	selection_shader_mat.render_priority = 4
	return selection_shader_mat

func _commit_active_rect() -> void:
	if committed_selection_image == null or not active_selection_rect.has_area():
		return
	committed_selection_image.fill_rect(active_selection_rect, Color.WHITE)
	var side := selection_mask_size
	if side > 0 and committed_bytes.size() == side * side:
		var rx0 := maxi(0, active_selection_rect.position.x)
		var ry0 := maxi(0, active_selection_rect.position.y)
		var rx1 := mini(side, active_selection_rect.position.x + active_selection_rect.size.x)
		var ry1 := mini(side, active_selection_rect.position.y + active_selection_rect.size.y)
		for cy in range(ry0, ry1):
			var row_off := cy * side
			for cx in range(rx0, rx1):
				var idx := row_off + cx
				if committed_bytes[idx] == 0:
					committed_bytes[idx] = 255
					committed_cell_count += 1
	committed_has_cells = committed_cell_count > 0
	active_selection_rect = Rect2i()

func update_selection_overlay() -> void:
	if committed_selection_image == null or selection_display_image == null or selection_texture == null:
		selection_mesh.visible = false
		return

	selection_display_image.copy_from(committed_selection_image)
	if active_selection_rect.has_area():
		selection_display_image.fill_rect(active_selection_rect, Color.WHITE)

	if not committed_has_cells and not active_selection_rect.has_area():
		selected_cell_count = 0
		selection_mesh.visible = false
		return

	if not committed_has_cells:
		selected_cell_count = active_selection_rect.size.x * active_selection_rect.size.y
	elif not active_selection_rect.has_area():
		selected_cell_count = committed_cell_count
		if selected_cell_count == 0:
			committed_has_cells = false
			selection_mesh.visible = false
			return
	else:
		var side := selection_mask_size
		var extra := 0
		if side > 0 and committed_bytes.size() == side * side:
			var rx0 := maxi(0, active_selection_rect.position.x)
			var ry0 := maxi(0, active_selection_rect.position.y)
			var rx1 := mini(side, active_selection_rect.position.x + active_selection_rect.size.x)
			var ry1 := mini(side, active_selection_rect.position.y + active_selection_rect.size.y)
			for cy in range(ry0, ry1):
				var row_off := cy * side
				for cx in range(rx0, rx1):
					if committed_bytes[row_off + cx] == 0:
						extra += 1
			selected_cell_count = committed_cell_count + extra
		else:
			selected_cell_count = selection_display_image.get_data().count(255)
		if selected_cell_count == 0:
			committed_has_cells = false
			selection_mesh.visible = false
			return

	selection_texture.update(selection_display_image)
	selection_mesh.visible = terrain.mesh != null

func is_cell_selected(cx: int, cy: int) -> bool:
	if cx < 0 or cy < 0 or cx >= selection_mask_size or cy >= selection_mask_size:
		return false
	if active_selection_rect.has_area() and active_selection_rect.has_point(Vector2i(cx, cy)):
		return true
	var idx := cy * selection_mask_size + cx
	if idx < committed_bytes.size():
		return committed_bytes[idx] >= 128
	if selection_display_image == null:
		return false
	return selection_display_image.get_pixel(cx, cy).r > 0.5

func clear_cell_selection() -> void:
	_ensure_selection_buffers()
	committed_selection_image.fill(Color.BLACK)
	committed_bytes.fill(0)
	committed_cell_count = 0
	committed_has_cells = false
	active_selection_rect = Rect2i()
	selected_cell_count = 0
	selected_cell_coords = Vector2i(-1, -1)
	selection_anchor_coords = Vector2i(-1, -1)
	update_selection_overlay()
	update_selected_cell_mesh()
	update_hover_cell_mesh()
	_update_selection_status()

func apply_cell_selection(hit: Vector2i, shift_pressed: bool) -> void:
	_ensure_selection_buffers()
	if hit.x < 0 or hit.y < 0 or hit.x >= selection_mask_size or hit.y >= selection_mask_size:
		return

	if shift_pressed and selection_anchor_coords.x >= 0:
		# Always additive (no Ctrl needed): keeps committed selections and updates active rectangle from anchor.
		active_selection_rect = _rect_from_corners(selection_anchor_coords, hit)
		selected_cell_coords = hit
	else:
		# Default multi-select toggle (no Ctrl needed).
		_commit_active_rect()
		var idx := hit.y * selection_mask_size + hit.x
		var was_selected := (committed_bytes[idx] >= 128) if idx < committed_bytes.size() else (committed_selection_image.get_pixel(hit.x, hit.y).r > 0.5)
		if was_selected:
			committed_selection_image.set_pixel(hit.x, hit.y, Color.BLACK)
			if idx < committed_bytes.size() and committed_bytes[idx] != 0:
				committed_bytes[idx] = 0
				committed_cell_count = maxi(0, committed_cell_count - 1)
				committed_has_cells = committed_cell_count > 0
			if selected_cell_coords == hit:
				selected_cell_coords = Vector2i(-1, -1)
		else:
			active_selection_rect = Rect2i(hit, Vector2i.ONE)
			selection_anchor_coords = hit
			selected_cell_coords = hit

	update_selection_overlay()
	if selected_cell_count == 0:
		selected_cell_coords = Vector2i(-1, -1)
		selection_anchor_coords = Vector2i(-1, -1)
	update_selected_cell_mesh()
	update_hover_cell_mesh()
	_update_selection_status()

func _update_selection_status() -> void:
	var date_str := ""
	if is_instance_valid(source) and source.has_method("get_game_date_text"):
		date_str = str(source.call("get_game_date_text"))
	var prefix := ("  [%s] · " % date_str) if not date_str.is_empty() else "  "

	if selected_cell_count > 1:
		var sel_river_cnt := count_selected_river_cells()
		var river_cnt_tag := (" (%d river)" % sel_river_cnt) if sel_river_cnt > 0 else ""
		if selected_cell_coords.x >= 0:
			var s := get_cell_sample(selected_cell_coords.x, selected_cell_coords.y)
			var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
			var biome_str: String = str(s.get("biome", ""))
			var r_tier := int(s.get("river_tier", 0))
			var r_tag := (" · %s" % get_river_tier_name(r_tier)) if r_tier > 0 else ""
			status.text = "%sTile #%d · %d cells selected%s · Active (%d, %d) · %s · %s%s" % [
				prefix, tile_id, selected_cell_count, river_cnt_tag, selected_cell_coords.x, selected_cell_coords.y, elev_str, biome_str, r_tag
			]
		else:
			status.text = "%sTile #%d · %d cells selected%s" % [prefix, tile_id, selected_cell_count, river_cnt_tag]
	elif selected_cell_coords.x >= 0:
		var s := get_cell_sample(selected_cell_coords.x, selected_cell_coords.y)
		var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
		var biome_str: String = str(s.get("biome", ""))
		var r_tier := int(s.get("river_tier", 0))
		var r_tag := (" · %s" % get_river_tier_name(r_tier)) if r_tier > 0 else ""
		status.text = "%sTile #%d · Cell (%d, %d) · Elevation: %s · %s%s" % [
			prefix, tile_id, selected_cell_coords.x, selected_cell_coords.y, elev_str, biome_str, r_tag
		]
	else:
		status.text = "%sTile #%d · Area: %.0f km² · Datum: %.5f · 10m resolution (%d cells/side)" % [
			prefix, tile_id, (tile_size_m / 1000.0) * (tile_size_m / 1000.0), target_sea_level, int(tile_size_m / cell_size_m)
		]
	status.tooltip_text = status.text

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

	var divs := cached_render_divs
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

	var hf := 0.0
	var elev_m := 0.0
	var slp := 0.0
	var dep := 0.0
	var flw := 0.0
	var r_tier := get_cell_river_tier(cell_x, cell_y)

	# Prefer exact 10m cell data pulled straight from the underlying ErodedRegionField
	if cell_res_10m == max_cells and cell_bump_10m.size() == max_cells * max_cells:
		var idx := cell_y * max_cells + cell_x
		hf = cell_bump_10m[idx]
		elev_m = (hf - target_sea_level) * current_height_range
		if idx < cell_slope_10m.size():
			slp = float(cell_slope_10m[idx]) / 255.0 * 1.5
		if idx < cell_dep_10m.size():
			dep = float(cell_dep_10m[idx]) / 255.0
		if idx < cell_flow_10m.size():
			flw = float(cell_flow_10m[idx]) / 255.0
		if r_tier == 0 and idx < cell_river_10m.size():
			r_tier = int(cell_river_10m[idx])
	else:
		var divs := cached_render_divs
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
		hf = (1.0 - v) * ((1.0 - u) * h00 + u * h10) + v * ((1.0 - u) * h01 + u * h11)
		elev_m = (hf - target_sea_level) * current_height_range

	var biome := get_biome_name(hf, target_sea_level)
	return {
		"height_factor": hf,
		"elevation_m": elev_m,
		"biome": biome,
		"slope": slp,
		"deposition": dep,
		"flow": flw,
		"river_tier": r_tier,
		"river_name": get_river_tier_name(r_tier)
	}

func update_hover_cell_mesh() -> void:
	if hovered_cell_coords.x < 0 or hovered_cell_coords == selected_cell_coords:
		hover_cell_mesh.visible = false
		return

	var corners := get_cell_corners(hovered_cell_coords.x, hovered_cell_coords.y)
	if corners.size() < 4:
		hover_cell_mesh.visible = false
		return

	if _hover_cell_im == null:
		_hover_cell_im = ImmediateMesh.new()
		_hover_cell_mat = StandardMaterial3D.new()
		_hover_cell_mat.albedo_color = Color(0.35, 0.85, 1.0, 0.90)
		_hover_cell_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		_hover_cell_mat.no_depth_test = true
		_hover_cell_mat.render_priority = 5
		hover_cell_mesh.mesh = _hover_cell_im
		hover_cell_mesh.material_override = _hover_cell_mat
	else:
		_hover_cell_im.clear_surfaces()

	var lift := Vector3(0, 1.0, 0)
	_hover_cell_im.surface_begin(Mesh.PRIMITIVE_LINES)
	for i in range(4):
		_hover_cell_im.surface_add_vertex(corners[i] + lift)
		_hover_cell_im.surface_add_vertex(corners[(i + 1) % 4] + lift)
	_hover_cell_im.surface_end()
	hover_cell_mesh.mesh = _hover_cell_im
	hover_cell_mesh.visible = true

func update_selected_cell_mesh() -> void:
	if selected_cell_coords.x < 0:
		selected_cell_mesh.visible = false
		return

	var corners := get_cell_corners(selected_cell_coords.x, selected_cell_coords.y)
	if corners.size() < 4:
		selected_cell_mesh.visible = false
		return

	if _selected_cell_im == null:
		_selected_cell_im = ImmediateMesh.new()
		_selected_cell_mat = StandardMaterial3D.new()
		_selected_cell_mat.albedo_color = Color.WHITE
		_selected_cell_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		_selected_cell_mat.no_depth_test = true
		_selected_cell_mat.render_priority = 10
		selected_cell_mesh.mesh = _selected_cell_im
		selected_cell_mesh.material_override = _selected_cell_mat
	else:
		_selected_cell_im.clear_surfaces()

	var lift := Vector3(0, 1.2, 0)
	_selected_cell_im.surface_begin(Mesh.PRIMITIVE_LINES)
	for i in range(4):
		_selected_cell_im.surface_add_vertex(corners[i] + lift)
		_selected_cell_im.surface_add_vertex(corners[(i + 1) % 4] + lift)
	_selected_cell_im.surface_end()
	selected_cell_mesh.mesh = _selected_cell_im
	selected_cell_mesh.visible = true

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
		if event.button_index == MOUSE_BUTTON_LEFT and event.pressed:
			var hit := get_cell_at_mouse(event.position)
			if hit.x >= 0:
				var shift_down: bool = event.shift_pressed or Input.is_key_pressed(KEY_SHIFT)
				apply_cell_selection(hit, shift_down)

		if event.button_index == MOUSE_BUTTON_RIGHT:
			dragging = event.pressed

		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = maxf(100.0, distance * 0.82)
			camera.position = Vector3(0, 0, distance)
			update_compass()
		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = minf(80000.0, distance / 0.82)
			camera.position = Vector3(0, 0, distance)
			update_compass()

	if event is InputEventMouseMotion:
		# Right drag: Orbit
		if (event.button_mask & MOUSE_BUTTON_MASK_RIGHT) != 0 and dragging:
			pivot.rotation.y -= event.relative.x * 0.006
			pivot.rotation.x = clampf(pivot.rotation.x - event.relative.y * 0.006, -1.5, -0.05)
			update_compass()
		# Middle drag: Zoom
		elif (event.button_mask & MOUSE_BUTTON_MASK_MIDDLE) != 0:
			distance = clampf(distance * exp(event.relative.y * 0.008), 100.0, 80000.0)
			camera.position = Vector3(0, 0, distance)
			update_compass()
		elif not dragging:
			var hit := get_cell_at_mouse(event.position)
			if hit != hovered_cell_coords:
				hovered_cell_coords = hit
				update_hover_cell_mesh()
				if hit.x >= 0 and selected_cell_count == 0:
					var s := get_cell_sample(hit.x, hit.y)
					var elev_str := "%+.0f m" % float(s.get("elevation_m", 0.0))
					var biome_str: String = str(s.get("biome", ""))
					var r_tier := int(s.get("river_tier", 0))
					var r_tag := (" · %s" % get_river_tier_name(r_tier)) if r_tier > 0 else ""
					status.text = "  Tile #%d · Hover Cell (%d, %d) · %s · %s%s" % [
						tile_id, hit.x, hit.y, elev_str, biome_str, r_tag
					]
					status.tooltip_text = status.text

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
			elif key_event.keycode == KEY_ESCAPE:
				clear_cell_selection()
				handled = true
		if handled:
			get_viewport().set_input_as_handled()

func centralize_view() -> void:
	pivot.position = tile_center
	update_compass()

func _handle_keyboard_navigation(delta: float) -> void:
	var move_x := 0.0
	var move_y := 0.0

	if move_forward or Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP):
		move_y += 1.0
	if move_backward or Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN):
		move_y -= 1.0
	if move_left or Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT):
		move_x -= 1.0
	if move_right or Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT):
		move_x += 1.0

	if move_x == 0.0 and move_y == 0.0:
		return

	if not is_topmost_window():
		move_forward = false
		move_backward = false
		move_left = false
		move_right = false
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
