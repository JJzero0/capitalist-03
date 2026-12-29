extends Camera3D

signal triangle_selected(triangle_id: int)

@export var target: Node3D
@export var light: DirectionalLight3D
@export var light_camera_angle_deg: float = 50.0
@export var light_side_mix: float = 0.5
@export var distance: float = 22000.0
@export var orbit_speed: float = 0.01
@export var zoom_speed: float = 500.0
@export var min_distance: float = 10000.0
@export var max_distance: float = 100000.0
@export var enable_triangle_selection: bool = true
@export var enable_region_activation: bool = true
@export var show_active_regions: bool = true

var planet_radius_km: float = 6371.0
var _zoom_limits_initialized: bool = false

var yaw: float = 0.0
var pitch: float = 0.0
var dragging: bool = false
var zooming: bool = false
const PLANET_SELECTION_GROUP: StringName = &"capitalist_globe_planets"
const SELECTION_HIGHLIGHT_NAME: StringName = &"SelectionHighlight"
const SELECTION_HISTORY_HIGHLIGHT_NAME: StringName = &"SelectionHistoryHighlight"
const SELECTION_HIGHLIGHT_LIFT: float = 2.0
const ACTIVE_REGIONS_HIGHLIGHT_NAME: StringName = &"ActiveRegionsHighlight"
const ACTIVE_REGIONS_LIFT: float = 12.0
const ROUTE_AIR_LINE_NAME: StringName = &"RouteAirLine"
const ROUTE_WATER_LINE_NAME: StringName = &"RouteWaterLine"
const ROUTE_LAND_LINE_NAME: StringName = &"RouteLandLine"
const ROUTE_AIR_LIFT: float = 48.0
const ROUTE_WATER_LIFT: float = 56.0
const ROUTE_LAND_LIFT: float = 64.0

static var visual_selected_triangle_ids: Array[int] = []
static var active_triangle_id: int = -1
var last_route_data: Dictionary = {}

var cached_visual_mesh: Mesh
var cached_visual_vertices: PackedVector3Array
var cached_visual_indices: PackedInt32Array
var cached_visual_triangle_centers: PackedVector3Array


func _ready() -> void:
	if target != null:
		target.add_to_group(PLANET_SELECTION_GROUP)

	current = true
	update_zoom_limits()
	if target != null and target.has_method("get_planet_radius_km"):
		var r: float = float(target.call("get_planet_radius_km"))
		if r > 0.0:
			distance = r * 2.8
	update_camera()
	update_light_from_camera()
	if show_active_regions:
		call_deferred("refresh_all_active_region_highlights")
	else:
		call_deferred("clear_active_regions_highlights")
	if not enable_triangle_selection:
		visual_selected_triangle_ids.clear()
		active_triangle_id = -1
		call_deferred("refresh_all_selection_highlights")
		call_deferred("clear_all_route_lines")
	call_deferred("update_zoom_limits")


func update_zoom_limits() -> void:
	if target != null and target.has_method("get_planet_radius_km"):
		var r: float = float(target.call("get_planet_radius_km"))
		if r > 0.0:
			planet_radius_km = r
			_zoom_limits_initialized = true
			# Minimum distance (maximum zoom-in level): hover just above surface (~15-40 km depending on radius)
			# Scaled dynamically to the planet's actual radius
			min_distance = planet_radius_km + maxf(15.0, planet_radius_km * 0.005)
			# Maximum distance (maximum zoom-out level): proportional to radius
			max_distance = maxf(100000.0, planet_radius_km * 12.0)
			far = maxf(far, max_distance * 1.5)
			near = maxf(0.5, min_distance * 0.0001)
			if distance < min_distance or distance > max_distance:
				distance = clampf(distance, min_distance, max_distance)


func reset_camera() -> void:
	update_zoom_limits()
	distance = planet_radius_km * 2.8
	yaw = 0.0
	pitch = 0.0
	update_camera()
	update_light_from_camera()


func stop_dragging() -> void:
	dragging = false
	zooming = false

func get_globe_window() -> Window:
	var n: Node = self
	while n != null:
		if n is Window:
			return n as Window
		n = n.get_parent()
	return null

