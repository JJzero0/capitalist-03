extends Window

const COMPASS_SCENE := preload("res://UI/Components/Compass.tscn")
const CITY_TERRAIN_VIEW := preload("res://src/City/CityTerrainView.gd")
const ERODED_TERRAIN_SHADER := preload("res://UI/Shaders/eroded_terrain.gdshader")

# Planetary Surface Elevation Palette (matches planet_surface.gdshader exactly)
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

var source: Node
var region_index := -1
var terrain := MeshInstance3D.new()
var rivers_mesh_node := Node3D.new()
var show_rivers := true
var show_erosion := true
var erosion_strength := 1.0
var corner_labels_node := Node3D.new()
var base_edge_mesh := MeshInstance3D.new()
var city_grid_mesh := MeshInstance3D.new()
var active_city_tiles_mesh := MeshInstance3D.new()
var hover_tile_mesh := MeshInstance3D.new()
var selected_tile_mesh := MeshInstance3D.new()
var _hover_tile_im: ImmediateMesh = null
var _hover_tile_mat: StandardMaterial3D = null
var _selected_tile_im: ImmediateMesh = null
var _selected_tile_mat: StandardMaterial3D = null
var camera := Camera3D.new()
var pivot := Node3D.new()
var status := Label.new()
var distance := 160000.0
var dragging := false
var north_direction := Vector3(0, 0, -1)
var compass_widget: Control

var city_tiles: Array = []
var hovered_tile_index := -1
var selected_tile_index := -1
var selection_pulse_time: float = 0.0
var activation_dialog: ConfirmationDialog
var current_dialog_tile: Dictionary = {}
var current_triangle_id := -1
var current_body_name := ""
var current_height_range: float = 10000.0
var base_edge_dialog: ConfirmationDialog
var choose_base_edge_btn := Button.new()
var base_edge_val_label := Label.new()
var status_suffix := Label.new()

var move_forward := false
var move_backward := false
var move_left := false
var move_right := false

func _ready() -> void:
	title = "Activated region terrain"
	size = Vector2i(1420, 900)
	close_requested.connect(queue_free)
	focus_exited.connect(func(): dragging = false; move_forward = false; move_backward = false; move_left = false; move_right = false)

	activation_dialog = ConfirmationDialog.new()
	activation_dialog.title = "Activate city tile"
	activation_dialog.ok_button_text = "Yes"
	activation_dialog.cancel_button_text = "Cancel"
	activation_dialog.confirmed.connect(_on_activation_confirmed)
	add_child(activation_dialog)

	var layout := VBoxContainer.new()
	layout.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(layout)
	var help := Label.new()
	help.text = "Right drag: Orbit · Middle drag/Wheel: Zoom · WASD/Arrows: Pan · '0': Center on region/tile · Click: Select · Double click: Activate"
	layout.add_child(help)
	var controls := HBoxContainer.new()
	controls.add_theme_constant_override("separation", 6)
	layout.add_child(controls)
	var caption := Label.new()
	caption.text = "Bump range (metres):"
	controls.add_child(caption)
	var height := SpinBox.new()
	height.min_value = 0
	height.max_value = 100000
	height.step = 1000
	height.value = 10000
	height.custom_minimum_size.x = 160
	controls.add_child(height)
	height.value_changed.connect(func(value: float):
		current_height_range = value
		rebuild(value)
	)
	var rivers_toggle := CheckBox.new()
	rivers_toggle.text = "Show rivers"
	rivers_toggle.button_pressed = true
	rivers_toggle.toggled.connect(func(pressed: bool):
		show_rivers = pressed
		rivers_mesh_node.visible = pressed
	)
	controls.add_child(rivers_toggle)
	var erosion_toggle := CheckBox.new()
	erosion_toggle.text = "Erosion"
	erosion_toggle.button_pressed = show_erosion
	erosion_toggle.toggled.connect(func(pressed: bool):
		show_erosion = pressed
		rebuild(current_height_range)
	)
	controls.add_child(erosion_toggle)
	var erosion_spin := SpinBox.new()
	erosion_spin.min_value = 0.0
	erosion_spin.max_value = 2.0
	erosion_spin.step = 0.25
	erosion_spin.value = erosion_strength
	erosion_spin.custom_minimum_size.x = 76
	erosion_spin.tooltip_text = "Hydraulic erosion & gully strength"
	erosion_spin.value_changed.connect(func(value: float):
		erosion_strength = value
		if show_erosion:
			rebuild(current_height_range)
	)
	controls.add_child(erosion_spin)
	controls.add_child(status)

	choose_base_edge_btn.text = "Choose"
	choose_base_edge_btn.custom_minimum_size = Vector2(70, 24)
	choose_base_edge_btn.visible = false
	choose_base_edge_btn.pressed.connect(_open_base_edge_popup)
	controls.add_child(choose_base_edge_btn)

	base_edge_val_label.visible = false
	controls.add_child(base_edge_val_label)

	controls.add_child(status_suffix)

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

	var viewport := SubViewport.new()
	viewport.own_world_3d = true
	viewport.use_hdr_2d = true
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	container.add_child(viewport)
	var world := Node3D.new()
	viewport.add_child(world)
	world.add_child(terrain)
	world.add_child(rivers_mesh_node)
	world.add_child(corner_labels_node)
	world.add_child(base_edge_mesh)
	world.add_child(city_grid_mesh)
	world.add_child(active_city_tiles_mesh)
	world.add_child(hover_tile_mesh)
	world.add_child(selected_tile_mesh)
	world.add_child(pivot)
	pivot.add_child(camera)
	camera.near = 10
	camera.far = 2000000
	camera.current = true
	pivot.rotation_degrees = Vector3(-55, 20, 0)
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
	status.text = "  Generating terrain…"
	call_deferred("rebuild", height.value)

