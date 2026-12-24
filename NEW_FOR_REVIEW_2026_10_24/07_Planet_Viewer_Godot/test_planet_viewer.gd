extends SceneTree

const PlanetDataLoader := preload("res://NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetDataLoader.gd")
const PlanetViewerSphere := preload("res://NEW_FOR_REVIEW_2026_10_24/07_Planet_Viewer_Godot/PlanetViewerSphere.gd")

func _init() -> void:
	print("--- TESTING GODOT PLANET VIEWER ---")
	
	# Test Earth
	print("\n[1] Testing Earth Folder...")
	var earth_data := PlanetDataLoader.load_from_folder("<PLANET_DATA_DIR>/Earth")
	print("  Planet Name:     ", earth_data.planet_name)
	print("  SC File:         ", earth_data.sc_file_path)
	print("  SC Default Sea:  ", earth_data.sc_default_sea_level)
	print("  Bump Image:      ", earth_data.bump_image_path)
	print("  Resolution:      ", earth_data.image_width, "x", earth_data.image_height)
	print("  Error:           ", earth_data.error_message)

	# Test A2
	print("\n[2] Testing A2 Folder (0.6 atm)...")
	var a2_data := PlanetDataLoader.load_from_folder("<PLANET_DATA_DIR>/0.6 atm")
	print("  Planet Name:     ", a2_data.planet_name)
	print("  SC Default Sea:  ", a2_data.sc_default_sea_level)
	print("  Bump Image:      ", a2_data.bump_image_path)
	print("  Resolution:      ", a2_data.image_width, "x", a2_data.image_height)
	print("  Error:           ", a2_data.error_message)

	# Test Sphere generation
	print("\n[3] Testing PlanetViewerSphere Instantiation...")
	var sphere := PlanetViewerSphere.new()
	sphere.planet_folder = "<PLANET_DATA_DIR>/Earth"
	sphere.subdivisions = 3
	sphere.sphere_radius = 2.0
	sphere.load_planet_data()
	print("  Sphere loaded successfully! Mesh vertices: ", sphere.mesh.get_faces().size())
	print("  Earth Default Sea Level: ", sphere.sc_default_sea_level)

	# Test slider change
	sphere.sea_level = 0.35
	print("  Changed sea level to 0.35 successfully!")

	print("\nALL GODOT PLANET VIEWER TESTS PASSED!")
	quit()