func is_topmost_window() -> bool:
	var win := get_globe_window()
	if win == null:
		return true
	if not win.visible:
		return false

	var activation_dlg = win.get("activation_dialog")
	if activation_dlg is Window and activation_dlg.visible:
		return false
	var commit_dlg = win.get("commit_dialog")
	if commit_dlg is Window and commit_dlg.visible:
		return false

	var root_vp := get_tree().root
	if root_vp != null and root_vp.has_method("get_embedded_subwindows"):
		var subwins: Array = root_vp.get_embedded_subwindows()
		for i in range(subwins.size() - 1, -1, -1):
			var w = subwins[i]
			if w is Window and w.visible:
				return w == win

	var p := win.get_parent()
	if p != null:
		var last_win: Window = null
		for child in p.get_children():
			if child is Window and child.visible:
				last_win = child
		if last_win != null:
			return last_win == win

	return win.has_focus()

func is_mouse_over_gui(pos: Vector2) -> bool:
	# Reject inputs whose cursor lies outside this camera's own viewport (e.g. PlanetEditor sidebar)
	var vp := get_viewport()
	if vp != null:
		var vp_rect := vp.get_visible_rect()
		var vp_mouse := vp.get_mouse_position()
		if not vp_rect.has_point(vp_mouse):
			return true

	var win := get_globe_window()
	if win != null:
		for panel_name in ["TopPanel", "ClimatePanel", "BottomPanel", "EditorTopHUD", "EditorBottomHUD"]:
			var panel := win.find_child(panel_name, true, false) as Control
			if panel != null and panel.is_visible_in_tree() and panel.get_global_rect().has_point(pos):
				return true
	return false

func _input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_LEFT and event.pressed:
			if not is_topmost_window() or is_mouse_over_gui(event.position):
				return
			if event.double_click and enable_triangle_selection and enable_region_activation:
				var triangle_id := select_triangle_at_screen_position(
					get_viewport().get_mouse_position(),
					false
				)
				if triangle_id >= 0:
					_on_triangle_double_clicked(triangle_id)
			elif enable_triangle_selection:
				select_triangle_at_screen_position(
					get_viewport().get_mouse_position(),
					true
				)

		elif event.button_index == MOUSE_BUTTON_RIGHT:
			if event.pressed:
				stop_dragging()
				if is_topmost_window() and not is_mouse_over_gui(event.position):
					dragging = true
			else:
				dragging = false

		elif event.button_index == MOUSE_BUTTON_MIDDLE:
			if event.pressed:
				stop_dragging()
				if is_topmost_window() and not is_mouse_over_gui(event.position):
					zooming = true
			else:
				zooming = false

		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			if not is_topmost_window() or is_mouse_over_gui(event.position):
				return
			if not _zoom_limits_initialized:
				update_zoom_limits()
			var altitude := maxf(1.0, distance - planet_radius_km)
			var step := maxf(20.0, altitude * 0.12)
			distance = maxf(min_distance, distance - step)
			update_camera()
			update_light_from_camera()

		if event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			if not is_topmost_window() or is_mouse_over_gui(event.position):
				return
			if not _zoom_limits_initialized:
				update_zoom_limits()
			var altitude := maxf(1.0, distance - planet_radius_km)
			var step := maxf(20.0, altitude * 0.12)
			distance = minf(max_distance, distance + step)
			update_camera()
			update_light_from_camera()

	if event is InputEventKey:
		var key_event := event as InputEventKey
		if key_event.pressed and not key_event.echo:
			if key_event.keycode == KEY_0 or key_event.keycode == KEY_KP_0 or key_event.key_label == KEY_0 or key_event.key_label == KEY_KP_0:
				if is_topmost_window():
					reset_camera()
			elif key_event.keycode == KEY_ESCAPE:
				if is_topmost_window():
					clear_selection()

	if event is InputEventMouseMotion:
		if not dragging and not zooming:
			return
		# Safety guard: if not topmost or button is not physically held, dragging/zooming cannot be active
		var topmost := is_topmost_window()
		if not topmost or not Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT):
			dragging = false
		if not topmost or not Input.is_mouse_button_pressed(MOUSE_BUTTON_MIDDLE):
			zooming = false

		if zooming:
			if not _zoom_limits_initialized:
				update_zoom_limits()
			var altitude := maxf(1.0, distance - planet_radius_km)
			altitude *= exp(event.relative.y * 0.008)
			distance = clampf(planet_radius_km + altitude, min_distance, max_distance)
			update_camera()
			update_light_from_camera()
		elif dragging:
			yaw -= event.relative.x * orbit_speed
			pitch -= event.relative.y * orbit_speed
			pitch = clamp(pitch, deg_to_rad(-89), deg_to_rad(89))
			update_camera()
			update_light_from_camera()
		


