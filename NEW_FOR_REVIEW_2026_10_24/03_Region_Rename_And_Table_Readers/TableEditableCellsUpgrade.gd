extends Control
## Drop-in Upgraded Table.gd with:
## 1. Shared exact integer cent formatting ($0.00) & zero-padded dd/mm/yyyy slash date formatting
## 2. Right-click cell editing for columns with "editable_by_player": true (e.g. Region Name)
## 3. Full support for Regions, Cities, Entities, Deposits, Transactions, Banks, and Maps

#region Signals And Scenes
signal row_selected(row: Dictionary)
signal row_activated(row: Dictionary)
signal cell_edit_committed(category: String, row: Dictionary, column_key: String, new_value: String)

const TWO_VALUE_POPUP_SCENE := preload("res://UI/Components/TwoValuePopup.tscn")
const REGION_TERRAIN_PREVIEW := preload("res://src/Region/RegionTerrainPreview.gd")
const CITY_TERRAIN_VIEW := preload("res://src/City/CityTerrainView.gd")
const SECONDS_PER_DAY := 86400
#endregion


#region Node References
@onready var category_select: OptionButton = $Surrounding_container/Top_block/Moving_panel/Corner_block/CategorySelect
@onready var moving_panel: Panel = $Surrounding_container/Top_block/Moving_panel
@onready var update_button: Button = $Surrounding_container/Top_block/Moving_panel/Corner_block/Update_button
@onready var close_button: Button = $Surrounding_container/Top_block/Table_close_button
@onready var filter_host: Control = $Surrounding_container/Top_block/Filter_placeholder
@onready var data_table: Tree = $Surrounding_container/DataTable
@onready var elements_amount: Label = $Surrounding_container/bottom_line_container/rows_count_label
@onready var resize_handle: Panel = $Surrounding_container/bottom_line_container/Resize_panel
#endregion


#region Display Data
var categories: Array = []
var current_category := ""

var columns: Array = []
var rows: Array = []
var visible_rows: Array = []

var filter_text := ""
var sort_key := ""
var sort_ascending := true
var filter_edit: LineEdit
#endregion


#region Window & Dialog State
var dragging := false
var drag_offset := Vector2.ZERO

var resizing := false
var resize_start_size := Vector2.ZERO
var resize_start_mouse_pos := Vector2.ZERO

var position_popup: Control
var size_popup: Control
var base_edge_dialog: ConfirmationDialog
var pending_base_edge_row: Dictionary = {}

var rename_dialog: ConfirmationDialog
var rename_line_edit: LineEdit
var rename_error_label: Label
var pending_edit_row: Dictionary = {}
var pending_edit_column_key := ""
#endregion


#region Setup
func _ready() -> void:
	moving_panel.gui_input.connect(_on_moving_panel_gui_input)
	resize_handle.gui_input.connect(_on_resize_handle_gui_input)

	update_button.pressed.connect(_on_update_pressed)
	close_button.pressed.connect(_close_window)
	category_select.item_selected.connect(_on_category_selected)

	data_table.allow_rmb_select = true
	data_table.item_selected.connect(_on_item_selected)
	data_table.item_activated.connect(_on_item_activated)
	data_table.cell_selected.connect(_on_cell_selected)
	data_table.column_title_clicked.connect(_on_column_title_clicked)
	data_table.gui_input.connect(_on_data_table_gui_input)

	_build_filter()
	_configure_table()
	refresh()

	if _load_categories():
		var initial_category := current_category
		if _find_category_index(initial_category) == -1:
			initial_category = str(categories[0]["key"])
		set_category(initial_category)
#endregion


#region Generated Categories
func _load_categories() -> bool:
	var session := UIHelpers.find_parent_with_method(self, "get_table_catalog")
	if session == null:
		push_error("Table cannot find get_table_catalog on the session.")
		return false

	var result = session.call("get_table_catalog")
	if not result is Array:
		push_error("The table catalog must return an Array.")
		return false

	categories.clear()
	category_select.clear()
	category_select.disabled = true

	for description in result:
		if not description is Dictionary:
			continue

		var key := str(description.get("key", ""))
		var described_columns = description.get("columns", [])

		if key.is_empty() or not described_columns is Array:
			continue
		if _find_category_index(key) != -1:
			push_error("Duplicate table category: " + key)
			continue

		categories.append(description.duplicate(true))
		category_select.add_item(str(description.get("title", key)))

	category_select.disabled = categories.is_empty()
	return not categories.is_empty()


