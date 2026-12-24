@tool
class_name PlanetDataLoader
extends RefCounted

## Utility for discovering and loading Planet SC files and Bump Map images.
## Convention: In the target folder, the bump map is named "<PlanetName>_bump.png"
## (e.g. "A2_bump.png" -> Planet "A2", "Earth_bump.png" -> Planet "Earth").

class PlanetFolderData:
	var planet_name: String = ""
	var sc_file_path: String = ""
	var bump_image_path: String = ""
	var sc_default_sea_level: float = 0.5
	var bump_height_km: float = 15.0
	var bump_offset_km: float = 3.0
	var heightmap_image: Image = null
	var is_16_bit: bool = false
	var image_width: int = 0
	var image_height: int = 0
	var error_message: String = ""


static func load_from_folder(folder_path: String) -> PlanetFolderData:
	var data := PlanetFolderData.new()
	var clean_path := folder_path.strip_edges().replace("\\", "/")
	
	var dir := DirAccess.open(clean_path)
	if dir == null:
		data.error_message = "Cannot open folder: " + clean_path
		return data

	# 1. Scan for <PlanetName>_bump.png (Priority 1: exact planet name prefix ending in _bump.png)
	dir.list_dir_begin()
	var file_name := dir.get_next()
	var bump_file := ""
	var sc_file := ""
	var detected_name := ""
	var fallback_bump_file := ""

	while file_name != "":
		if not dir.current_is_dir():
			var lower_name := file_name.to_lower()
			if lower_name.ends_with("_bump.png"):
				var idx := lower_name.find("_bump.png")
				var prefix := file_name.substr(0, idx)
				if prefix.to_lower() != "surface":
					bump_file = file_name
					detected_name = prefix
				else:
					fallback_bump_file = file_name
			elif lower_name.ends_with(".sc"):
				sc_file = file_name
		file_name = dir.get_next()
	dir.list_dir_end()

	if bump_file == "" and fallback_bump_file != "":
		bump_file = fallback_bump_file
		detected_name = clean_path.get_file()

	if bump_file == "":
		data.error_message = "No '*_bump.png' found in folder: " + clean_path
		return data

	# If no planet name extracted from filename, use directory basename
	if detected_name == "":
		detected_name = clean_path.get_file()

	data.planet_name = detected_name
	data.bump_image_path = clean_path.path_join(bump_file)
	data.sc_file_path = clean_path.path_join(sc_file) if sc_file != "" else ""

	# 2. Parse .sc file to find default seaLevel and dimensions
	if data.sc_file_path != "":
		_parse_sc_file(data)
	else:
		data.sc_default_sea_level = 0.5

	# 3. Load Heightmap Image
	var img := Image.new()
	var err := img.load(data.bump_image_path)
	if err != OK:
		data.error_message = "Failed to load image: " + data.bump_image_path
		return data

	data.image_width = img.get_width()
	data.image_height = img.get_height()
	var img_format := img.get_format()
	data.is_16_bit = (img_format == Image.FORMAT_RH or img_format == Image.FORMAT_RF)

	# Store image reference for sampling
	data.heightmap_image = img
	return data


static func _parse_sc_file(data: PlanetFolderData) -> void:
	var f := FileAccess.open(data.sc_file_path, FileAccess.READ)
	if f == null:
		return

	var text := f.get_as_text()
	f.close()

	# Remove comments
	var clean_text := text
	var target_planet := data.planet_name.to_lower()

	# Find block matching Planet "<target_planet>" or Planet\t"<target_planet>"
	var lines := clean_text.split("\n")
	var inside_target_planet := false
	var brace_depth := 0
	var found_sea_level := false

	var bump_h: float = 15.0
	var bump_o: float = 3.0
	var sea_lvl: float = -1.0

	for line in lines:
		var trimmed := line.strip_edges()
		if trimmed.begins_with("//") or trimmed.begins_with("/*"):
			continue

		var comment_idx := trimmed.find("//")
		if comment_idx >= 0:
			trimmed = trimmed.substr(0, comment_idx).strip_edges()

		var clean_line := trimmed.replace("\t", " ")
		var lower_line := clean_line.to_lower()

		if not inside_target_planet:
			if (lower_line.begins_with("planet") or lower_line.begins_with("dwarfplanet")):
				# Check for exact planet name in quotes: e.g. "A2" or "Earth"
				if ("\"" + target_planet + "\"") in lower_line or ("\"" + target_planet + "/") in lower_line or ("/" + target_planet + "\"") in lower_line:
					inside_target_planet = true
					brace_depth = 0
		else:
			if "{" in clean_line:
				brace_depth += clean_line.count("{")
			if "}" in clean_line:
				brace_depth -= clean_line.count("}")
				if brace_depth <= 0:
					inside_target_planet = false
					break

			# Look for seaLevel
			if lower_line.begins_with("sealevel"):
				var parts := clean_line.split(" ", false)
				if parts.size() >= 2:
					sea_lvl = parts[1].to_float()
					found_sea_level = true

			# Look for BumpHeight
			if lower_line.begins_with("bumpheight"):
				var parts := clean_line.split(" ", false)
				if parts.size() >= 2:
					bump_h = parts[1].to_float()

			# Look for BumpOffset
			if lower_line.begins_with("bumpoffset"):
				var parts := clean_line.split(" ", false)
				if parts.size() >= 2:
					bump_o = parts[1].to_float()

	data.bump_height_km = bump_h
	data.bump_offset_km = bump_o

	if found_sea_level and sea_lvl >= 0.0:
		data.sc_default_sea_level = sea_lvl
	elif bump_h > 0.0 and bump_o > 0.0:
		data.sc_default_sea_level = bump_o / bump_h
	else:
		data.sc_default_sea_level = 0.559


## Samples the normalized height [0.0, 1.0] from a spherical unit normal (X, Y, Z).
static func sample_height_from_normal(img: Image, n: Vector3) -> float:
	if img == null:
		return 0.5

	var norm_n := n.normalized()
	var lon := atan2(norm_n.z, norm_n.x)
	var lat := asin(clampf(norm_n.y, -1.0, 1.0))

	var u := lon / TAU + 0.5
	var v := 0.5 - lat / PI

	u = fposmod(u, 1.0)
	v = clampf(v, 0.0, 1.0)

	var px := int(u * float(img.get_width() - 1))
	var py := int(v * float(img.get_height() - 1))

	var col := img.get_pixel(px, py)
	# Luminance / Grayscale value
	return (col.r + col.g + col.b) / 3.0
