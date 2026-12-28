extends RefCounted

## CharacterAppearanceStore.gd
## Human-editable plain-text appearance storage under user://characters/appearances/.
## Format:
##   custom_portrait: no
##   custom_portrait_path: ""
##   face_code: "01030101010100"
##   appearance_code: "020300000002"

const APPEARANCES_DIR := "user://characters/appearances"


static func ensure_dir() -> Error:
	return DirAccess.make_dir_recursive_absolute(APPEARANCES_DIR)


static func sanitize_filename(raw_name: String) -> String:
	var cleaned := raw_name.strip_edges()
	for bad in ["/", "\\", ":", "*", "?", "\"", "<", ">", "|"]:
		cleaned = cleaned.replace(bad, "_")
	cleaned = cleaned.strip_edges()
	return "appearance" if cleaned.is_empty() else cleaned


static func _parse_bool(raw: String) -> bool:
	var v := raw.strip_edges().to_lower()
	return v == "yes" or v == "true" or v == "1"


static func _unquote(raw: String) -> String:
	var s := raw.strip_edges()
	if s.length() >= 2 and ((s.begins_with("\"") and s.ends_with("\"")) or (s.begins_with("'") and s.ends_with("'"))):
		s = s.substr(1, s.length() - 2)
	return s.replace("\\\"", "\"").replace("\\\\", "\\")


static func _quote(raw: String) -> String:
	var escaped := raw.replace("\\", "\\\\").replace("\"", "\\\"")
	return "\"%s\"" % escaped


static func format_text(data: Dictionary) -> String:
	var use_custom := bool(data.get("custom_portrait", false))
	var custom_path := str(data.get("custom_portrait_path", ""))
	var face_code := str(data.get("face_code", ""))
	var app_code := str(data.get("appearance_code", ""))
	var lines: PackedStringArray = [
		"custom_portrait: %s" % ("yes" if use_custom else "no"),
		"custom_portrait_path: %s" % _quote(custom_path),
		"face_code: %s" % _quote(face_code),
		"appearance_code: %s" % _quote(app_code),
	]
	return "\n".join(lines) + "\n"


static func parse_text(text: String) -> Dictionary:
	var result := {
		"custom_portrait": false,
		"custom_portrait_path": "",
		"face_code": "",
		"appearance_code": "",
	}
	for raw_line in text.split("\n"):
		var line := raw_line.strip_edges()
		if line.is_empty() or line.begins_with("#") or line.begins_with("//"):
			continue
		var colon := line.find(":")
		if colon <= 0:
			continue
		var key := line.substr(0, colon).strip_edges().to_lower()
		var val := line.substr(colon + 1).strip_edges()
		match key:
			"custom_portrait", "custom portrait":
				result["custom_portrait"] = _parse_bool(_unquote(val))
			"custom_portrait_path", "path to portrait", "portrait_path":
				result["custom_portrait_path"] = _unquote(val)
			"face_code", "face":
				result["face_code"] = _unquote(val)
			"appearance_code", "appearance":
				result["appearance_code"] = _unquote(val)
	return result


static func save_appearance(name: String, data: Dictionary, allow_overwrite: bool = false) -> Dictionary:
	ensure_dir()
	var clean_name := name.strip_edges()
	if clean_name.is_empty():
		clean_name = "appearance"
	var stem := sanitize_filename(clean_name)
	var candidate := "%s/%s.txt" % [APPEARANCES_DIR, stem]
	var final_name := clean_name
	if not allow_overwrite and FileAccess.file_exists(candidate):
		var suffix := 2
		while FileAccess.file_exists("%s/%s_%d.txt" % [APPEARANCES_DIR, stem, suffix]):
			suffix += 1
		candidate = "%s/%s_%d.txt" % [APPEARANCES_DIR, stem, suffix]
		final_name = "%s (%d)" % [clean_name, suffix]

	var f := FileAccess.open(candidate, FileAccess.WRITE)
	if f == null:
		return { "ok": false, "error": "Could not open appearance file for writing." }
	f.store_string(format_text(data))
	f.close()
	return { "ok": true, "path": candidate, "name": final_name }


static func load_appearance(path: String) -> Dictionary:
	if not FileAccess.file_exists(path):
		return { "ok": false, "error": "Appearance file not found." }
	var text := FileAccess.get_file_as_string(path)
	var data := parse_text(text)
	data["ok"] = true
	data["name"] = path.get_file().get_basename()
	data["_file_path"] = path
	return data


static func list_appearances() -> Array[Dictionary]:
	var results: Array[Dictionary] = []
	ensure_dir()
	var dir := DirAccess.open(APPEARANCES_DIR)
	if dir == null:
		return results
	dir.list_dir_begin()
	var fname := dir.get_next()
	while not fname.is_empty():
		if not dir.current_is_dir() and (fname.ends_with(".txt") or fname.ends_with(".cfg")):
			var full_path := "%s/%s" % [APPEARANCES_DIR, fname]
			var entry := load_appearance(full_path)
			if entry.get("ok", false):
				entry["_file_name"] = fname
				results.append(entry)
		fname = dir.get_next()
	dir.list_dir_end()
	results.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return str(a.get("name", "")).naturalnocasecmp_to(str(b.get("name", ""))) < 0
	)
	return results


static func delete_appearance(path: String) -> Error:
	if not FileAccess.file_exists(path):
		return ERR_FILE_NOT_FOUND
	return DirAccess.remove_absolute(path)


static func load_custom_image(path: String) -> Dictionary:
	var clean_path := path.strip_edges()
	if clean_path.is_empty():
		return { "ok": false, "error": "Custom portrait path is empty." }
	if not FileAccess.file_exists(clean_path):
		return { "ok": false, "error": "Image file not found: %s" % clean_path }

	var img := Image.new()
	var err := img.load(clean_path)
	if err != OK or img.is_empty():
		return { "ok": false, "error": "Could not load image (err=%d): %s" % [err, clean_path] }

	return {
		"ok": true,
		"texture": ImageTexture.create_from_image(img),
		"path": clean_path,
		"error": "",
	}