func _find_category_index(key: String) -> int:
	for i in range(categories.size()):
		if str(categories[i].get("key", "")) == key:
			return i
	return -1


func set_category(category: String) -> void:
	if not is_node_ready():
		current_category = category
		return

	var index := _find_category_index(category)
	if index == -1:
		push_error("Unknown table category: " + category)
		return

	current_category = category
	category_select.select(index)

	filter_text = ""
	filter_edit.text = ""
	sort_key = ""
	sort_ascending = true

	rows.clear()
	set_columns(categories[index]["columns"])
	request_backend_data()


func _on_category_selected(index: int) -> void:
	if index >= 0 and index < categories.size():
		set_category(str(categories[index]["key"]))
#endregion


#region Backend Requests
func request_backend_data() -> void:
	if current_category.is_empty():
		return

	var session := UIHelpers.find_parent_with_method(self, "refresh_table_data")
	if session == null:
		push_error("Table cannot find refresh_table_data on the session.")
		return

	session.call("refresh_table_data", self)


func _on_update_pressed() -> void:
	request_backend_data()
#endregion


#region Public Display API
func set_columns(new_columns: Array) -> void:
	columns.clear()

	for column in new_columns:
		if column is Dictionary and not str(column.get("key", "")).is_empty():
			var col_copy: Dictionary = column.duplicate(true)
			# Ensure Regions 'name' column is marked editable_by_player per TODO_IDEAS.txt
			if current_category == "regions" and str(col_copy.get("key", "")) == "name":
				col_copy["editable_by_player"] = true
			columns.append(col_copy)

	var sort_exists := false
	for column in columns:
		if str(column["key"]) == sort_key:
			sort_exists = true
			break

	if not sort_exists:
		sort_key = ""
		if not columns.is_empty():
			sort_key = str(columns[0]["key"])
			for column in columns:
				if str(column["key"]) == "id":
					sort_key = "id"
					break

	if is_node_ready():
		_configure_table()
		refresh()


func set_rows(new_rows: Array) -> void:
	var copied_rows: Array = []
	for row in new_rows:
		if row is Dictionary:
			copied_rows.append(row.duplicate(true))

	rows = copied_rows
	refresh()


func get_selected_row() -> Dictionary:
	var item := data_table.get_selected()
	if item == null:
		return {}

	var row = item.get_metadata(0)
	return row if row is Dictionary else {}
#endregion


#region Filter
func _build_filter() -> void:
	filter_edit = LineEdit.new()
	filter_edit.name = "TableFilter"
	filter_edit.placeholder_text = "Filter"
	filter_edit.clear_button_enabled = true
	filter_edit.set_meta("_formula_connected", true)
	filter_host.add_child(filter_edit)

	filter_edit.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	filter_edit.offset_left = 4.0
	filter_edit.offset_top = 4.0
	filter_edit.offset_right = -4.0
	filter_edit.offset_bottom = -4.0

	filter_edit.text_changed.connect(func(text: String):
		filter_text = text
		refresh()
	)


func _row_matches(row: Dictionary, needle: String) -> bool:
	for column in columns:
		var key := str(column["key"])
		var formatted := _format_value(column, row.get(key, null)).to_lower()
		if formatted.contains(needle) or str(row.get(key, "")).to_lower().contains(needle):
			return true
	return false
#endregion


#region Configuration And Sorting
func _configure_table() -> void:
	data_table.clear()
	data_table.hide_root = true

	data_table.columns = maxi(columns.size(), 1)
	data_table.column_titles_visible = not columns.is_empty()

	for i in range(columns.size()):
		data_table.set_column_expand(i, true)
		data_table.set_column_custom_minimum_width(
			i, maxi(int(columns[i].get("width", 120)), 1)
		)

	_sync_column_titles()


func _sync_column_titles() -> void:
	for i in range(columns.size()):
		var key := str(columns[i]["key"])
		var title := str(columns[i].get("title", key.to_upper()))
		if bool(columns[i].get("editable_by_player", false)):
			title += " [Edit]"
		if key == sort_key:
			title += " ^" if sort_ascending else " v"
		data_table.set_column_title(i, title)


