extends Node

## SessionConfig.gd
## Autoload singleton managing planet configuration profiles, calendar starting date validation,
## and active session parameters across Main Menu, Planet Editor, and the Desk Simulation.

const CONFIG_DIR := "user://planet_configs"
const CURRENT_GAME_SAVE_VERSION := 2
const CURRENT_GAME_SAVE_LABEL := "v2 · Planetary"

const MONTH_NAMES: Array[String] = [
	"", "January", "February", "March", "April", "May", "June",
	"July", "August", "September", "October", "November", "December"
]

# Default Planet Locations
const DEFAULT_EARTH_FOLDER := "C:/Users/User/Desktop/CAPITALIST/Earth/"
const DEFAULT_A2_FOLDER := "res://assets/0.6 atm"

# Current Session Parameters
var selected_config_name: String = "Earth (Default)"
var planet_folder: String = DEFAULT_EARTH_FOLDER
var planet_body_name: String = "Earth"
var planet_sea_level: float = 0.5604
var sc_default_sea_level: float = 0.5604
var planet_radius_km: float = 6378.14

# Astronomical & Planetary Time Parameters
var rotation_period_hours: float = 23.9344694
var orbital_period_days: float = 365.25636
var orbital_eccentricity: float = 0.0167
var is_tidally_locked: bool = false
var climate_seed: int = 0

var starting_date_str: String = "01/01/12025"
var starting_day: int = 1
var starting_month: int = 1
var starting_year: int = 12025

# Pending save file to load on scene transition
var pending_load_save_path: String = ""

# Active Player Character & Play Mode (configured in Starting Menu -> YOU tab)
var session_configured: bool = false
var has_character: bool = true
var godseye_enabled: bool = false
var superman_enabled: bool = false
var player_character: Dictionary = {}


func _ready() -> void:
	_ensure_config_directory()
	_seed_default_configs_if_needed()


func _ensure_config_directory() -> void:
	if not DirAccess.dir_exists_absolute(CONFIG_DIR):
		DirAccess.make_dir_recursive_absolute(CONFIG_DIR)


func _seed_default_configs_if_needed() -> void:
	var configs := get_saved_planet_configs()
	var earth_found := false
	var a2_found := false

	var locked_found := false
	for cfg in configs:
		var name_str: String = cfg.get("name", "")
		if name_str == "Earth (Default)":
			earth_found = true
			# Upgrade legacy 0.559 Earth datum (sat inside 142/143 shallow-sea dither) to 0.5604
			if absf(float(cfg.get("sea_level", 0.0)) - 0.559) < 0.0001 and absf(float(cfg.get("sc_default_sea_level", 0.0)) - 0.559) < 0.0001:
				cfg["sea_level"] = 0.5604
				cfg["sc_default_sea_level"] = 0.5604
				save_planet_config(cfg)
		elif name_str == "A2 (Desert World)":
			a2_found = true
		elif name_str.contains("Tidally Locked") or name_str.contains("Eyeball"):
			locked_found = true

	if not earth_found:
		save_planet_config({
			"name": "Earth (Default)",
			"folder": DEFAULT_EARTH_FOLDER,
			"body_name": "Earth",
			"sea_level": 0.5604,
			"sc_default_sea_level": 0.5604,
			"radius_km": 6378.14,
			"sc_file": "SolarSys.sc",
			"bump_texture": "Earth_bump.png",
			"rotation_period_hours": 23.9344694,
			"orbital_period_days": 365.25636,
			"orbital_eccentricity": 0.0167,
			"is_tidally_locked": false,
			"description": "Standard Earth datum (72.1% ocean cover, 24h solar day, 365.25d year)"
		})

	if not a2_found:
		save_planet_config({
			"name": "A2 (Desert World)",
			"folder": DEFAULT_A2_FOLDER,
			"body_name": "A2",
			"sea_level": 0.183,
			"sc_default_sea_level": 0.183,
			"radius_km": 9089.0,
			"sc_file": "RS 0-8-6084306-569-1-6-224483-4959.sc",
			"bump_texture": "surface_bump.png",
			"rotation_period_hours": 38.0,
			"orbital_period_days": 482.0,
			"orbital_eccentricity": 0.042,
			"is_tidally_locked": false,
			"description": "Arid super-earth desert world (7.8% ocean cover, 38h rotation, 482d year)"
		})

	if not locked_found:
		save_planet_config({
			"name": "Eyeball World (Tidally Locked)",
			"folder": DEFAULT_A2_FOLDER,
			"body_name": "Proxima b",
			"sea_level": 0.420,
			"sc_default_sea_level": 0.420,
			"radius_km": 7150.0,
			"sc_file": "Proxima_b.sc",
			"bump_texture": "surface_bump.png",
			"rotation_period_hours": 268.8,
			"orbital_period_days": 11.2,
			"orbital_eccentricity": 0.10,
			"is_tidally_locked": true,
			"description": "Tidally locked world. Sun fixed at zenith; libration wobble sways star by 11.5 deg; 24h circadian shift schedule."
		})