func _get_river_portals() -> Array:
	# Portals are baked onto RegionData in the C++ backend at region activation time;
	# resolve_region_portals() in session_main.cpp reads them regardless of whether GlobeWindow is open.
	return []

func rebuild(height_range: float, _portal_retry: bool = false) -> void:
	current_height_range = height_range
	if not is_instance_valid(source):
		status.text = "Session backend unavailable."
		choose_base_edge_btn.visible = false
		base_edge_val_label.visible = false
		status_suffix.text = ""
		return

	var portals := _get_river_portals()
	var using_eroded := show_erosion and source.has_method("get_region_terrain_eroded")
	var data: Dictionary = {}
	if using_eroded:
		data = source.call("get_region_terrain_eroded", region_index, height_range, portals, erosion_strength)
		if data.is_empty():
			using_eroded = false
	if not using_eroded:
		data = source.call("get_region_terrain", region_index, height_range)
	if data.is_empty():
		status.text = "Terrain data unavailable."
		choose_base_edge_btn.visible = false
		base_edge_val_label.visible = false
		status_suffix.text = ""
		return

	var loaded_tri_id := int(data.get("triangle_id", -1))
	if current_triangle_id < 0 and loaded_tri_id >= 0:
		current_triangle_id = loaded_tri_id

	var vertices: PackedVector3Array = data.vertices
	var indices: PackedInt32Array = data.indices
	var height_factors: PackedFloat32Array = data.height_factors
	var normals: PackedVector3Array = data.get("normals", PackedVector3Array())
	var uvs: PackedVector2Array = data.get("uvs", PackedVector2Array())
	var colors: PackedColorArray = data.get("colors", PackedColorArray())

	var target_sea_level: float = float(data.get("sea_level", 0.559))
	if normals.size() != vertices.size():
		normals.resize(vertices.size())
		for i in range(0, indices.size(), 3):
			var a := indices[i]
			var b := indices[i+1]
			var c := indices[i+2]
			var normal := (vertices[c]-vertices[a]).cross(vertices[b]-vertices[a])
			normals[a] += normal
			normals[b] += normal
			normals[c] += normal
		for i in normals.size():
			normals[i] = normals[i].normalized()
	if colors.size() != vertices.size():
		colors = PackedColorArray()
		colors.resize(vertices.size())
		for i in vertices.size():
			var height_factor := height_factors[i]
			colors[i] = sample_elevation_color(height_factor, target_sea_level)

	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_COLOR] = colors
	if uvs.size() == vertices.size():
		arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)

	var map_res := int(data.get("map_res", 0))
	var normal_rgb: PackedByteArray = data.get("normal_rgb", PackedByteArray())
	var erosion_rgba: PackedByteArray = data.get("erosion_rgba", PackedByteArray())
	if using_eroded and map_res >= 64 and normal_rgb.size() == map_res * map_res * 3 and erosion_rgba.size() == map_res * map_res * 4:
		var n_img := Image.create_from_data(map_res, map_res, false, Image.FORMAT_RGB8, normal_rgb)
		n_img.generate_mipmaps()
		var n_tex := ImageTexture.create_from_image(n_img)
		var e_img := Image.create_from_data(map_res, map_res, false, Image.FORMAT_RGBA8, erosion_rgba)
		e_img.generate_mipmaps()
		var e_tex := ImageTexture.create_from_image(e_img)
		var smat := ShaderMaterial.new()
		smat.shader = ERODED_TERRAIN_SHADER
		smat.set_shader_parameter("normal_tex", n_tex)
		smat.set_shader_parameter("erosion_tex", e_tex)
		smat.set_shader_parameter("use_normal_map", true)
		smat.set_shader_parameter("use_erosion_shading", true)
		smat.set_shader_parameter("sea_level", target_sea_level)
		smat.set_shader_parameter("strata_scale_m", 65.0)
		smat.set_shader_parameter("erosion_tint_strength", clampf(erosion_strength, 0.0, 1.5))
		smat.set_shader_parameter("river_tint_mode", 0.0)
		mesh.surface_set_material(0, smat)
	else:
		var material := StandardMaterial3D.new()
		material.vertex_color_use_as_albedo = true
		material.roughness = 0.82
		material.metallic_specular = 0.35
		mesh.surface_set_material(0, material)
	terrain.mesh = mesh

	# Rebuild corner letters and base edge line
	for child in corner_labels_node.get_children():
		child.queue_free()
	base_edge_mesh.mesh = null

	var corner_a: Vector3 = data.get("corner_a", Vector3.ZERO)
	var corner_b: Vector3 = data.get("corner_b", Vector3.ZERO)
	var corner_c: Vector3 = data.get("corner_c", Vector3.ZERO)
	north_direction = data.get("north_direction", Vector3(0, 0, -1))
	var base_edge_index: int = int(data.get("base_edge_index", -1))
	var base_edge_name: String = str(data.get("base_edge_name", ""))
	if base_edge_name.is_empty():
		base_edge_name = "Unchosen"

	var centroid := (corner_a + corner_b + corner_c) / 3.0
	var corners := [
		{"letter": "A", "pos": corner_a},
		{"letter": "B", "pos": corner_b},
		{"letter": "C", "pos": corner_c}
	]

	for c in corners:
		var corner_pos: Vector3 = c["pos"]
		var dir := (corner_pos - centroid).normalized()
		# Placed strictly on the outer part of the corners: a little further outward past the vertex
		var label_pos := corner_pos + dir * 6500.0
		label_pos.y += 1500.0

		var lbl := Label3D.new()
		lbl.text = c["letter"]
		lbl.billboard = BaseMaterial3D.BILLBOARD_ENABLED
		lbl.no_depth_test = true
		lbl.fixed_size = true
		lbl.pixel_size = 0.005
		lbl.font_size = 14
		lbl.outline_size = 3
		lbl.outline_modulate = Color(0.0, 0.0, 0.0, 0.85)
		lbl.modulate = Color(0.78, 0.84, 0.92, 0.85)
		lbl.position = label_pos
		corner_labels_node.add_child(lbl)

	# If base edge is selected, draw subtle line along that edge (no glow)
	if base_edge_index >= 0:
		var p1 := Vector3.ZERO
		var p2 := Vector3.ZERO
		if base_edge_index == 0:
			p1 = corner_a
			p2 = corner_b
		elif base_edge_index == 1:
			p1 = corner_b
			p2 = corner_c
		elif base_edge_index == 2:
			p1 = corner_c
			p2 = corner_a

		var edge_line := ImmediateMesh.new()
		edge_line.surface_begin(Mesh.PRIMITIVE_LINES)
		edge_line.surface_add_vertex(p1 + Vector3(0, 600, 0))
		edge_line.surface_add_vertex(p2 + Vector3(0, 600, 0))
		edge_line.surface_end()

		var line_mat := StandardMaterial3D.new()
		line_mat.albedo_color = Color(0.35, 0.55, 0.75, 0.8)
		line_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		line_mat.no_depth_test = true
		line_mat.render_priority = 1
		base_edge_mesh.mesh = edge_line
		base_edge_mesh.material_override = line_mat

		current_triangle_id = int(data.get("triangle_id", -1))
		current_body_name = str(data.get("body_name", ""))

		# Load city tiles from backend
		if is_instance_valid(source) and source.has_method("get_region_city_tiles"):
			city_tiles = source.call("get_region_city_tiles", region_index, height_range)
		else:
			city_tiles = []
		rebuild_city_grid_mesh()
		update_selected_tile_mesh()
		update_hover_tile_mesh()
	else:
		city_tiles = []
		city_grid_mesh.mesh = null
		active_city_tiles_mesh.mesh = null
		hover_tile_mesh.mesh = null
		selected_tile_mesh.mesh = null

	status.text = "  %s / L2 %d · Base: " % [current_body_name, current_triangle_id]
	if base_edge_index >= 0:
		choose_base_edge_btn.visible = false
		base_edge_val_label.visible = true
		base_edge_val_label.text = base_edge_name if not base_edge_name.is_empty() else "Chosen"
	else:
		choose_base_edge_btn.visible = true
		base_edge_val_label.visible = false

	var edge_cells := int(data.get("edge_cells_10m", 0))
	var res_tag := (" · %dk×10m field" % int(round(float(edge_cells) / 1000.0))) if edge_cells > 0 else ""
	status_suffix.text = " · %d pts · %d faces%s" % [
		vertices.size(), int(indices.size() / 3.0), res_tag
	]
	rebuild_region_rivers(height_range)
	camera.position.z = distance
	update_compass()