func update_camera() -> void:
	var center := Vector3.ZERO
	if target != null:
		center = target.global_position

	var offset := Vector3(
		distance * cos(pitch) * sin(yaw),
		distance * sin(pitch),
		distance * cos(pitch) * cos(yaw)
	)

	global_position = center + offset
	look_at(center, Vector3.UP)


func update_light_from_camera() -> void:
	if target == null or light == null:
		return

	var center := target.global_position
	var camera_dir := (global_position - center).normalized()

	var right := global_transform.basis.x.normalized()
	var up := global_transform.basis.y.normalized()

	var vertical_light_dir := camera_dir.rotated(right, deg_to_rad(light_camera_angle_deg)).normalized()
	var horizontal_light_dir := camera_dir.rotated(up, deg_to_rad(-light_camera_angle_deg)).normalized()

	var light_dir := vertical_light_dir.lerp(horizontal_light_dir, light_side_mix).normalized()

	light.look_at(center + light_dir, Vector3.UP)
	

func select_triangle_at_screen_position(screen_position: Vector2, _extend_selection: bool = false) -> int:
	if not enable_triangle_selection or target == null:
		return -1

	var ray_origin := project_ray_origin(screen_position)
	var ray_direction := project_ray_normal(screen_position)
	var visual_triangle_id := find_visual_triangle_at_screen_position(screen_position)

	if visual_triangle_id >= 0:
		print("Visual selected L2 triangle id: %d" % visual_triangle_id)
		update_visual_selection(visual_triangle_id, _extend_selection)
		refresh_all_selection_highlights()
		update_routes_for_selection()
		var notify_id := active_triangle_id if active_triangle_id >= 0 else visual_triangle_id
		triangle_selected.emit(notify_id)
		var p: Node = get_parent()
		while p != null:
			if p.has_method("on_triangle_selected"):
				p.call("on_triangle_selected", notify_id)
				break
			p = p.get_parent()
		_notify_routes_updated()
	else:
		print("Visual selection returned no triangle.")

	if target.has_method("select_triangle_from_ray"):
		target.call("select_triangle_from_ray", ray_origin, ray_direction)
	elif target.has_method("select_triangle_from_ray_for_planet"):
		target.call(
			"select_triangle_from_ray_for_planet",
			target,
			ray_origin,
			ray_direction
		)
	else:
		print("Planet target has no select_triangle_from_ray method.")

	return visual_triangle_id


func update_visual_selection(triangle_id: int, extend_selection: bool) -> void:
	if triangle_id < 0:
		return

	if not extend_selection:
		visual_selected_triangle_ids = [triangle_id]
		active_triangle_id = triangle_id
		print("Visual selected triangles total: %d (active: %d)" % [visual_selected_triangle_ids.size(), active_triangle_id])
		return

	var existing_index := visual_selected_triangle_ids.find(triangle_id)
	if existing_index >= 0:
		visual_selected_triangle_ids.remove_at(existing_index)
		if active_triangle_id == triangle_id:
			active_triangle_id = visual_selected_triangle_ids.back() if not visual_selected_triangle_ids.is_empty() else -1
	else:
		visual_selected_triangle_ids.append(triangle_id)
		active_triangle_id = triangle_id

	print("Visual selected triangles total: %d (active: %d)" % [visual_selected_triangle_ids.size(), active_triangle_id])