# -----------------------------------------------------------------------------
# PLANET CONFIG STORAGE (JSON)
# -----------------------------------------------------------------------------

func sanitize_filename(raw_name: String) -> String:
	var invalid := ["/", "\\", ":", "*", "?", "\"", "<", ">", "|"]
	var result := raw_name
	for c in invalid:
		result = result.replace(c, "_")
	return result.strip_edges()


func get_saved_planet_configs() -> Array[Dictionary]:
	var result: Array[Dictionary] = []
	_ensure_config_directory()

	var dir := DirAccess.open(CONFIG_DIR)
	if dir == null:
		return result

	dir.list_dir_begin()
	var file_name := dir.get_next()
	while not file_name.is_empty():
		if not dir.current_is_dir() and file_name.ends_with(".json"):
			var full_path := CONFIG_DIR + "/" + file_name
			var f := FileAccess.open(full_path, FileAccess.READ)
			if f != null:
				var json_str := f.get_as_text()
				f.close()
				var parsed = JSON.parse_string(json_str)
				if parsed is Dictionary:
					if not parsed.has("file_path"):
						parsed["file_path"] = full_path
					result.append(parsed)
		file_name = dir.get_next()

	result.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return str(a.get("name", "")).naturalnocasecmp_to(str(b.get("name", ""))) < 0
	)
	return result


func save_planet_config(cfg: Dictionary) -> bool:
	_ensure_config_directory()
	var cfg_name: String = str(cfg.get("name", "")).strip_edges()
	if cfg_name.is_empty():
		return false

	var filename := sanitize_filename(cfg_name) + ".json"
	var path := CONFIG_DIR + "/" + filename

	cfg["name"] = cfg_name
	cfg["saved_at"] = Time.get_datetime_string_from_system()

	var json_str := JSON.stringify(cfg, "\t")
	var file := FileAccess.open(path, FileAccess.WRITE)
	if file == null:
		push_error("Failed to write planet config to: " + path)
		return false

	file.store_string(json_str)
	file.close()
	return true


func load_planet_config(cfg_name: String) -> Dictionary:
	var filename := sanitize_filename(cfg_name) + ".json"
	var path := CONFIG_DIR + "/" + filename
	if not FileAccess.file_exists(path):
		return {}

	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		return {}

	var json_str := file.get_as_text()
	file.close()

	var parsed = JSON.parse_string(json_str)
	return parsed if parsed is Dictionary else {}


# -----------------------------------------------------------------------------
# CALENDAR DATE VALIDATION (DD/MM/YYYY)
# -----------------------------------------------------------------------------

func is_leap_year(year: int) -> bool:
	if year % 400 == 0:
		return true
	if year % 100 == 0:
		return false
	return year % 4 == 0


func get_days_in_month(month: int, year: int) -> int:
	match month:
		1, 3, 5, 7, 8, 10, 12:
			return 31
		4, 6, 9, 11:
			return 30
		2:
			return 29 if is_leap_year(year) else 28
		_:
			return 0