func rebuild_region_rivers(height_range: float) -> void:
	for child in rivers_mesh_node.get_children():
		child.queue_free()
	rivers_mesh_node.visible = show_rivers
	if not is_instance_valid(source) or not source.has_method("get_region_rivers"):
		return

	var portals := _get_river_portals()
	var rivers: Array = []
	if show_erosion and source.has_method("get_region_rivers_seated"):
		rivers = source.call("get_region_rivers_seated", region_index, height_range, portals, erosion_strength)
	else:
		rivers = source.call("get_region_rivers", region_index, height_range, portals)
	if rivers.is_empty():
		return

	var mat_by_tier := {}
	var colors := {
		1: Color(0.18, 0.52, 0.74, 0.82),
		2: Color(0.13, 0.46, 0.72, 0.90),
		3: Color(0.10, 0.40, 0.68, 0.95),
	}
	for tier in [1, 2, 3]:
		var mat := StandardMaterial3D.new()
		mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		mat.albedo_color = colors[tier]
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.cull_mode = BaseMaterial3D.CULL_DISABLED
		mat.render_priority = 3 + tier
		mat_by_tier[tier] = mat

	for tier in [1, 2, 3]:
		var verts := PackedVector3Array()
		for r in rivers:
			if not (r is Dictionary) or int(r.get("tier", 1)) != tier:
				continue
			var pts: PackedVector3Array = r.get("points", PackedVector3Array())
			if pts.size() < 2:
				continue
			var base_half_w := float(r.get("width_m", 160.0)) * 0.5
			var n := pts.size()
			# Compute smooth mitered left/right ribbon edges + natural upstream-to-downstream width taper
			var left_pts := PackedVector3Array()
			var right_pts := PackedVector3Array()
			left_pts.resize(n)
			right_pts.resize(n)
			for i in range(n):
				var t := float(i) / float(maxi(1, n - 1))
				var width_mul := lerpf(0.55, 1.15, t) if tier == 1 else lerpf(0.75, 1.12, t)
				var hw := base_half_w * width_mul
				var tangent := Vector3.ZERO
				if i == 0:
					tangent = pts[1] - pts[0]
				elif i == n - 1:
					tangent = pts[n - 1] - pts[n - 2]
				else:
					tangent = pts[i + 1] - pts[i - 1]
				tangent.y = 0.0
				var tlen := tangent.length()
				if tlen < 0.001:
					tangent = Vector3(1.0, 0.0, 0.0)
				else:
					tangent /= tlen
				var side := Vector3(-tangent.z, 0.0, tangent.x) * hw
				left_pts[i] = pts[i] - side
				right_pts[i] = pts[i] + side
			for i in range(n - 1):
				verts.append(left_pts[i])
				verts.append(right_pts[i])
				verts.append(right_pts[i + 1])
				verts.append(left_pts[i])
				verts.append(right_pts[i + 1])
				verts.append(left_pts[i + 1])
		if verts.is_empty():
			continue
		var arrays: Array = []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = verts
		var mesh := ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.material_override = mat_by_tier[tier]
		rivers_mesh_node.add_child(mi)