# Jenova 0.3.9.9 can leave upper-32-bit garbage when returning C++ `int` to GDScript.
# Safely decode both legacy 32-bit `int` returns and clean `double`/64-bit returns.
static func _decode_jenova_int32(raw) -> int:
	if raw == null:
		return -1
	if typeof(raw) == TYPE_FLOAT:
		return int(round(float(raw)))
	if typeof(raw) == TYPE_INT:
		var low32: int = int(raw) & 0xFFFFFFFF
		return (low32 - 0x100000000) if (low32 & 0x80000000) != 0 else low32
	return -1


func find_visual_triangle_at_screen_position(screen_position: Vector2) -> int:
	if target == null:
		return -1

	var ray_origin_global := project_ray_origin(screen_position)
	var ray_direction_global := project_ray_normal(screen_position)
	var inverse_transform := target.global_transform.affine_inverse()
	var ray_origin := inverse_transform * ray_origin_global
	var ray_direction := (inverse_transform.basis * ray_direction_global).normalized()

	# Fast O(1) geodesic picking in C++ (avoids 25 MB surface_get_arrays + 242k GDScript scan)
	if target.has_method("pick_triangle_from_ray"):
		return _decode_jenova_int32(target.call("pick_triangle_from_ray", ray_origin, ray_direction))

	if not ensure_visual_triangle_cache():
		return -1

	if cached_visual_vertices.is_empty():
		return -1

	var radius := cached_visual_vertices[0].length()
	var b := 2.0 * ray_origin.dot(ray_direction)
	var c := ray_origin.dot(ray_origin) - radius * radius
	var discriminant := b * b - 4.0 * c

	if discriminant < 0.0:
		return -1

	var root := sqrt(discriminant)
	var hit_distance := (-b - root) * 0.5
	if hit_distance < 0.0:
		hit_distance = (-b + root) * 0.5
	if hit_distance < 0.0:
		return -1

	var hit_point := ray_origin + ray_direction * hit_distance
	var surface_direction := hit_point.normalized()

	var best_id := -1
	var best_score := -2.0

	for triangle_id in range(cached_visual_triangle_centers.size()):
		var score := cached_visual_triangle_centers[triangle_id].dot(surface_direction)
		if score > best_score:
			best_score = score
			best_id = triangle_id

	return best_id


func ensure_visual_triangle_cache() -> bool:
	if target == null or not (target is MeshInstance3D):
		return false

	var planet := target as MeshInstance3D
	var mesh := planet.mesh
	if mesh == null or mesh.get_surface_count() <= 0:
		return false

	if cached_visual_mesh == mesh and not cached_visual_triangle_centers.is_empty():
		return true

	var arrays: Array = mesh.surface_get_arrays(0)
	cached_visual_vertices = arrays[Mesh.ARRAY_VERTEX]
	var raw_indices = arrays[Mesh.ARRAY_INDEX]
	cached_visual_indices = raw_indices if raw_indices is PackedInt32Array else PackedInt32Array()

	var use_indices := not cached_visual_indices.is_empty()
	@warning_ignore("integer_division")
	var triangle_count := (cached_visual_indices.size() / 3) if use_indices else (cached_visual_vertices.size() / 3)

	cached_visual_triangle_centers = PackedVector3Array()
	cached_visual_triangle_centers.resize(triangle_count)

	if use_indices:
		for triangle_id in range(triangle_count):
			var cursor := triangle_id * 3
			var center := (
				cached_visual_vertices[cached_visual_indices[cursor]] +
				cached_visual_vertices[cached_visual_indices[cursor + 1]] +
				cached_visual_vertices[cached_visual_indices[cursor + 2]]
			) / 3.0
			cached_visual_triangle_centers[triangle_id] = center.normalized()
	else:
		for triangle_id in range(triangle_count):
			var cursor := triangle_id * 3
			var center := (
				cached_visual_vertices[cursor] +
				cached_visual_vertices[cursor + 1] +
				cached_visual_vertices[cursor + 2]
			) / 3.0
			cached_visual_triangle_centers[triangle_id] = center.normalized()

	cached_visual_mesh = mesh
	print("Visual triangle cache ready: %d triangles" % triangle_count)
	return true


func refresh_all_selection_highlights() -> void:
	for planet in get_tree().get_nodes_in_group(PLANET_SELECTION_GROUP):
		draw_selection_highlights(planet)


