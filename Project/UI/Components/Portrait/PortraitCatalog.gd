class_name PortraitCatalog
extends RefCounted

## PortraitCatalog.gd
## Pure CC0 layered SVG portrait catalog and 3.5:4.5 composer powered by Lorelei SVG components.
## Separates immutable Face traits from mutable Appearance traits, each encoded as simple 2-digit index strings.

const PARTS_PATH := "res://assets/portraits/lorelei_parts.json"

# Exact 3.5 : 4.5 (= 7 : 9) portrait crop inside Lorelei's 980x980 space, cutting cleanly at neck/shoulders.
const SVG_VIEWBOX_X := 119
const SVG_VIEWBOX_Y := 0
const SVG_VIEWBOX_W := 742  # 106 * 7
const SVG_VIEWBOX_H := 954  # 106 * 9
const ASPECT_RATIO := 3.5 / 4.5

const SKIN_PALETTE: Array[Dictionary] = [
	{ "name": "01 Porcelain",  "hex": "ffe3cf" },
	{ "name": "02 Ivory",      "hex": "fbd2b4" },
	{ "name": "03 Peach",      "hex": "f5c19b" },
	{ "name": "04 Warm Beige", "hex": "eab084" },
	{ "name": "05 Olive",      "hex": "deb089" },
	{ "name": "06 Golden Tan", "hex": "d89968" },
	{ "name": "07 Bronze",     "hex": "c68150" },
	{ "name": "08 Caramel",    "hex": "b46b3e" },
	{ "name": "09 Chestnut",   "hex": "9c5630" },
	{ "name": "10 Umber",      "hex": "824325" },
	{ "name": "11 Espresso",   "hex": "66331c" },
	{ "name": "12 Deep Ebony", "hex": "4b2515" },
]

const HAIR_PALETTE: Array[Dictionary] = [
	{ "name": "01 Jet Black",     "hex": "1c1917" },
	{ "name": "02 Soft Black",    "hex": "2c221e" },
	{ "name": "03 Dark Brown",    "hex": "4a312c" },
	{ "name": "04 Chestnut",      "hex": "6f422b" },
	{ "name": "05 Auburn",        "hex": "8d3b24" },
	{ "name": "06 Ginger",        "hex": "b8552a" },
	{ "name": "07 Honey Brown",   "hex": "9f7140" },
	{ "name": "08 Dark Blonde",   "hex": "b89352" },
	{ "name": "09 Golden Blonde", "hex": "d8b86a" },
	{ "name": "10 Ash Blonde",    "hex": "cbbba0" },
	{ "name": "11 Silver Grey",   "hex": "9e9e9e" },
	{ "name": "12 White",         "hex": "e5e5e5" },
]

const BACKDROP_PALETTE: Array[Dictionary] = [
	{ "name": "01 Warm Cream",   "hex": "efeadd" },
	{ "name": "02 Passport Blue","hex": "d8e3ec" },
	{ "name": "03 Sage Grey",    "hex": "d8e2dc" },
	{ "name": "04 Soft Sand",    "hex": "e8dcc8" },
	{ "name": "05 Slate Mist",   "hex": "cbd5e1" },
	{ "name": "06 Dusty Rose",   "hex": "e8d4d4" },
	{ "name": "07 Pale Ochre",   "hex": "eadcb9" },
	{ "name": "08 Studio Dark",  "hex": "2c3340" },
	{ "name": "09 Deep Navy",    "hex": "1f2b3d" },
	{ "name": "10 Crisp White",  "hex": "f8fafc" },
]

# Fixed 2-digit pair schemas (index in array = pair position in code string).
const FACE_FIELDS: Array[Dictionary] = [
	{ "key": "head",     "label": "Head",     "min": 1, "part": "head" },
	{ "key": "skin",     "label": "Skin",     "min": 1, "palette": "skin" },
	{ "key": "eyes",     "label": "Eyes",     "min": 1, "part": "eyes" },
	{ "key": "eyebrows", "label": "Eyebrows", "min": 1, "part": "eyebrows" },
	{ "key": "nose",     "label": "Nose",     "min": 1, "part": "nose" },
	{ "key": "mouth",    "label": "Mouth",    "min": 1, "part": "mouth" },
	{ "key": "freckles", "label": "Freckles", "min": 0, "part": "freckles" },
]