func refresh_from_session() -> void:
	if not is_instance_valid(source) or not source.has_method("get_region_city_tiles"):
		return
	city_tiles = source.call("get_region_city_tiles", region_index, current_height_range)
	rebuild_city_grid_mesh()
	update_selected_tile_mesh()
	update_hover_tile_mesh()

func rebuild_city_grid_mesh() -> void:
	if city_tiles.is_empty():
		city_grid_mesh.mesh = null
		active_city_tiles_mesh.mesh = null
		return

	var im := ImmediateMesh.new()
	im.surface_begin(Mesh.PRIMITIVE_LINES)
	for tile: Dictionary in city_tiles:
		var contour: PackedVector3Array = tile.get("contour", PackedVector3Array())
		if contour.size() < 2:
			continue
		for p in range(contour.size() - 1):
			im.surface_add_vertex(contour[p])
			im.surface_add_vertex(contour[p + 1])
	im.surface_end()

	var grid_mat := StandardMaterial3D.new()
	grid_mat.albedo_color = Color(0.22, 0.42, 0.62, 0.55)
	grid_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	grid_mat.no_depth_test = true
	grid_mat.render_priority = 2
	city_grid_mesh.mesh = im
	city_grid_mesh.material_override = grid_mat

	update_active_city_tiles_mesh()

