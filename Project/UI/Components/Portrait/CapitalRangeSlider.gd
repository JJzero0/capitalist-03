extends Control

## CapitalRangeSlider.gd
## Reversed dual-handle range slider (100 = richest on LEFT, 1 = poorest on RIGHT)
## for scale-free starting capital selection aligned to the 4 era-independent wealth tiers:
##   Billionaire (100..70), Millionaire (69..40), Middle Class (39..20), Poor (19..1).
## Also provides real-Earth log net-worth mapping and population-weighted sampling helpers.

signal range_changed(high_val: int, low_val: int)

const TIER_DEFS: Array[Dictionary] = [
	{ "id": "billionaire", "label": "Billionaire", "max": 100, "min": 70, "color": Color(0.95, 0.76, 0.28, 1.0), "pop_weight": 0.0000004 },
	{ "id": "millionaire", "label": "Millionaire", "max": 69,  "min": 40, "color": Color(0.32, 0.78, 0.62, 1.0), "pop_weight": 0.0099996 },
	{ "id": "middle",      "label": "Middle Class","max": 39,  "min": 20, "color": Color(0.45, 0.68, 0.90, 1.0), "pop_weight": 0.19 },
	{ "id": "poor",        "label": "Poor",        "max": 19,  "min": 1,  "color": Color(0.84, 0.48, 0.42, 1.0), "pop_weight": 0.80 },
]

# Track geometry constants
const TRACK_PAD_X := 10.0
const TRACK_H := 12.0
const HANDLE_W := 12.0
const HANDLE_H := 22.0

var high_val: int = 100  # Left handle (larger number, 1..100)
var low_val: int = 1     # Right handle (smaller number, 1..100)
var editable: bool = true

var _dragging_handle: String = "" # "high", "low", or ""


func _ready() -> void:
	custom_minimum_size = Vector2(240, 44)
	mouse_filter = Control.MOUSE_FILTER_STOP
	queue_redraw()


func set_range(new_high: int, new_low: int, emit_sig: bool = false) -> void:
	var h := clampi(maxi(new_high, new_low), 1, 100)
	var l := clampi(mini(new_high, new_low), 1, 100)
	if h == high_val and l == low_val:
		return
	high_val = h
	low_val = l
	queue_redraw()
	if emit_sig:
		range_changed.emit(high_val, low_val)


func set_editable(can_edit: bool) -> void:
	editable = can_edit
	if not editable:
		_dragging_handle = ""
	queue_redraw()


func _value_to_x(v: int) -> float:
	var usable := maxf(1.0, size.x - TRACK_PAD_X * 2.0)
	# Reversed: 100 on LEFT (t=0), 1 on RIGHT (t=1)
	var t := float(100 - clampi(v, 1, 100)) / 99.0
	return TRACK_PAD_X + t * usable


func _x_to_value(x: float) -> int:
	var usable := maxf(1.0, size.x - TRACK_PAD_X * 2.0)
	var t := clampf((x - TRACK_PAD_X) / usable, 0.0, 1.0)
	return clampi(int(round(100.0 - t * 99.0)), 1, 100)


func _gui_input(event: InputEvent) -> void:
	if not editable:
		return
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		var mb := event as InputEventMouseButton
		if mb.pressed:
			var x_high := _value_to_x(high_val)
			var x_low := _value_to_x(low_val)
			var d_high := absf(mb.position.x - x_high)
			var d_low := absf(mb.position.x - x_low)
			if d_high <= d_low:
				_dragging_handle = "high"
			else:
				_dragging_handle = "low"
			_update_drag(mb.position.x)
			accept_event()
		else:
			_dragging_handle = ""
	elif event is InputEventMouseMotion and not _dragging_handle.is_empty():
		_update_drag((event as InputEventMouseMotion).position.x)
		accept_event()


