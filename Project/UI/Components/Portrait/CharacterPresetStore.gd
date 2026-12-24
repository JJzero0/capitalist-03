extends RefCounted

## CharacterPresetStore.gd
## Saves, lists, loads, and deletes character portrait/biology presets under user://characters/.

const CHARACTERS_DIR := "user://characters"


static func ensure_dir() -> Error:
	return DirAccess.make_dir_recursive_absolute(CHARACTERS_DIR)


static func sanitize_filename(raw_name: String) -> String:
	var cleaned := raw_name.strip_edges()
	for bad in ["/", "\\", ":", "*", "?", "\"", "<", ">", "|"]:
		cleaned = cleaned.replace(bad, "_")
	cleaned = cleaned.strip_edges()
	return "character" if cleaned.is_empty() else cleaned


static func resolve_unique_path(base_name: String, allow_overwrite: bool = false) -> Dictionary:
	ensure_dir()
	var stem := sanitize_filename(base_name)
	var candidate := "%s/%s.json" % [CHARACTERS_DIR, stem]
	if allow_overwrite or not FileAccess.file_exists(candidate):
		return { "path": candidate, "display_name": base_name.strip_edges() }

	var suffix := 2
	while FileAccess.file_exists("%s/%s_%d.json" % [CHARACTERS_DIR, stem, suffix]):
		suffix += 1
	var final_stem := "%s_%d" % [stem, suffix]
	return {
		"path": "%s/%s.json" % [CHARACTERS_DIR, final_stem],
		"display_name": "%s (%d)" % [base_name.strip_edges(), suffix],
	}


static func save_preset(preset: Dictionary, allow_overwrite: bool = false) -> Dictionary:
	var raw_name := str(preset.get("name", "Character")).strip_edges()
	if raw_name.is_empty():
		raw_name = "Character"
	var target := resolve_unique_path(raw_name, allow_overwrite)
	var data := preset.duplicate(true)
	data["name"] = target["display_name"]
	data["saved_at_unix"] = int(Time.get_unix_time_from_system())

	var f := FileAccess.open(target["path"], FileAccess.WRITE)
	if f == null:
		return { "ok": false, "error": "Could not open file for writing." }
	f.store_string(JSON.stringify(data, "\t"))
	f.close()
	return { "ok": true, "path": target["path"], "name": data["name"] }


static func list_presets() -> Array[Dictionary]:
	var results: Array[Dictionary] = []
	ensure_dir()
	var dir := DirAccess.open(CHARACTERS_DIR)
	if dir == null:
		return results
	dir.list_dir_begin()
	var fname := dir.get_next()
	while not fname.is_empty():
		if not dir.current_is_dir() and fname.ends_with(".json"):
			var full_path := "%s/%s" % [CHARACTERS_DIR, fname]
			var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(full_path))
			if parsed is Dictionary:
				var entry: Dictionary = parsed.duplicate(true)
				entry["_file_path"] = full_path
				entry["_file_name"] = fname
				results.append(entry)
		fname = dir.get_next()
	dir.list_dir_end()
	results.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return str(a.get("name", "")).naturalnocasecmp_to(str(b.get("name", ""))) < 0
	)
	return results


static func delete_preset(file_path: String) -> Error:
	if not FileAccess.file_exists(file_path):
		return ERR_FILE_NOT_FOUND
	return DirAccess.remove_absolute(file_path)