func update_active_city_tiles_mesh() -> void:
	if city_tiles.is_empty():
		active_city_tiles_mesh.mesh = null
		return

	var active_contours: Array = []
	for tile: Dictionary in city_tiles:
		if bool(tile.get("is_active", false)):
			var contour: PackedVector3Array = tile.get("contour", PackedVector3Array())
			if contour.size() >= 2:
				active_contours.append(contour)

	if active_contours.is_empty():
		active_city_tiles_mesh.mesh = null
		return

	var im := ImmediateMesh.new()
	im.surface_begin(Mesh.PRIMITIVE_LINES)
	for contour: PackedVector3Array in active_contours:
		for p in range(contour.size() - 1):
			im.surface_add_vertex(contour[p] + Vector3(0, 4, 0))
			im.surface_add_vertex(contour[p + 1] + Vector3(0, 4, 0))
	im.surface_end()

	var active_mat := StandardMaterial3D.new()
	active_mat.albedo_color = Color(0.15, 0.95, 0.25, 0.95) # Vibrant green thin lines (no post processing)
	active_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	active_mat.no_depth_test = true
	active_mat.render_priority = 3
	active_city_tiles_mesh.mesh = im
	active_city_tiles_mesh.material_override = active_mat

func update_hover_tile_mesh() -> void:
	if hovered_tile_index < 0 or hovered_tile_index >= city_tiles.size() or hovered_tile_index == selected_tile_index:
		hover_tile_mesh.visible = false
		return

	var tile: Dictionary = city_tiles[hovered_tile_index]
	var contour: PackedVector3Array = tile.get("contour", PackedVector3Array())
	if contour.size() < 2:
		hover_tile_mesh.visible = false
		return

	if _hover_tile_im == null:
		_hover_tile_im = ImmediateMesh.new()
		_hover_tile_mat = StandardMaterial3D.new()
		_hover_tile_mat.albedo_color = Color(0.35, 0.75, 1.0, 0.9)
		_hover_tile_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		_hover_tile_mat.no_depth_test = true
		_hover_tile_mat.render_priority = 5
		hover_tile_mesh.mesh = _hover_tile_im
		hover_tile_mesh.material_override = _hover_tile_mat
	else:
		_hover_tile_im.clear_surfaces()

	var lift := Vector3(0, 8, 0)
	_hover_tile_im.surface_begin(Mesh.PRIMITIVE_LINES)
	for p in range(contour.size() - 1):
		_hover_tile_im.surface_add_vertex(contour[p] + lift)
		_hover_tile_im.surface_add_vertex(contour[p + 1] + lift)
	_hover_tile_im.surface_end()
	hover_tile_mesh.mesh = _hover_tile_im
	hover_tile_mesh.visible = true