func draw_selection_highlights(planet: Node) -> void:
	if not planet is MeshInstance3D:
		return

	if not enable_triangle_selection or visual_selected_triangle_ids.is_empty():
		clear_highlight_mesh(planet, SELECTION_HISTORY_HIGHLIGHT_NAME)
		clear_highlight_mesh(planet, SELECTION_HIGHLIGHT_NAME)
		return

	var current_id := active_triangle_id
	if current_id < 0 or not visual_selected_triangle_ids.has(current_id):
		current_id = int(visual_selected_triangle_ids.back())
		active_triangle_id = current_id

	var history_ids: Array[int] = []
	for tid in visual_selected_triangle_ids:
		if tid != current_id:
			history_ids.append(tid)

	set_highlight_mesh(
		planet,
		SELECTION_HISTORY_HIGHLIGHT_NAME,
		history_ids,
		Color(0.7, 0.7, 0.7, 1.0)
	)
	set_highlight_mesh(
		planet,
		SELECTION_HIGHLIGHT_NAME,
		[current_id],
		Color.WHITE
	)


func set_highlight_mesh(
	planet: Node,
	highlight_name: StringName,
	triangle_ids: Array,
	color: Color
) -> void:
	if triangle_ids.is_empty():
		clear_highlight_mesh(planet, highlight_name)
		return
	if not planet is MeshInstance3D:
		return

	var highlight_vertices := PackedVector3Array()
	var highlight_normals := PackedVector3Array()

	if planet.has_method("get_lifted_triangle_mesh_verts"):
		var packed_ids := PackedInt32Array()
		packed_ids.resize(triangle_ids.size())
		for i in range(triangle_ids.size()):
			packed_ids[i] = int(triangle_ids[i])
		var raw_mesh = planet.call("get_lifted_triangle_mesh_verts", packed_ids, SELECTION_HIGHLIGHT_LIFT)
		if raw_mesh is Dictionary:
			highlight_vertices = raw_mesh.get("vertices", PackedVector3Array())
			highlight_normals = raw_mesh.get("normals", PackedVector3Array())
		elif raw_mesh is PackedVector3Array:
			highlight_vertices = raw_mesh
		if highlight_normals.size() != highlight_vertices.size():
			highlight_normals.resize(highlight_vertices.size())
			for i in range(highlight_vertices.size()):
				highlight_normals[i] = highlight_vertices[i].normalized()
	else:
		var planet_mesh_instance := planet as MeshInstance3D
		var source_mesh := planet_mesh_instance.mesh
		if source_mesh == null or source_mesh.get_surface_count() <= 0:
			return

		var source_arrays: Array = source_mesh.surface_get_arrays(0)
		var source_vertices: PackedVector3Array = source_arrays[Mesh.ARRAY_VERTEX]
		var raw_indices = source_arrays[Mesh.ARRAY_INDEX]
		var source_indices: PackedInt32Array = raw_indices if raw_indices is PackedInt32Array else PackedInt32Array()
		var use_indices := not source_indices.is_empty()

		for triangle_id_value in triangle_ids:
			var triangle_id: int = int(triangle_id_value)
			var cursor: int = triangle_id * 3
			if triangle_id < 0:
				continue
			if use_indices:
				if cursor + 2 >= source_indices.size():
					continue
			else:
				if cursor + 2 >= source_vertices.size():
					continue

			for index in range(3):
				var v_idx: int = source_indices[cursor + index] if use_indices else (cursor + index)
				var vertex := source_vertices[v_idx]
				var lifted_vertex := vertex.normalized() * (vertex.length() + SELECTION_HIGHLIGHT_LIFT)
				highlight_vertices.append(lifted_vertex)
				highlight_normals.append(lifted_vertex.normalized())

	if highlight_vertices.is_empty():
		clear_highlight_mesh(planet, highlight_name)
		return

	var highlight_arrays: Array = []
	highlight_arrays.resize(Mesh.ARRAY_MAX)
	highlight_arrays[Mesh.ARRAY_VERTEX] = highlight_vertices
	highlight_arrays[Mesh.ARRAY_NORMAL] = highlight_normals

	var highlight_mesh := ArrayMesh.new()
	highlight_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, highlight_arrays)

	var highlight := get_or_create_selection_highlight(planet, highlight_name, color)
	highlight.mesh = highlight_mesh