func _sort_rows(a: Dictionary, b: Dictionary) -> bool:
	var comparison := _compare_values(
		a.get(sort_key, ""), b.get(sort_key, "")
	)

	if comparison == 0:
		comparison = _compare_values(a.get("id", ""), b.get("id", ""))

	return comparison < 0 if sort_ascending else comparison > 0


func _compare_values(a, b) -> int:
	if (a is int or a is float) and (b is int or b is float):
		if a == b:
			return 0
		return -1 if a < b else 1

	var left := str(a).to_lower()
	var right := str(b).to_lower()

	if left == right:
		return 0
	return -1 if left < right else 1


func _on_column_title_clicked(column: int, mouse_button_index: int) -> void:
	if mouse_button_index != MOUSE_BUTTON_LEFT:
		return
	if column < 0 or column >= columns.size():
		return

	var key := str(columns[column]["key"])
	if sort_key == key:
		sort_ascending = not sort_ascending
	else:
		sort_key = key
		sort_ascending = true

	refresh()
#endregion


#region Rendering & Shared Money/Date Formatting
func refresh() -> void:
	if not is_instance_valid(data_table):
		return

	visible_rows.clear()
	var needle := filter_text.strip_edges().to_lower()

	for row in rows:
		if needle.is_empty() or _row_matches(row, needle):
			visible_rows.append(row)

	if not sort_key.is_empty():
		visible_rows.sort_custom(_sort_rows)

	_render()


func _render() -> void:
	data_table.clear()
	_sync_column_titles()

	if not columns.is_empty():
		var root := data_table.create_item()

		for row in visible_rows:
			var item := data_table.create_item(root)
			item.set_metadata(0, row)

			for i in range(columns.size()):
				var description: Dictionary = columns[i]
				var key := str(description["key"])
				var value = row.get(key, null)

				if key == "base_edge":
					var chosen := bool(row.get("base_edge_chosen", false))
					if chosen:
						item.set_text(i, str(value))
						item.set_custom_color(i, Color("a6e3a1"))
					else:
						item.set_text(i, "Choose")
						item.set_custom_color(i, Color("5cb3ff"))
					item.set_text_alignment(i, HORIZONTAL_ALIGNMENT_CENTER)
				else:
					item.set_text(i, _format_value(description, value))
					_align_cell(item, i, value)
					if bool(description.get("editable_by_player", false)):
						item.set_tooltip_text(i, "Right-click to rename / edit")

	elements_amount.text = "Elements (shown/total): %d/%d" % [
		visible_rows.size(), rows.size()
	]


## Shared formatter implementing TODO_IDEAS.txt Work Package 1:
## - Exact integer cent division/modulo (no float drift)
## - Zero-padded dd/mm/yyyy slash dates for unix_seconds / *_unix_time
## - Basis points formatting (e.g. 500 bp -> 5.00%)
func _format_value(description: Dictionary, value) -> String:
	if value == null:
		return ""

	var key := str(description.get("key", ""))
	var unit := str(description.get("unit", ""))
	var value_type := str(description.get("type", ""))

	if value is bool:
		return "yes" if value else "no"

	if value_type == "bool" and (value is int or value is float):
		return "yes" if int(value) != 0 else "no"

	if (unit == "cents" or key.ends_with("_cents")) and (value is int or value is float):
		var cents := int(value)
		var neg := cents < 0
		var abs_cents := absi(cents)
		var dollars := abs_cents / 100
		var rem_cents := abs_cents % 100
		return "%s%d.%02d" % ["-$" if neg else "$", dollars, rem_cents]

	if (unit == "unix_seconds" or key.ends_with("_unix_time")) and (value is int or value is float):
		var unix_sec := int(value)
		if unix_sec == 0 and key == "executed_unix_time":
			return "-"
		return _format_unix_date_ddmmyyyy(unix_sec)

	if (unit == "basis_points" or key.ends_with("_bp")) and (value is int or value is float):
		var bp := int(value)
		return "%d.%02d%%" % [bp / 100, absi(bp % 100)]

	return str(value)