func update_selected_tile_mesh() -> void:
	if selected_tile_index < 0 or selected_tile_index >= city_tiles.size():
		selected_tile_mesh.visible = false
		return

	var tile: Dictionary = city_tiles[selected_tile_index]
	var contour: PackedVector3Array = tile.get("contour", PackedVector3Array())
	if contour.size() < 2:
		selected_tile_mesh.visible = false
		return

	if _selected_tile_im == null:
		_selected_tile_im = ImmediateMesh.new()
		_selected_tile_mat = StandardMaterial3D.new()
		_selected_tile_mat.albedo_color = Color.WHITE
		_selected_tile_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		_selected_tile_mat.no_depth_test = true
		_selected_tile_mat.render_priority = 10
		selected_tile_mesh.mesh = _selected_tile_im
		selected_tile_mesh.material_override = _selected_tile_mat
	else:
		_selected_tile_im.clear_surfaces()

	var lift := Vector3(0, 16, 0)
	_selected_tile_im.surface_begin(Mesh.PRIMITIVE_LINES)
	for p in range(contour.size() - 1):
		_selected_tile_im.surface_add_vertex(contour[p] + lift)
		_selected_tile_im.surface_add_vertex(contour[p + 1] + lift)
	_selected_tile_im.surface_end()
	selected_tile_mesh.mesh = _selected_tile_im
	selected_tile_mesh.visible = true

func get_tile_at_mouse(screen_pos: Vector2) -> int:
	if city_tiles.is_empty() or not is_instance_valid(camera):
		return -1
	var from := camera.project_ray_origin(screen_pos)
	var dir := camera.project_ray_normal(screen_pos)

	var closest_dist := 1e12
	var found_index := -1

	for i in city_tiles.size():
		var tile: Dictionary = city_tiles[i]
		var corners: PackedVector3Array = tile.get("corners", PackedVector3Array())
		if corners.size() < 4:
			continue
		var t1 = ray_intersects_tri(from, dir, corners[0], corners[1], corners[2])
		if t1 != null and t1 < closest_dist:
			closest_dist = t1
			found_index = i
		var t2 = ray_intersects_tri(from, dir, corners[0], corners[2], corners[3])
		if t2 != null and t2 < closest_dist:
			closest_dist = t2
			found_index = i

	return found_index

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

func _on_tile_double_clicked(tile_idx: int) -> void:
	if tile_idx < 0 or tile_idx >= city_tiles.size():
		return
	selected_tile_index = tile_idx
	update_selected_tile_mesh()
	update_hover_tile_mesh()

	current_dialog_tile = city_tiles[tile_idx]
	var tile_id: int = int(current_dialog_tile.get("id", 0))
	var is_active: bool = bool(current_dialog_tile.get("is_active", false))

	if is_active:
		open_city_view(tile_id)
		return

	var is_edge: bool = bool(current_dialog_tile.get("is_edge", false))
	var tile_type := "10 km" if not is_edge else "5 km edge"
	activation_dialog.dialog_text = "Activate city tile %d (%s)?" % [tile_id, tile_type]
	activation_dialog.popup_centered()

func open_city_view(tile_id: int) -> void:
	if not is_instance_valid(source) or not source.has_method("get_city_tile_terrain"):
		push_error("RegionTerrainPreview cannot find get_city_tile_terrain on source.")
		return

	var city_view := CITY_TERRAIN_VIEW.new()
	city_view.source = source
	city_view.region_index = region_index
	city_view.tile_id = tile_id
	city_view.erosion_strength = erosion_strength if show_erosion else 0.0
	source.add_child(city_view)
	city_view.popup_centered()