func clear_highlight_mesh(planet: Node, highlight_name: StringName) -> void:
	var highlight := planet.get_node_or_null(NodePath(highlight_name))
	if highlight is MeshInstance3D:
		(highlight as MeshInstance3D).mesh = null


func get_or_create_selection_highlight(
	planet: Node,
	highlight_name: StringName,
	color: Color
) -> MeshInstance3D:
	var existing := planet.get_node_or_null(NodePath(highlight_name))
	if existing is MeshInstance3D:
		return existing as MeshInstance3D

	var highlight := MeshInstance3D.new()
	highlight.name = highlight_name
	highlight.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF

	var material := StandardMaterial3D.new()
	material.albedo_color = color
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.cull_mode = BaseMaterial3D.CULL_DISABLED
	material.no_depth_test = true
	material.render_priority = 127
	highlight.material_override = material

	planet.add_child(highlight)
	return highlight


func request_activate_region(triangle_id: int) -> void:
	if not enable_region_activation or target == null:
		return

	var node: Node = get_parent()
	while node != null:
		if node.has_method("request_activate_region"):
			node.call("request_activate_region", target, triangle_id)
			return

		node = node.get_parent()

	print("Globe window could not receive activation request.")


func _on_triangle_double_clicked(triangle_id: int) -> void:
	stop_dragging()
	if not enable_triangle_selection or not enable_region_activation or target == null or triangle_id < 0:
		return

	var region_idx: int = -1
	if target.has_method("get_active_region_index_for_triangle"):
		region_idx = _decode_jenova_int32(target.call("get_active_region_index_for_triangle", triangle_id))

	if region_idx < 0 and target.has_method("get_active_triangle_ids"):
		var raw_ids = target.call("get_active_triangle_ids")
		if raw_ids is PackedInt32Array or raw_ids is Array:
			for i in range(raw_ids.size()):
				if int(raw_ids[i]) == triangle_id:
					region_idx = i
					break

	if region_idx >= 0:
		open_region_view(region_idx)
	else:
		request_activate_region(triangle_id)


func open_region_view(region_index: int) -> void:
	var node: Node = get_parent()
	while node != null:
		if node.has_method("open_region_view"):
			node.call("open_region_view", region_index)
			return
		node = node.get_parent()

	print("Globe window could not find open_region_view handler.")


func clear_selection() -> void:
	visual_selected_triangle_ids.clear()
	active_triangle_id = -1
	last_route_data.clear()
	refresh_all_selection_highlights()
	clear_all_route_lines()
	_notify_routes_updated()
	if target != null and target.has_method("clear_l2_triangle_selection"):
		target.call("clear_l2_triangle_selection")


func clear_all_route_lines() -> void:
	for planet in get_tree().get_nodes_in_group(PLANET_SELECTION_GROUP):
		clear_highlight_mesh(planet, ROUTE_AIR_LINE_NAME)
		clear_highlight_mesh(planet, ROUTE_WATER_LINE_NAME)
		clear_highlight_mesh(planet, ROUTE_LAND_LINE_NAME)


func _build_slerp_air_fallback(selected_ids: PackedInt32Array) -> Dictionary:
	var result := {}
	if not ensure_visual_triangle_cache() or selected_ids.size() < 2:
		return result
	var dirs := PackedVector3Array()
	var total_km := 0.0
	for i in range(selected_ids.size() - 1):
		var a := selected_ids[i]
		var b := selected_ids[i + 1]
		if a < 0 or a >= cached_visual_triangle_centers.size() or b < 0 or b >= cached_visual_triangle_centers.size():
			continue
		var va := cached_visual_triangle_centers[a]
		var vb := cached_visual_triangle_centers[b]
		var omega := acos(clampf(va.dot(vb), -1.0, 1.0))
		total_km += omega * planet_radius_km
		var steps := maxi(8, int(ceil(omega * planet_radius_km / 100.0)))
		var sin_w := sin(omega)
		var start_s := 0 if i == 0 else 1
		for s in range(start_s, steps + 1):
			var t := float(s) / float(steps)
			var p: Vector3
			if sin_w < 1e-6:
				p = va.lerp(vb, t).normalized()
			else:
				p = (va * sin((1.0 - t) * omega) + vb * sin(t * omega)) / sin_w
			dirs.append(p)
	result["air"] = {"dirs": dirs, "total_km": total_km, "valid": dirs.size() >= 2}
	result["needs_rebuild"] = true
	return result