func _update_drag(mouse_x: float) -> void:
	var v := _x_to_value(mouse_x)
	if _dragging_handle == "high":
		var nh := clampi(v, low_val, 100)
		if nh != high_val:
			high_val = nh
			queue_redraw()
			range_changed.emit(high_val, low_val)
	elif _dragging_handle == "low":
		var nl := clampi(v, 1, high_val)
		if nl != low_val:
			low_val = nl
			queue_redraw()
			range_changed.emit(high_val, low_val)


func _draw() -> void:
	var track_y := 10.0
	var font := get_theme_default_font()
	var font_sz := 10

	# Draw the 4 tier bands background (dimmed outside selected range)
	for td in TIER_DEFS:
		var t_max: int = int(td["max"])
		var t_min: int = int(td["min"])
		var col: Color = td["color"]
		var x0 := _value_to_x(t_max)
		var x1 := _value_to_x(t_min)
		var rect := Rect2(x0, track_y, maxf(1.0, x1 - x0), TRACK_H)
		draw_rect(rect, Color(col.r, col.g, col.b, 0.22), true)

		# Selected overlap inside this band
		var ov_h := mini(high_val, t_max)
		var ov_l := maxi(low_val, t_min)
		if ov_h >= ov_l:
			var ox0 := _value_to_x(ov_h)
			var ox1 := _value_to_x(ov_l)
			var ov_rect := Rect2(ox0, track_y, maxf(2.0, ox1 - ox0), TRACK_H)
			var active_alpha := 0.92 if editable else 0.45
			draw_rect(ov_rect, Color(col.r, col.g, col.b, active_alpha), true)

	# Outer border around entire track
	var full_rect := Rect2(_value_to_x(100), track_y, _value_to_x(1) - _value_to_x(100), TRACK_H)
	draw_rect(full_rect, Color(0.18, 0.14, 0.11, 0.95), false, 1.5)

	# Ticks at 100, 70, 40, 20, 1
	var tick_vals := [100, 70, 40, 20, 1]
	for tv in tick_vals:
		var tx := _value_to_x(tv)
		draw_line(Vector2(tx, track_y + TRACK_H), Vector2(tx, track_y + TRACK_H + 5.0), Color(0.92, 0.88, 0.80, 0.75), 1.0)
		var txt := str(tv)
		var tw := font.get_string_size(txt, HORIZONTAL_ALIGNMENT_LEFT, -1, font_sz).x
		var label_x := clampf(tx - tw * 0.5, 0.0, size.x - tw)
		draw_string(font, Vector2(label_x, track_y + TRACK_H + 17.0), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, font_sz, Color(0.94, 0.90, 0.82, 0.9))

	# Draw handles (left = high_val, right = low_val)
	for v in [high_val, low_val]:
		var hx := _value_to_x(v)
		var h_rect := Rect2(hx - HANDLE_W * 0.5, track_y + TRACK_H * 0.5 - HANDLE_H * 0.5, HANDLE_W, HANDLE_H)
		var fill := Color(0.98, 0.96, 0.91, 1.0) if editable else Color(0.65, 0.62, 0.58, 0.85)
		draw_rect(h_rect, fill, true)
		draw_rect(h_rect, Color(0.20, 0.14, 0.10, 1.0), false, 1.5)
		draw_line(Vector2(hx, h_rect.position.y + 5.0), Vector2(hx, h_rect.end.y - 5.0), Color(0.30, 0.20, 0.14, 0.7), 1.0)


# -----------------------------------------------------------------------------
# SCALE-FREE LOG & REAL-EARTH POPULATION WEIGHT HELPERS
# -----------------------------------------------------------------------------

static func level_to_usd_2025(level: int) -> float:
	# Log scale mapped cleanly from $100 (1) to $1T (100)
	var t := float(clampi(level, 1, 100) - 1) / 99.0
	return 100.0 * pow(10000000000.0, t)