func _on_activation_confirmed() -> void:
	if current_dialog_tile.is_empty():
		return
	var tile_id: int = int(current_dialog_tile.get("id", 0))
	print("This city tile %d in this triangle region was activated." % tile_id)
	if is_instance_valid(source) and source.has_method("activate_city_tile"):
		source.call("activate_city_tile", region_index, tile_id)
	current_dialog_tile["is_active"] = true
	update_active_city_tiles_mesh()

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
			var hit := get_tile_at_mouse(event.position)
			if event.double_click:
				if hit >= 0:
					_on_tile_double_clicked(hit)
			elif hit >= 0:
				selected_tile_index = hit
				update_selected_tile_mesh()
				update_hover_tile_mesh()

		if event.button_index == MOUSE_BUTTON_RIGHT:
			dragging = event.pressed

		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_UP:
			distance = maxf(1000, distance * 0.85)
			camera.position.z = distance
			update_compass()
		if event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			distance = minf(1000000, distance / 0.85)
			camera.position.z = distance
			update_compass()

	if event is InputEventMouseMotion:
		# Right drag: Orbit
		if (event.button_mask & MOUSE_BUTTON_MASK_RIGHT) != 0 and dragging:
			pivot.rotation.y -= event.relative.x * 0.006
			pivot.rotation.x = clampf(pivot.rotation.x - event.relative.y * 0.006, -1.5, -0.05)
			update_compass()
		# Middle drag: Zoom
		elif (event.button_mask & MOUSE_BUTTON_MASK_MIDDLE) != 0:
			distance = clampf(distance * exp(event.relative.y * 0.008), 1000.0, 1000000.0)
			camera.position.z = distance
			update_compass()
		elif not dragging:
			var hit := get_tile_at_mouse(event.position)
			if hit != hovered_tile_index:
				hovered_tile_index = hit
				update_hover_tile_mesh()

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
	if selected_tile_index >= 0 and selected_tile_index < city_tiles.size():
		var tile: Dictionary = city_tiles[selected_tile_index]
		var c: Vector3 = tile.get("center", Vector3.ZERO)
		# Toggle between tile center and region center if already centered near tile
		if pivot.position.distance_to(c) < 50.0:
			pivot.position = Vector3.ZERO
		else:
			pivot.position = c
	else:
		pivot.position = Vector3.ZERO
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
	if selected_tile_index >= 0 and selected_tile_mesh.material_override != null:
		selection_pulse_time += delta
		var wave: float = 0.5 + 0.5 * sin((selection_pulse_time / 2.0) * TAU - PI * 0.5)
		var factor: float = lerpf(0.65, 1.45, wave)
		(selected_tile_mesh.material_override as StandardMaterial3D).albedo_color = Color(factor, factor, factor, 1.0)

	_handle_keyboard_navigation(delta)


func _open_base_edge_popup() -> void:
	if is_instance_valid(base_edge_dialog):
		base_edge_dialog.queue_free()

	base_edge_dialog = ConfirmationDialog.new()
	base_edge_dialog.title = "Choose Base Edge"
	base_edge_dialog.min_size = Vector2i(380, 180)
	base_edge_dialog.get_ok_button().visible = false
	base_edge_dialog.get_cancel_button().text = "Cancel"

	var vbox := VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 14)

	var prompt := Label.new()
	var region_label := "region-%d" % current_triangle_id if current_triangle_id >= 0 else "Region"
	prompt.text = "Choose the main base edge for %s:\n(Can choose once; cannot be changed later)" % region_label
	prompt.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vbox.add_child(prompt)

	var hbox := HBoxContainer.new()
	hbox.alignment = BoxContainer.ALIGNMENT_CENTER
	hbox.add_theme_constant_override("separation", 16)
	vbox.add_child(hbox)

	var edges := ["AB", "BC", "CA"]
	for edge_idx in range(3):
		var btn := Button.new()
		btn.text = edges[edge_idx]
		btn.custom_minimum_size = Vector2(80, 36)
		var current_idx := edge_idx
		btn.pressed.connect(func():
			_on_base_edge_selected(current_idx)
		)
		hbox.add_child(btn)

	base_edge_dialog.add_child(vbox)
	add_child(base_edge_dialog)
	base_edge_dialog.popup_centered()


func _on_base_edge_selected(edge_index: int) -> void:
	if is_instance_valid(base_edge_dialog):
		base_edge_dialog.hide()

	if not is_instance_valid(source) or not source.has_method("set_region_base_edge"):
		push_error("RegionTerrainPreview cannot find set_region_base_edge on source.")
		return

	var success: bool = source.call("set_region_base_edge", region_index, edge_index)
	if success:
		rebuild(current_height_range)
	else:
		push_error("Failed to commit base edge %d for region %d." % [edge_index, region_index])