const APPEARANCE_FIELDS: Array[Dictionary] = [
	{ "key": "hair",       "label": "Hair",       "min": 0, "part": "hair" },
	{ "key": "hair_color", "label": "Hair Color", "min": 1, "palette": "hair" },
	{ "key": "beard",      "label": "Beard",      "min": 0, "part": "beard" },
	{ "key": "glasses",    "label": "Glasses",    "min": 0, "part": "glasses" },
	{ "key": "earrings",   "label": "Earrings",   "min": 0, "part": "earrings" },
	{ "key": "backdrop",   "label": "Backdrop",   "min": 1, "palette": "backdrop" },
]

static var _cache: Dictionary = {}
static var _field_max_cache: Dictionary = {}


static func ensure_loaded() -> Dictionary:
	if not _cache.is_empty():
		return _cache
	if not FileAccess.file_exists(PARTS_PATH):
		push_error("PortraitCatalog: Missing catalog file at %s" % PARTS_PATH)
		return _cache
	var text := FileAccess.get_file_as_string(PARTS_PATH)
	var parsed: Variant = JSON.parse_string(text)
	if parsed is Dictionary:
		_cache = parsed
		_field_max_cache.clear()
	else:
		push_error("PortraitCatalog: Failed to parse JSON from %s" % PARTS_PATH)
	return _cache


static func get_field_max(field: Dictionary) -> int:
	var key: String = str(field.get("key", ""))
	if not key.is_empty() and _field_max_cache.has(key):
		return int(_field_max_cache[key])
	var max_v := 0
	if field.has("part"):
		var data := ensure_loaded()
		var part_name: String = field["part"]
		var items: Array = data.get(part_name, [])
		max_v = items.size()
	elif field.has("palette"):
		match field["palette"]:
			"skin": max_v = SKIN_PALETTE.size()
			"hair": max_v = HAIR_PALETTE.size()
			"backdrop": max_v = BACKDROP_PALETTE.size()
	if not key.is_empty() and (max_v > 0 or not _cache.is_empty()):
		_field_max_cache[key] = max_v
	return max_v


static func get_option_labels(field: Dictionary) -> Array[String]:
	var labels: Array[String] = []
	var data := ensure_loaded()
	if int(field["min"]) == 0:
		labels.append("00 - None")
	if field.has("part"):
		var items: Array = data.get(field["part"], [])
		for i in range(items.size()):
			var raw_id: String = str(items[i].get("id", "variant%02d" % (i + 1)))
			labels.append("%02d - %s" % [i + 1, _prettify_id(raw_id)])
	elif field.has("palette"):
		var pal := _get_palette(field["palette"])
		for entry in pal:
			labels.append(str(entry["name"]))
	return labels


static func default_face() -> Dictionary:
	return {
		"head": 1,
		"skin": 3,
		"eyes": 1,
		"eyebrows": 1,
		"nose": 1,
		"mouth": 1,
		"freckles": 0,
	}


static func default_appearance() -> Dictionary:
	return {
		"hair": 2,
		"hair_color": 3,
		"beard": 0,
		"glasses": 0,
		"earrings": 0,
		"backdrop": 2,
	}


static func encode_face(face: Dictionary) -> String:
	return _encode_fields(FACE_FIELDS, face)


static func encode_appearance(appearance: Dictionary) -> String:
	return _encode_fields(APPEARANCE_FIELDS, appearance)


static func decode_face(code: String, fallback: Dictionary = {}) -> Dictionary:
	var base := default_face() if fallback.is_empty() else fallback.duplicate()
	return _decode_fields(FACE_FIELDS, code, base)


static func decode_appearance(code: String, fallback: Dictionary = {}) -> Dictionary:
	var base := default_appearance() if fallback.is_empty() else fallback.duplicate()
	return _decode_fields(APPEARANCE_FIELDS, code, base)