func update_routes_for_selection() -> void:
	last_route_data.clear()
	if not enable_triangle_selection or target == null or visual_selected_triangle_ids.size() < 2:
		clear_all_route_lines()
		return

	var ids := PackedInt32Array()
	for tid in visual_selected_triangle_ids:
		ids.append(int(tid))

	if target.has_method("compute_globe_routes"):
		var raw = target.call("compute_globe_routes", ids)
		if raw is Dictionary:
			last_route_data = raw
	else:
		last_route_data = _build_slerp_air_fallback(ids)

	var r_km := planet_radius_km
	if last_route_data.has("radius_km"):
		r_km = maxf(1.0, float(last_route_data["radius_km"]))

	var air_info: Dictionary = last_route_data.get("air", {})
	var water_info: Dictionary = last_route_data.get("water", {})
	var land_info: Dictionary = last_route_data.get("land", {})

	var air_dirs: PackedVector3Array = air_info.get("dirs", PackedVector3Array())
	var water_dirs: PackedVector3Array = water_info.get("dirs", PackedVector3Array())
	var land_dirs: PackedVector3Array = land_info.get("dirs", PackedVector3Array())

	for planet in get_tree().get_nodes_in_group(PLANET_SELECTION_GROUP):
		set_route_line_mesh(planet, ROUTE_AIR_LINE_NAME, air_dirs, r_km + ROUTE_AIR_LIFT, Color(1.0, 0.96, 0.55, 0.92), 115)
		set_route_line_mesh(planet, ROUTE_WATER_LINE_NAME, water_dirs, r_km + ROUTE_WATER_LIFT, Color(0.20, 0.88, 1.0, 0.95), 116)
		set_route_line_mesh(planet, ROUTE_LAND_LINE_NAME, land_dirs, r_km + ROUTE_LAND_LIFT, Color(1.0, 0.58, 0.16, 0.95), 117)


func set_route_line_mesh(planet: Node, line_name: StringName, dirs: PackedVector3Array, radius: float, color: Color, priority: int) -> void:
	if dirs.size() < 2 or not (planet is MeshInstance3D):
		clear_highlight_mesh(planet, line_name)
		return

	var line_vertices := PackedVector3Array()
	line_vertices.resize((dirs.size() - 1) * 2)
	var cursor := 0
	for i in range(dirs.size() - 1):
		line_vertices[cursor] = dirs[i].normalized() * radius
		line_vertices[cursor + 1] = dirs[i + 1].normalized() * radius
		cursor += 2

	var arrays: Array = []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = line_vertices

	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_LINES, arrays)

	var existing := planet.get_node_or_null(NodePath(line_name))
	var node: MeshInstance3D
	if existing is MeshInstance3D:
		node = existing as MeshInstance3D
	else:
		node = MeshInstance3D.new()
		node.name = line_name
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		var mat := StandardMaterial3D.new()
		mat.albedo_color = color
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.cull_mode = BaseMaterial3D.CULL_DISABLED
		mat.no_depth_test = true
		mat.render_priority = priority
		node.material_override = mat
		planet.add_child(node)
	node.mesh = mesh


func _notify_routes_updated() -> void:
	var p: Node = get_parent()
	while p != null:
		if p.has_method("on_routes_updated"):
			p.call("on_routes_updated", visual_selected_triangle_ids.duplicate(), active_triangle_id, last_route_data)
			break
		p = p.get_parent()


func clear_active_regions_highlights() -> void:
	for planet in get_tree().get_nodes_in_group(PLANET_SELECTION_GROUP):
		clear_highlight_mesh(planet, ACTIVE_REGIONS_HIGHLIGHT_NAME)


func refresh_all_active_region_highlights() -> void:
	for planet in get_tree().get_nodes_in_group(PLANET_SELECTION_GROUP):
		draw_active_regions_highlights(planet)


