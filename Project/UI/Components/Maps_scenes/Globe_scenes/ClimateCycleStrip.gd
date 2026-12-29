class_name ClimateCycleStrip
extends Control

## Compact interactive 100,000-year orbital climate sawtooth graph with:
## - Shaded green 15,000-year playable Golden Window highlight
## - Pure sawtooth baseline (dashed) + combined nested-wave ΔT curve (amber)
## - Lagged ice-volume sea-level curve (dotted cyan)
## - Direct click & drag scrubbing synchronized with the 100k-yr HSlider

signal kyr_changed(cycle_kyr: float)

var master_period_kyr: float = 100.0
var window_start_kyr: float = 80.0
var window_end_kyr: float = 95.0
var baseline_kyr: float = 94.025
var current_kyr: float = 94.025

var temps: PackedFloat32Array = PackedFloat32Array()
var sawtooth: PackedFloat32Array = PackedFloat32Array()
var sea_m: PackedFloat32Array = PackedFloat32Array()

var _dragging: bool = false
var _pad_l: float = 8.0
var _pad_r: float = 8.0
var _pad_t: float = 14.0
var _pad_b: float = 6.0


func _ready() -> void:
	mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND
	custom_minimum_size = Vector2(260, 62)


func set_curve_data(data: Dictionary) -> void:
	if data.is_empty():
		return
	master_period_kyr = maxf(10.0, float(data.get("master_period_kyr", 100.0)))
	window_start_kyr = float(data.get("window_start_kyr", master_period_kyr * 0.80))
	window_end_kyr = float(data.get("window_end_kyr", window_start_kyr + 15.0))
	baseline_kyr = float(data.get("baseline_kyr", window_start_kyr + 14.025))
	var raw_t = data.get("temps", PackedFloat32Array())
	var raw_sw = data.get("sawtooth", PackedFloat32Array())
	var raw_s = data.get("sea_m", PackedFloat32Array())
	temps = raw_t if raw_t is PackedFloat32Array else PackedFloat32Array()
	sawtooth = raw_sw if raw_sw is PackedFloat32Array else PackedFloat32Array()
	sea_m = raw_s if raw_s is PackedFloat32Array else PackedFloat32Array()
	queue_redraw()


func set_current_kyr(kyr: float) -> void:
	current_kyr = clampf(kyr, 0.0, master_period_kyr)
	queue_redraw()


func _x_to_kyr(x: float) -> float:
	var pw := maxf(1.0, size.x - _pad_l - _pad_r)
	var u := clampf((x - _pad_l) / pw, 0.0, 1.0)
	return u * master_period_kyr


func _kyr_to_x(kyr: float) -> float:
	var pw := maxf(1.0, size.x - _pad_l - _pad_r)
	return _pad_l + clampf(kyr / maxf(1.0, master_period_kyr), 0.0, 1.0) * pw


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		if event.pressed:
			_dragging = true
			var next_k := _x_to_kyr(event.position.x)
			current_kyr = next_k
			queue_redraw()
			kyr_changed.emit(next_k)
			accept_event()
		else:
			_dragging = false
	elif event is InputEventMouseMotion and _dragging:
		var next_k := _x_to_kyr(event.position.x)
		current_kyr = next_k
		queue_redraw()
		kyr_changed.emit(next_k)
		accept_event()