func validate_date_string(date_str: String) -> Dictionary:
	var raw := date_str.strip_edges()
	if raw.is_empty():
		return {"valid": false, "error": "Date field is empty."}

	# Normalize delimiters to '/'
	var normalized := raw.replace(".", "/").replace("-", "/")
	var parts := normalized.split("/", false)

	if parts.size() != 3:
		return {"valid": false, "error": "Date must be in DD/MM/YYYY format."}

	var d_str := parts[0].strip_edges()
	var m_str := parts[1].strip_edges()
	var y_str := parts[2].strip_edges()

	if not d_str.is_valid_int() or not m_str.is_valid_int() or not y_str.is_valid_int():
		return {"valid": false, "error": "Day, Month, and Year must be integer numbers."}

	var day := int(d_str)
	var month := int(m_str)
	var year := int(y_str)

	if year <= 0:
		return {"valid": false, "error": "Year must be greater than 0 (e.g., 00025 or 12026)."}

	if month < 1 or month > 12:
		return {"valid": false, "error": "Month must be between 01 and 12."}

	var max_days: int = get_days_in_month(month, year)
	if day < 1 or day > max_days:
		var m_name: String = MONTH_NAMES[month] if month < MONTH_NAMES.size() else "month"
		return {
			"valid": false,
			"error": "Day %d is invalid for %s (1..%d days%s)." % [
				day, m_name, max_days, " (Leap Year)" if (month == 2 and is_leap_year(year)) else ""
			]
		}

	var m_name_valid: String = MONTH_NAMES[month] if month < MONTH_NAMES.size() else "month"
	var formatted: String = "%02d/%02d/%05d" % [day, month, year]
	var verbose: String = "%s %d, %05d" % [m_name_valid, day, year]

	return {
		"valid": true,
		"day": day,
		"month": month,
		"year": year,
		"formatted": formatted,
		"verbose": verbose,
		"error": ""
	}


static func generate_random_climate_seed() -> int:
	var rng := RandomNumberGenerator.new()
	rng.randomize()
	return rng.randi_range(100000000, 999999999)


static func inspect_save_file_header(path: String) -> Dictionary:
	var info := {
		"valid": false,
		"save_version": 0,
		"game_save_version": 1,
		"game_save_label": "v1 (Pre-Planetary)",
		"game_version": "legacy",
		"is_outdated": true,
		"is_newer": false,
		"body_name": "",
		"climate_seed": 0,
		"region_count": 0
	}
	if not FileAccess.file_exists(path):
		return info

	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return info
	var text := f.get_as_text()
	f.close()

	var parsed = JSON.parse_string(text)
	if not (parsed is Dictionary):
		return info

	info["valid"] = true
	info["save_version"] = int(parsed.get("save_version", 1))
	var gsv := int(parsed.get("game_save_version", 0))
	var meta: Dictionary = parsed.get("metadata", {}) if parsed.get("metadata") is Dictionary else {}
	if gsv <= 0 and meta.has("game_save_version"):
		gsv = int(meta.get("game_save_version", 0))
	if gsv <= 0:
		gsv = 1 # Pre-v2 saves had no in-game save version tag
	info["game_save_version"] = gsv
	info["is_outdated"] = gsv < CURRENT_GAME_SAVE_VERSION
	info["is_newer"] = gsv > CURRENT_GAME_SAVE_VERSION
	info["game_version"] = str(parsed.get("game_version", "pre-0.0.7"))
	if parsed.has("game_save_label") and not str(parsed["game_save_label"]).is_empty():
		info["game_save_label"] = str(parsed["game_save_label"])
	elif gsv == 1:
		info["game_save_label"] = "v1 (Legacy)"
	elif gsv == CURRENT_GAME_SAVE_VERSION:
		info["game_save_label"] = CURRENT_GAME_SAVE_LABEL
	else:
		info["game_save_label"] = "v%d" % gsv

	var world: Dictionary = parsed.get("world", {}) if parsed.get("world") is Dictionary else {}
	var rt: Dictionary = world.get("planet_runtime", {}) if world.get("planet_runtime") is Dictionary else {}
	var cur_p: Dictionary = rt.get("current_planet", {}) if rt.get("current_planet") is Dictionary else {}
	info["body_name"] = str(cur_p.get("body_name", ""))
	if meta.has("climate_seed"):
		info["climate_seed"] = int(meta.get("climate_seed", 0))
	elif rt.has("climate_seed"):
		info["climate_seed"] = int(rt.get("climate_seed", 0))
	elif cur_p.has("climate_seed"):
		info["climate_seed"] = int(cur_p.get("climate_seed", 0))
	if world.get("regions") is Array:
		info["region_count"] = (world["regions"] as Array).size()
	return info