func _format_unix_date_ddmmyyyy(unix_seconds: int) -> String:
	var q := unix_seconds / SECONDS_PER_DAY
	var r := unix_seconds % SECONDS_PER_DAY
	if r < 0:
		q -= 1
	var z := q + 719468
	var era := (z if z >= 0 else z - 146096) / 146097
	var doe := z - era * 146097
	var yoe := (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365
	var y := yoe + era * 400
	var doy := doe - (365 * yoe + yoe / 4 - yoe / 100)
	var mp := (5 * doy + 2) / 153
	var d := doy - (153 * mp + 2) / 5 + 1
	var m := mp + (3 if mp < 10 else -9)
	y += (1 if m <= 2 else 0)
	return "%02d/%02d/%04d" % [d, m, absi(y)]


func _align_cell(item: TreeItem, column: int, value) -> void:
	var value_type := str(columns[column].get("type", ""))

	if value is bool or value_type == "bool":
		item.set_text_alignment(column, HORIZONTAL_ALIGNMENT_CENTER)
	elif value is int or value is float:
		item.set_text_alignment(column, HORIZONTAL_ALIGNMENT_RIGHT)
#endregion


#region Right-Click Editable Table Fields (TODO_IDEAS Work Package 2)
func _on_data_table_gui_input(event: InputEvent) -> void:
	if not (event is InputEventMouseButton):
		return
	var mb := event as InputEventMouseButton
	if mb.button_index != MOUSE_BUTTON_RIGHT or not mb.pressed:
		return

	var local_pos := mb.position
	var item := data_table.get_item_at_position(local_pos)
	var col := data_table.get_column_at_position(local_pos)
	if item == null or col < 0 or col >= columns.size():
		return

	var col_desc: Dictionary = columns[col]
	var col_key := str(col_desc.get("key", ""))
	var is_editable := bool(col_desc.get("editable_by_player", false)) or (
		current_category == "regions" and col_key == "name"
	)
	if not is_editable:
		return

	var row = item.get_metadata(0)
	if not (row is Dictionary) or row.is_empty():
		return

	data_table.accept_event()
	_open_cell_edit_dialog(row, col_desc)


func _open_cell_edit_dialog(row: Dictionary, col_desc: Dictionary) -> void:
	pending_edit_row = row
	pending_edit_column_key = str(col_desc.get("key", ""))
	var current_val := str(row.get(pending_edit_column_key, ""))
	var col_title := str(col_desc.get("title", pending_edit_column_key.to_upper()))

	if is_instance_valid(rename_dialog):
		rename_dialog.queue_free()

	rename_dialog = ConfirmationDialog.new()
	rename_dialog.title = "Edit %s" % col_title
	rename_dialog.min_size = Vector2i(360, 160)
	rename_dialog.get_ok_button().text = "Save"

	var vbox := VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 10)

	var label := Label.new()
	label.text = "Enter new %s:" % col_title.to_lower()
	vbox.add_child(label)

	rename_line_edit = LineEdit.new()
	rename_line_edit.text = current_val
	rename_line_edit.select_all_on_focus = true
	rename_line_edit.max_length = 64
	rename_line_edit.text_submitted.connect(func(_t: String):
		_commit_cell_edit()
	)
	vbox.add_child(rename_line_edit)

	rename_error_label = Label.new()
	rename_error_label.add_theme_color_override("font_color", Color("f38ba8"))
	rename_error_label.visible = false
	vbox.add_child(rename_error_label)

	rename_dialog.confirmed.connect(_commit_cell_edit)
	rename_dialog.add_child(vbox)
	add_child(rename_dialog)
	rename_dialog.popup_centered()
	rename_line_edit.grab_focus()


func _commit_cell_edit() -> void:
	if pending_edit_row.is_empty() or not is_instance_valid(rename_line_edit):
		return

	var new_val := rename_line_edit.text.strip_edges()
	if new_val.is_empty():
		rename_error_label.text = "Value cannot be empty."
		rename_error_label.visible = true
		return

	var old_val := str(pending_edit_row.get(pending_edit_column_key, ""))
	if new_val == old_val:
		rename_dialog.hide()
		pending_edit_row = {}
		return

	if current_category == "regions" and pending_edit_column_key == "name":
		var region_idx := int(pending_edit_row.get("region_index", -1))
		var session := UIHelpers.find_parent_with_method(self, "rename_region")
		if session != null:
			var ok: bool = bool(session.call("rename_region", region_idx, new_val))
			if not ok:
				rename_error_label.text = "Backend rejected region name."
				rename_error_label.visible = true
				return
			_on_update_pressed()
		else:
			# Local row fallback if session.rename_region is not bound yet
			pending_edit_row["name"] = new_val
			refresh()

	cell_edit_committed.emit(current_category, pending_edit_row, pending_edit_column_key, new_val)
	rename_dialog.hide()
	pending_edit_row = {}
#endregion
