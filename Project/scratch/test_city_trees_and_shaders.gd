extends SceneTree

func _init() -> void:
	var shader := load("res://UI/Shaders/eroded_terrain.gdshader")
	if shader == null:
		printerr("FAIL: eroded_terrain.gdshader failed to load")
		quit(1)
		return
	print("PASS: eroded_terrain.gdshader loaded")

	var city_script := load("res://src/City/CityTerrainView.gd")
	var cv = city_script.new()
	cv.tile_size_m = 5000.0
	cv.cell_size_m = 10.0
	cv.target_sea_level = 0.50
	cv.current_height_range = 10000.0
	cv.triangle_id = 42
	cv.tile_id = 7
	cv.tile_corners = PackedVector3Array([
		Vector3(0, 0, 0),
		Vector3(5000, 0, 0),
		Vector3(5000, 0, -5000),
		Vector3(0, 0, -5000)
	])

	var res := 500
	var count := res * res
	cv.cell_res_10m = res
	cv.cell_heights_10m.resize(count)
	cv.cell_bump_10m.resize(count)
	cv.cell_slope_10m.resize(count)
	cv.cell_dep_10m.resize(count)
	cv.cell_flow_10m.resize(count)
	cv.cell_river_10m.resize(count)
	for cy in range(res):
		for cx in range(res):
			var idx := cy * res + cx
			if cx < 100:
				# Ocean strip -> must have 0 trees
				cv.cell_bump_10m[idx] = 0.45
				cv.cell_heights_10m[idx] = -500.0
				cv.cell_slope_10m[idx] = 0
				cv.cell_river_10m[idx] = 0
			elif cx >= 240 and cx < 260:
				# River channel -> must have 0 trees
				cv.cell_bump_10m[idx] = 0.56
				cv.cell_heights_10m[idx] = 600.0
				cv.cell_slope_10m[idx] = 10
				cv.cell_river_10m[idx] = 2
			elif cx >= 400:
				# Steep cliff -> must have 0 trees
				cv.cell_bump_10m[idx] = 0.72
				cv.cell_heights_10m[idx] = 2200.0
				cv.cell_slope_10m[idx] = 180
				cv.cell_river_10m[idx] = 0
			else:
				# Fertile valley / plains & foothills -> should spawn trees
				var elev_t := float(cx - 100) / 300.0
				cv.cell_bump_10m[idx] = 0.53 + elev_t * 0.22
				cv.cell_heights_10m[idx] = (cv.cell_bump_10m[idx] - 0.50) * 10000.0
				cv.cell_slope_10m[idx] = 15
				cv.cell_dep_10m[idx] = 180
				cv.cell_flow_10m[idx] = 160
				cv.cell_river_10m[idx] = 0

	cv.tree_density = 1.0
	cv.rebuild_trees()
	var child_count: int = cv.trees_mesh_node.get_child_count()
	print("INFO: tree MultiMeshInstance3D count = ", child_count)
	if child_count < 2:
		printerr("FAIL: expected trunk + canopy MultiMeshInstance3Ds")
		quit(1)
		return

	var trunk_mmi: MultiMeshInstance3D = cv.trees_mesh_node.get_child(0)
	var tree_total := trunk_mmi.multimesh.instance_count
	print("INFO: scattered trees = ", tree_total, " (pines=", cv.last_pine_count, ", broadleaf=", cv.last_broadleaf_count, ")")
	if tree_total <= 50 or cv.last_pine_count <= 0 or cv.last_broadleaf_count <= 0:
		printerr("FAIL: expected both pine cones and sphere broadleaf trees")
		quit(1)
		return
	if cv.last_tree_positions.size() != tree_total:
		printerr("FAIL: last_tree_positions mismatch")
		quit(1)
		return

	# Check zero trees sit in ocean (x < 1000), river (2400 <= x < 2600), or cliff (x >= 4000)
	var bad := 0
	for p in cv.last_tree_positions:
		if p.x < 1000.0 or (p.x >= 2400.0 and p.x < 2600.0) or p.x >= 4000.0:
			bad += 1
	if bad > 0:
		printerr("FAIL: ", bad, " trees placed in excluded zone (ocean/river/cliff)")
		quit(1)
		return
	print("PASS: 0 trees in ocean/river/cliff zones")

	# Verify exact 10m cell sample pull
	var s: Dictionary = cv.get_cell_sample(250, 100)
	if int(s.get("river_tier", 0)) != 2 or float(s.get("deposition", -1.0)) < 0.0:
		printerr("FAIL: get_cell_sample did not read 10m arrays properly: ", s)
		quit(1)
		return
	print("PASS: get_cell_sample reads 10m arrays: ", s)

	# Verify density=0 clears trees cleanly
	cv.tree_density = 0.0
	cv.rebuild_trees()
	if cv.last_tree_positions.size() != 0:
		printerr("FAIL: expected 0 trees at density=0")
		quit(1)
		return
	print("PASS: density=0 clears trees cleanly")

	cv.free()
	print("ALL CITY TREE & 10M CHECKS PASSED")
	quit(0)