# -----------------------------------------------------------------------------
# ACTIVE SESSION CONFIGURATION
# -----------------------------------------------------------------------------

func set_session_parameters(cfg: Dictionary, date_result: Dictionary, in_climate_seed: Variant = null) -> void:
	if cfg.has("name"):
		selected_config_name = str(cfg["name"])
	if cfg.has("folder"):
		planet_folder = str(cfg["folder"])
	if cfg.has("body_name"):
		planet_body_name = str(cfg["body_name"])
	if cfg.has("sea_level"):
		planet_sea_level = float(cfg["sea_level"])
	if cfg.has("sc_default_sea_level") and float(cfg["sc_default_sea_level"]) > 0.0:
		sc_default_sea_level = float(cfg["sc_default_sea_level"])
	elif cfg.has("body_name") and str(cfg["body_name"]).to_lower().contains("earth"):
		sc_default_sea_level = 0.5604
	elif cfg.has("body_name") and str(cfg["body_name"]).to_lower().contains("a2"):
		sc_default_sea_level = 0.183
	else:
		sc_default_sea_level = 0.5604
	if cfg.has("radius_km"):
		planet_radius_km = float(cfg["radius_km"])

	# Astronomical Time Parameters
	if cfg.has("rotation_period_hours"):
		rotation_period_hours = float(cfg["rotation_period_hours"])
	else:
		rotation_period_hours = 23.9344694
	if cfg.has("orbital_period_days"):
		orbital_period_days = float(cfg["orbital_period_days"])
	else:
		orbital_period_days = 365.25636
	if cfg.has("orbital_eccentricity"):
		orbital_eccentricity = float(cfg["orbital_eccentricity"])
	else:
		orbital_eccentricity = 0.0167
	if cfg.has("is_tidally_locked"):
		is_tidally_locked = bool(cfg["is_tidally_locked"])
	else:
		is_tidally_locked = false

	if in_climate_seed != null:
		var s_str := str(in_climate_seed).strip_edges()
		if s_str.is_valid_int():
			climate_seed = maxi(0, int(s_str))
		elif not s_str.is_empty():
			climate_seed = int(abs(s_str.hash()))
		else:
			climate_seed = generate_random_climate_seed()
	elif cfg.has("climate_seed") and int(cfg["climate_seed"]) > 0:
		climate_seed = int(cfg["climate_seed"])
	elif climate_seed <= 0:
		climate_seed = generate_random_climate_seed()

	if date_result.get("valid", false):
		starting_day = int(date_result["day"])
		starting_month = int(date_result["month"])
		starting_year = int(date_result["year"])
		starting_date_str = str(date_result["formatted"])


func get_current_session_config() -> Dictionary:
	return {
		"config_name": selected_config_name,
		"planet_folder": planet_folder,
		"planet_body_name": planet_body_name,
		"planet_sea_level": planet_sea_level,
		"sc_default_sea_level": sc_default_sea_level,
		"planet_radius_km": planet_radius_km,
		"rotation_period_hours": rotation_period_hours,
		"orbital_period_days": orbital_period_days,
		"orbital_eccentricity": orbital_eccentricity,
		"is_tidally_locked": is_tidally_locked,
		"climate_seed": climate_seed,
		"starting_date_str": starting_date_str,
		"starting_day": starting_day,
		"starting_month": starting_month,
		"starting_year": starting_year,
		"session_configured": session_configured,
		"has_character": has_character,
		"godseye_enabled": godseye_enabled,
		"superman_enabled": superman_enabled,
		"player_character": player_character.duplicate(true)
	}