static func randomize_face(rng: RandomNumberGenerator, current: Dictionary = {}, locks: Dictionary = {}) -> Dictionary:
	var out := default_face() if current.is_empty() else current.duplicate()
	for field in FACE_FIELDS:
		var k: String = field["key"]
		if locks.get(k, false):
			continue
		if k == "freckles":
			# Keep freckles occasional (~18%) so faces look varied naturally.
			out[k] = 1 if rng.randf() < 0.18 else 0
		else:
			out[k] = rng.randi_range(int(field["min"]), maxi(int(field["min"]), get_field_max(field)))
	return out


static func is_presenting_female(biological_sex: String, post_op: bool) -> bool:
	return (biological_sex == "female" and not post_op) or (biological_sex == "male" and post_op)


static func randomize_appearance(
	rng: RandomNumberGenerator,
	current: Dictionary = {},
	locks: Dictionary = {},
	biological_sex: String = "male",
	post_op: bool = false,
	free_style: bool = false
) -> Dictionary:
	var out := default_appearance() if current.is_empty() else current.duplicate()
	var female_pres := is_presenting_female(biological_sex, post_op)
	for field in APPEARANCE_FIELDS:
		var k: String = field["key"]
		if locks.get(k, false):
			continue
		var max_v := get_field_max(field)
		match k:
			"hair":
				# Slight chance (~8%) of bald when hair is unlocked
				out[k] = 0 if (max_v > 0 and rng.randf() < 0.08) else rng.randi_range(1, max_v)
			"beard":
				if not free_style and female_pres:
					out[k] = 0
				else:
					out[k] = rng.randi_range(1, max_v) if (max_v > 0 and rng.randf() < 0.32) else 0
			"glasses":
				out[k] = rng.randi_range(1, max_v) if (max_v > 0 and rng.randf() < 0.25) else 0
			"earrings":
				out[k] = rng.randi_range(1, max_v) if (max_v > 0 and rng.randf() < 0.22) else 0
			_:
				out[k] = rng.randi_range(int(field["min"]), maxi(int(field["min"]), max_v))
	return out


static func build_svg(face: Dictionary, appearance: Dictionary) -> String:
	var data := ensure_loaded()
	if data.is_empty():
		return ""

	var f := _clamp_fields(FACE_FIELDS, face)
	var a := _clamp_fields(APPEARANCE_FIELDS, appearance)

	var skin_hex := _palette_hex("skin", int(f["skin"]))
	var hair_hex := _palette_hex("hair", int(a["hair_color"]))
	var bg_hex := _palette_hex("backdrop", int(a["backdrop"]))

	var line_hex := "18181b"
	var mouth_hex := line_hex
	var hair_col := Color.html("#" + hair_hex)
	if int(a.get("beard", 0)) > 0 and (hair_hex.to_lower() == mouth_hex.to_lower() or hair_col.get_luminance() < 0.12):
		mouth_hex = "ffffff"

	var eyes_svg := _get_part_svg(data, "eyes", int(f["eyes"]))
	var brows_svg := _get_part_svg(data, "eyebrows", int(f["eyebrows"]))
	var earrings_svg := _get_part_svg(data, "earrings", int(a["earrings"]))
	var freckles_svg := _get_part_svg(data, "freckles", int(f["freckles"]))
	var nose_svg := _get_part_svg(data, "nose", int(f["nose"]))
	var beard_svg := _get_part_svg(data, "beard", int(a["beard"]))
	var mouth_svg := _get_part_svg(data, "mouth", int(f["mouth"]))
	var glasses_svg := _get_part_svg(data, "glasses", int(a["glasses"]))

	var head_base := _get_part_svg(data, "head", int(f["head"]))
	var head_combined := head_base \
		+ eyes_svg \
		+ brows_svg \
		+ earrings_svg \
		+ freckles_svg \
		+ nose_svg \
		+ beard_svg \
		+ mouth_svg \
		+ glasses_svg

	var hair_idx := int(a["hair"])
	var portrait_body := ""
	if hair_idx > 0:
		var hair_items: Array = data.get("hair", [])
		if hair_idx <= hair_items.size():
			var h_item: Dictionary = hair_items[hair_idx - 1]
			portrait_body = str(h_item.get("before", "")) + head_combined + str(h_item.get("after", ""))
		else:
			portrait_body = head_combined
	else:
		portrait_body = head_combined

	# Future clothes/shoulders hook goes cleanly under/with the portrait_body group here.

	var svg := "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"%d %d %d %d\" fill=\"none\" shape-rendering=\"auto\">" % [
		SVG_VIEWBOX_X, SVG_VIEWBOX_Y, SVG_VIEWBOX_W, SVG_VIEWBOX_H
	]
	svg += "<rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" fill=\"#%s\"/>" % [
		SVG_VIEWBOX_X, SVG_VIEWBOX_Y, SVG_VIEWBOX_W, SVG_VIEWBOX_H, bg_hex
	]
	svg += "<g transform=\"translate(10 -60)\">" + portrait_body + "</g>"
	svg += "</svg>"

	svg = svg.replace("{{SKIN}}", "#" + skin_hex)
	svg = svg.replace("{{HAIR}}", "#" + hair_hex)
	svg = svg.replace("{{EYES}}", "#" + line_hex)
	svg = svg.replace("{{EYEBROWS}}", "#" + line_hex)
	svg = svg.replace("{{NOSE}}", "#" + line_hex)
	svg = svg.replace("{{MOUTH}}", "#" + mouth_hex)
	svg = svg.replace("{{GLASSES}}", "#" + line_hex)
	svg = svg.replace("{{EARRINGS}}", "#" + line_hex)
	svg = svg.replace("{{FRECKLES}}", "#" + line_hex)
	return svg