func draw_active_regions_highlights(planet: Node) -> void:
	if not planet is MeshInstance3D:
		return

	if not show_active_regions:
		clear_highlight_mesh(planet, ACTIVE_REGIONS_HIGHLIGHT_NAME)
		return

	if not planet.has_method("get_active_triangle_ids"):
		return

	var active_ids: PackedInt32Array = planet.call("get_active_triangle_ids")
	set_active_regions_mesh(planet, active_ids)


func set_active_regions_mesh(
	planet: Node,
	triangle_ids: PackedInt32Array
) -> void:
	if triangle_ids.is_empty():
		clear_highlight_mesh(planet, ACTIVE_REGIONS_HIGHLIGHT_NAME)
		return

	var line_vertices := PackedVector3Array()

	if planet.has_method("get_lifted_triangle_wire_verts"):
		var raw_wire = planet.call("get_lifted_triangle_wire_verts", triangle_ids, ACTIVE_REGIONS_LIFT)
		if raw_wire is Dictionary:
			line_vertices = raw_wire.get("vertices", PackedVector3Array())
		elif raw_wire is PackedVector3Array:
			line_vertices = raw_wire
	else:
		var planet_mesh_instance := planet as MeshInstance3D
		var source_mesh := planet_mesh_instance.mesh
		if source_mesh == null or source_mesh.get_surface_count() <= 0:
			return

		var source_arrays: Array = source_mesh.surface_get_arrays(0)
		var source_vertices: PackedVector3Array = source_arrays[Mesh.ARRAY_VERTEX]
		var raw_indices = source_arrays[Mesh.ARRAY_INDEX]
		var source_indices: PackedInt32Array = raw_indices if raw_indices is PackedInt32Array else PackedInt32Array()
		var use_indices := not source_indices.is_empty()

		for triangle_id in triangle_ids:
			var cursor: int = triangle_id * 3
			if triangle_id < 0:
				continue
			var v0: Vector3
			var v1: Vector3
			var v2: Vector3
			if use_indices:
				if cursor + 2 >= source_indices.size():
					continue
				v0 = source_vertices[source_indices[cursor]]
				v1 = source_vertices[source_indices[cursor + 1]]
				v2 = source_vertices[source_indices[cursor + 2]]
			else:
				if cursor + 2 >= source_vertices.size():
					continue
				v0 = source_vertices[cursor]
				v1 = source_vertices[cursor + 1]
				v2 = source_vertices[cursor + 2]

			var l0 := v0.normalized() * (v0.length() + ACTIVE_REGIONS_LIFT)
			var l1 := v1.normalized() * (v1.length() + ACTIVE_REGIONS_LIFT)
			var l2 := v2.normalized() * (v2.length() + ACTIVE_REGIONS_LIFT)

			line_vertices.append(l0)
			line_vertices.append(l1)
			line_vertices.append(l1)
			line_vertices.append(l2)
			line_vertices.append(l2)
			line_vertices.append(l0)

	if line_vertices.is_empty():
		clear_highlight_mesh(planet, ACTIVE_REGIONS_HIGHLIGHT_NAME)
		return

	var line_arrays: Array = []
	line_arrays.resize(Mesh.ARRAY_MAX)
	line_arrays[Mesh.ARRAY_VERTEX] = line_vertices

	var line_mesh := ArrayMesh.new()
	line_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_LINES, line_arrays)

	var highlight := get_or_create_active_regions_highlight(planet)
	highlight.mesh = line_mesh


func get_or_create_active_regions_highlight(planet: Node) -> MeshInstance3D:
	var existing := planet.get_node_or_null(NodePath(ACTIVE_REGIONS_HIGHLIGHT_NAME))
	if existing is MeshInstance3D:
		return existing as MeshInstance3D

	var highlight := MeshInstance3D.new()
	highlight.name = ACTIVE_REGIONS_HIGHLIGHT_NAME
	highlight.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF

	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.15, 0.95, 0.25, 1.0) # Green thin lines (no post processing)
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.cull_mode = BaseMaterial3D.CULL_DISABLED
	material.no_depth_test = false
	material.render_priority = 10
	highlight.material_override = material

	planet.add_child(highlight)
	return highlight