# -----------------------------------------------------------------------------
# PLAYER CHARACTER & GODSEYE / OBSERVER MODE STATE
# -----------------------------------------------------------------------------

func set_player_character_state(meta: Dictionary) -> void:
	session_configured = true
	has_character = bool(meta.get("has_character", true))
	godseye_enabled = true if not has_character else bool(meta.get("godseye_enabled", false))
	superman_enabled = bool(meta.get("superman_enabled", false)) if has_character else false
	player_character = meta.duplicate(true)
	player_character["has_character"] = has_character
	player_character["godseye_enabled"] = godseye_enabled
	player_character["superman_enabled"] = superman_enabled


func get_player_character_state() -> Dictionary:
	return player_character.duplicate(true)


func is_observer_mode() -> bool:
	return session_configured and not has_character


func has_godseye() -> bool:
	return (not has_character) or godseye_enabled


func descend_as_character(meta: Dictionary, keep_godseye: bool) -> void:
	var updated := meta.duplicate(true)
	updated["has_character"] = true
	updated["godseye_enabled"] = keep_godseye
	set_player_character_state(updated)


func set_pending_load(path: String) -> void:
	pending_load_save_path = path
	sync_from_save_file(path)


func clear_pending_load() -> void:
	pending_load_save_path = ""


func sync_from_save_file(path: String) -> bool:
	if not FileAccess.file_exists(path):
		return false

	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		return false

	var text := file.get_as_text()
	file.close()

	var parsed = JSON.parse_string(text)
	if not (parsed is Dictionary):
		return false

	var world: Dictionary = parsed.get("world", {})
	var rt: Dictionary = world.get("planet_runtime", {})
	var current_planet: Dictionary = rt.get("current_planet", {})

	if current_planet.has("body_name") and not str(current_planet["body_name"]).is_empty():
		planet_body_name = str(current_planet["body_name"])
		selected_config_name = planet_body_name

	if current_planet.has("radius_km"):
		planet_radius_km = float(current_planet["radius_km"])

	if rt.has("sc_default_sea_level") and float(rt["sc_default_sea_level"]) > 0.0:
		sc_default_sea_level = float(rt["sc_default_sea_level"])
	elif planet_body_name.to_lower().contains("earth"):
		sc_default_sea_level = 0.5604
	elif planet_body_name.to_lower().contains("a2"):
		sc_default_sea_level = 0.183
	elif current_planet.has("surface_sea_level") and float(current_planet["surface_sea_level"]) > 0.0:
		sc_default_sea_level = float(current_planet["surface_sea_level"])
	else:
		sc_default_sea_level = 0.5604

	if rt.has("committed_sea_level"):
		planet_sea_level = float(rt["committed_sea_level"])
	elif current_planet.has("surface_sea_level"):
		planet_sea_level = float(current_planet["surface_sea_level"])

	if current_planet.has("bump_texture_path"):
		var bump_str := str(current_planet["bump_texture_path"])
		var folder_str := bump_str.get_base_dir()
		if not folder_str.is_empty():
			planet_folder = folder_str

	var meta: Dictionary = parsed.get("metadata", {}) if parsed.get("metadata") is Dictionary else {}
	if meta.has("climate_seed"):
		climate_seed = int(meta.get("climate_seed", 0))
	elif rt.has("climate_seed"):
		climate_seed = int(rt.get("climate_seed", 0))
	elif current_planet.has("climate_seed"):
		climate_seed = int(current_planet.get("climate_seed", 0))
	else:
		climate_seed = 0

	if parsed.has("player_character") and parsed["player_character"] is Dictionary:
		set_player_character_state(parsed["player_character"])

	return true