static func format_short_usd(val: float) -> String:
	if val >= 1e12:
		return "$%.2fT" % (val / 1e12)
	if val >= 1e9:
		return "$%.1fB" % (val / 1e9)
	if val >= 1e6:
		return "$%.1fM" % (val / 1e6)
	if val >= 1e3:
		return "$%.0fk" % (val / 1e3)
	return "$%.0f" % val


static var _pop_weights: PackedFloat64Array = PackedFloat64Array()
static var _pop_prefix: PackedFloat64Array = PackedFloat64Array()


static func _ensure_pop_tables() -> void:
	if _pop_weights.size() == 101:
		return
	_pop_weights = PackedFloat64Array()
	_pop_weights.resize(101)
	_pop_prefix = PackedFloat64Array()
	_pop_prefix.resize(101)
	_pop_weights[0] = 0.0
	_pop_prefix[0] = 0.0
	for td in TIER_DEFS:
		var t_max: int = int(td["max"])
		var t_min: int = int(td["min"])
		var tid: String = str(td["id"])
		var k := 0.04
		if tid == "billionaire":
			k = 0.24
		elif tid == "millionaire":
			k = 0.18
		elif tid == "middle":
			k = 0.10
		var norm_sum := 0.0
		for lv in range(t_min, t_max + 1):
			norm_sum += exp(-k * float(lv - t_min))
		var inv_norm := float(td["pop_weight"]) / maxf(1e-12, norm_sum)
		for lv in range(t_min, t_max + 1):
			_pop_weights[lv] = exp(-k * float(lv - t_min)) * inv_norm
	var running := 0.0
	for lv in range(1, 101):
		running += _pop_weights[lv]
		_pop_prefix[lv] = running


static func level_pop_weight(level: int) -> float:
	# Steep exponential decay within each tier so lower wealth inside a tier is much more common
	if level < 1 or level > 100:
		return 0.0
	_ensure_pop_tables()
	return _pop_weights[level]


static func tier_odds_in_range(high_v: int, low_v: int) -> Dictionary:
	_ensure_pop_tables()
	var h := clampi(maxi(high_v, low_v), 1, 100)
	var l := clampi(mini(high_v, low_v), 1, 100)
	var total := _pop_prefix[h] - _pop_prefix[l - 1]
	var pct := {}
	var inv_total := (100.0 / total) if total > 0.0 else 0.0
	for td in TIER_DEFS:
		var tid: String = str(td["id"])
		var ov_h := mini(h, int(td["max"]))
		var ov_l := maxi(l, int(td["min"]))
		if ov_h >= ov_l and total > 0.0:
			var s := _pop_prefix[ov_h] - _pop_prefix[ov_l - 1]
			pct[tid] = s * inv_total
		else:
			pct[tid] = 0.0
	return pct


static func sample_weighted_level(rng: RandomNumberGenerator, high_v: int, low_v: int) -> int:
	_ensure_pop_tables()
	var h := clampi(maxi(high_v, low_v), 1, 100)
	var l := clampi(mini(high_v, low_v), 1, 100)
	var base := _pop_prefix[l - 1]
	var total := _pop_prefix[h] - base
	if total <= 0.0:
		return rng.randi_range(l, h)
	var target := base + rng.randf() * total
	var lo := l
	var hi := h
	while lo < hi:
		@warning_ignore("integer_division")
		var mid := (lo + hi) >> 1
		if _pop_prefix[mid] < target:
			lo = mid + 1
		else:
			hi = mid
	return lo


static func format_prob(pct: float) -> String:
	if pct <= 0.0:
		return "0%"
	if pct < 0.01:
		return "<0.01%"
	if pct < 1.0:
		return "%.2f%%" % pct
	return "%.1f%%" % pct


static func tier_name_for_level(level: int) -> String:
	for td in TIER_DEFS:
		if level >= int(td["min"]) and level <= int(td["max"]):
			return str(td["label"])
	return "Unknown"