static func _get_part_svg(data: Dictionary, part_name: String, idx: int) -> String:
	if idx <= 0:
		return ""
	var items: Array = data.get(part_name, [])
	if idx > items.size():
		return ""
	return str(items[idx - 1].get("svg", ""))


static func _get_palette(pal_name: String) -> Array[Dictionary]:
	match pal_name:
		"skin": return SKIN_PALETTE
		"hair": return HAIR_PALETTE
		"backdrop": return BACKDROP_PALETTE
	return []


static func _palette_hex(pal_name: String, idx: int) -> String:
	var pal := _get_palette(pal_name)
	if pal.is_empty():
		return "ffffff"
	var clamped := clampi(idx - 1, 0, pal.size() - 1)
	return str(pal[clamped]["hex"])


static func _encode_fields(fields: Array[Dictionary], values: Dictionary) -> String:
	var s := ""
	for field in fields:
		var k: String = field["key"]
		var max_v := get_field_max(field)
		var min_v := int(field["min"])
		var v := clampi(int(values.get(k, min_v)), min_v, maxi(min_v, max_v))
		s += "%02d" % v
	return s


static func _decode_fields(fields: Array[Dictionary], raw_code: String, base: Dictionary) -> Dictionary:
	var digits := ""
	for i in range(raw_code.length()):
		var ch := raw_code[i]
		if ch >= "0" and ch <= "9":
			digits += ch
	var out := base.duplicate()
	for i in range(fields.size()):
		var pair_pos := i * 2
		if pair_pos + 2 > digits.length():
			break
		var val := digits.substr(pair_pos, 2).to_int()
		var field := fields[i]
		var min_v := int(field["min"])
		var max_v := maxi(min_v, get_field_max(field))
		out[field["key"]] = clampi(val, min_v, max_v)
	return out


static func _clamp_fields(fields: Array[Dictionary], values: Dictionary) -> Dictionary:
	var out: Dictionary = {}
	for field in fields:
		var k: String = field["key"]
		var min_v := int(field["min"])
		var max_v := maxi(min_v, get_field_max(field))
		out[k] = clampi(int(values.get(k, min_v)), min_v, max_v)
	return out


static func _prettify_id(raw_id: String) -> String:
	if raw_id.begins_with("variant"):
		return "Variant " + raw_id.substr(7)
	if raw_id.begins_with("happy"):
		return "Happy " + raw_id.substr(5)
	if raw_id.begins_with("sad"):
		return "Sad " + raw_id.substr(3)
	return raw_id.capitalize()