func _draw() -> void:
	var w := size.x
	var h := size.y
	if w <= 10.0 or h <= 10.0:
		return

	var pw := maxf(1.0, w - _pad_l - _pad_r)
	var ph := maxf(1.0, h - _pad_t - _pad_b)

	# Dark subtle card background
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.06, 0.09, 0.13, 0.92), true)
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.24, 0.34, 0.46, 0.55), false, 1.0)

	# Shaded Golden Window band (15k-year playable interglacial era)
	var wx0 := _kyr_to_x(window_start_kyr)
	var wx1 := _kyr_to_x(minf(master_period_kyr, window_end_kyr))
	if wx1 > wx0:
		draw_rect(Rect2(wx0, _pad_t, wx1 - wx0, ph), Color(0.18, 0.85, 0.48, 0.22), true)
		draw_line(Vector2(wx0, _pad_t), Vector2(wx0, _pad_t + ph), Color(0.28, 0.94, 0.56, 0.85), 1.4)
		draw_line(Vector2(wx1, _pad_t), Vector2(wx1, _pad_t + ph), Color(0.28, 0.94, 0.56, 0.85), 1.4)

	var font := ThemeDB.fallback_font
	if font != null:
		draw_string(font, Vector2(_pad_l + 2.0, 11.0), "0k", HORIZONTAL_ALIGNMENT_LEFT, -1, 10, Color(0.62, 0.72, 0.82, 0.85))
		var mid_x := _kyr_to_x(master_period_kyr * 0.5)
		draw_string(font, Vector2(mid_x - 14.0, 11.0), "%.0fk" % (master_period_kyr * 0.5), HORIZONTAL_ALIGNMENT_LEFT, -1, 10, Color(0.62, 0.72, 0.82, 0.75))
		draw_string(font, Vector2(w - _pad_r - 28.0, 11.0), "%.0fk" % master_period_kyr, HORIZONTAL_ALIGNMENT_LEFT, -1, 10, Color(0.62, 0.72, 0.82, 0.85))
		var gw_label_x := clampf((wx0 + wx1) * 0.5 - 46.0, _pad_l + 30.0, w - _pad_r - 122.0)
		draw_string(font, Vector2(gw_label_x, 11.0), "15k GOLDEN WINDOW", HORIZONTAL_ALIGNMENT_LEFT, -1, 10, Color(0.38, 0.96, 0.62, 0.96))

	# Auto-range temperature & sea arrays cleanly for any planet
	var t_min := -10.0
	var t_max := 2.5
	if not temps.is_empty():
		t_min = temps[0]
		t_max = temps[0]
		for v in temps:
			if v < t_min: t_min = v
			if v > t_max: t_max = v
		t_min = minf(t_min - 0.6, -2.5)
		t_max = maxf(t_max + 0.6, 1.5)

	var s_min := -120.0
	var s_max := 12.0
	if not sea_m.is_empty():
		s_min = sea_m[0]
		s_max = sea_m[0]
		for v in sea_m:
			if v < s_min: s_min = v
			if v > s_max: s_max = v
		s_min = minf(s_min - 4.0, -10.0)
		s_max = maxf(s_max + 4.0, 4.0)

	# Zero-datum horizontal hairline
	var y_zero := _pad_t + ((t_max - 0.0) / maxf(0.01, t_max - t_min)) * ph
	draw_line(Vector2(_pad_l, y_zero), Vector2(_pad_l + pw, y_zero), Color(0.55, 0.65, 0.75, 0.32), 1.0)

	# Lagged sea-level curve (subtle cyan)
	if sea_m.size() >= 2:
		var sea_pts := PackedVector2Array()
		sea_pts.resize(sea_m.size())
		var inv_n := 1.0 / float(sea_m.size() - 1)
		var inv_sr := 1.0 / maxf(0.01, s_max - s_min)
		for i in range(sea_m.size()):
			var x := _pad_l + float(i) * inv_n * pw
			var y := _pad_t + (s_max - sea_m[i]) * inv_sr * ph
			sea_pts[i] = Vector2(x, y)
		draw_polyline(sea_pts, Color(0.25, 0.76, 0.98, 0.58), 1.3, true)

	# Pure sawtooth baseline (faint grey)
	if sawtooth.size() >= 2:
		var sw_pts := PackedVector2Array()
		sw_pts.resize(sawtooth.size())
		var inv_n := 1.0 / float(sawtooth.size() - 1)
		var inv_tr := 1.0 / maxf(0.01, t_max - t_min)
		for i in range(sawtooth.size()):
			var x := _pad_l + float(i) * inv_n * pw
			var y := _pad_t + (t_max - sawtooth[i]) * inv_tr * ph
			sw_pts[i] = Vector2(x, y)
		draw_polyline(sw_pts, Color(0.75, 0.80, 0.86, 0.35), 1.0, true)

	# Combined nested-wave ΔT curve (bright amber)
	if temps.size() >= 2:
		var t_pts := PackedVector2Array()
		t_pts.resize(temps.size())
		var inv_n := 1.0 / float(temps.size() - 1)
		var inv_tr := 1.0 / maxf(0.01, t_max - t_min)
		for i in range(temps.size()):
			var x := _pad_l + float(i) * inv_n * pw
			var y := _pad_t + (t_max - temps[i]) * inv_tr * ph
			t_pts[i] = Vector2(x, y)
		draw_polyline(t_pts, Color(0.98, 0.68, 0.18, 0.96), 1.8, true)

	# Baseline datum pin (12025 HE)
	var bx := _kyr_to_x(baseline_kyr)
	draw_line(Vector2(bx, _pad_t), Vector2(bx, _pad_t + ph), Color(0.95, 0.42, 0.42, 0.65), 1.0)

	# Active playhead line & knob
	var px := _kyr_to_x(current_kyr)
	draw_line(Vector2(px, _pad_t - 1.0), Vector2(px, _pad_t + ph + 1.0), Color(1.0, 0.98, 0.88, 0.96), 2.0)
	draw_circle(Vector2(px, _pad_t + 3.0), 3.6, Color(1.0, 0.94, 0.58, 1.0))
