extends Control

#region Signals And Scenes
signal row_selected(row: Dictionary)
signal row_activated(row: Dictionary)

const TWO_VALUE_POPUP_SCENE := preload("res://UI/Components/TwoValuePopup.tscn")
const REGION_TERRAIN_PREVIEW := preload("res://src/Region/RegionTerrainPreview.gd")
const CITY_TERRAIN_VIEW := preload("res://src/City/CityTerrainView.gd")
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
# Descriptions come from the generated C++ catalog.
# Rows remain local snapshots supplied by the backend.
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


#region Window State
var dragging := false
var drag_offset := Vector2.ZERO

var resizing := false
var resize_start_size := Vector2.ZERO
var resize_start_mouse_pos := Vector2.ZERO

var position_popup: Control
var size_popup: Control
var base_edge_dialog: ConfirmationDialog
var pending_base_edge_row: Dictionary = {}
var _cached_refresh_session: Node = null
#endregion


#region Setup
func _ready() -> void:
	set_process(false)
	moving_panel.gui_input.connect(_on_moving_panel_gui_input)
	resize_handle.gui_input.connect(_on_resize_handle_gui_input)

	update_button.pressed.connect(_on_update_pressed)
	close_button.pressed.connect(_close_window)
	category_select.item_selected.connect(_on_category_selected)

	data_table.item_selected.connect(_on_item_selected)
	data_table.item_activated.connect(_on_item_activated)
	data_table.cell_selected.connect(_on_cell_selected)
	data_table.column_title_clicked.connect(_on_column_title_clicked)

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
	# Allow callers to choose a category before the node is ready.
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
	set_columns(categories[index]["columns"], false)
	request_backend_data()


func _on_category_selected(index: int) -> void:
	if index >= 0 and index < categories.size():
		set_category(str(categories[index]["key"]))
#endregion


#region Backend Requests
# Fetching rows is separate from redrawing existing rows.
func request_backend_data() -> void:
	if current_category.is_empty():
		return

	if not is_instance_valid(_cached_refresh_session):
		_cached_refresh_session = UIHelpers.find_parent_with_method(self, "refresh_table_data")
	if _cached_refresh_session == null:
		push_error("Table cannot find refresh_table_data on the session.")
		return

	_cached_refresh_session.call("refresh_table_data", self)


func _on_update_pressed() -> void:
	request_backend_data()
#endregion


#region Public Display API
func set_columns(new_columns: Array, should_refresh: bool = true) -> void:
	columns.clear()

	for column in new_columns:
		if column is Dictionary and not str(column.get("key", "")).is_empty():
			columns.append(column.duplicate(true))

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
		if should_refresh:
			refresh()


func set_rows(new_rows: Array) -> void:
	var copied_rows: Array = []
	for row in new_rows:
		if row is Dictionary:
			copied_rows.append(row.duplicate())

	rows = copied_rows
	refresh()


func upsert_row(row: Dictionary) -> void:
	var id := str(row.get("id", ""))
	if id.is_empty():
		return

	for i in range(rows.size()):
		if str(rows[i].get("id", "")) == id:
			rows[i] = row.duplicate(true)
			refresh()
			return

	rows.append(row.duplicate(true))
	refresh()


func remove_row(id: String) -> void:
	for i in range(rows.size() - 1, -1, -1):
		if str(rows[i].get("id", "")) == id:
			rows.remove_at(i)
	refresh()


func clear_rows() -> void:
	rows.clear()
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
		if str(row.get(key, "")).to_lower().contains(needle):
			return true
	return false
#endregion


#region Configuration And Sorting
func _configure_table() -> void:
	data_table.clear()
	data_table.hide_root = true

	# Tree requires at least one column, even without a description.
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
	# Keep integer comparisons exact instead of converting them to floats.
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


#region Rendering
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

	elements_amount.text = "Elements (shown/total): %d/%d" % [
		visible_rows.size(), rows.size()
	]


func _format_value(description: Dictionary, value) -> String:
	# Missing values stay blank until a reader supplies them.
	if value == null:
		return ""

	var key := str(description["key"])
	var unit := str(description.get("unit", ""))
	var value_type := str(description.get("type", ""))

	if value is bool:
		return "yes" if value else "no"

	if value_type == "bool" and (value is int or value is float):
		return "yes" if value != 0 else "no"

	if (unit == "cents" or key.ends_with("_cents")) and (
		value is int or value is float
	):
		return "$%.2f" % (float(value) / 100.0)

	# Date conversion and nested-data browsing will be added separately.
	return str(value)


func _align_cell(item: TreeItem, column: int, value) -> void:
	var value_type := str(columns[column].get("type", ""))

	if value is bool or value_type == "bool":
		item.set_text_alignment(column, HORIZONTAL_ALIGNMENT_CENTER)
	elif value is int or value is float:
		item.set_text_alignment(column, HORIZONTAL_ALIGNMENT_RIGHT)
#endregion


#region Selection And Existing Region Preview
func _on_item_selected() -> void:
	row_selected.emit(get_selected_row())


func _on_cell_selected() -> void:
	var selected_item := data_table.get_selected()
	if selected_item == null:
		return
	var col := data_table.get_selected_column()
	if col < 0 or col >= columns.size():
		return
	var col_desc: Dictionary = columns[col]
	if str(col_desc.get("key", "")) != "base_edge":
		return
	
	var row: Dictionary = selected_item.get_metadata(0)
	if row.is_empty():
		return
	
	if bool(row.get("base_edge_chosen", false)):
		return
	
	_open_base_edge_popup(row)


func _on_item_activated() -> void:
	var row := get_selected_row()
	row_activated.emit(row)

	var session := UIHelpers.find_parent_with_method(self, "get_region_terrain")
	if session == null:
		push_error("Table cannot find the session backend.")
		return

	if current_category == "cities" and row.has("region_index") and row.has("tile_id"):
		var city_view := CITY_TERRAIN_VIEW.new()
		city_view.source = session
		city_view.region_index = int(row["region_index"])
		city_view.tile_id = int(row["tile_id"])
		session.add_child(city_view)
		city_view.popup_centered()
		return

	if current_category != "regions" or not row.has("region_index"):
		return

	var col := data_table.get_selected_column()
	if col >= 0 and col < columns.size() and str(columns[col].get("key", "")) == "base_edge":
		if not bool(row.get("base_edge_chosen", false)):
			_open_base_edge_popup(row)
			return

	var preview := REGION_TERRAIN_PREVIEW.new()
	preview.source = session
	preview.region_index = int(row["region_index"])
	session.add_child(preview)
	preview.popup_centered()


func _open_base_edge_popup(row: Dictionary) -> void:
	pending_base_edge_row = row
	var region_name: String = str(row.get("name", "Region"))
	
	if is_instance_valid(base_edge_dialog):
		base_edge_dialog.queue_free()
	
	base_edge_dialog = ConfirmationDialog.new()
	base_edge_dialog.title = "Choose Base Edge"
	base_edge_dialog.min_size = Vector2i(380, 180)
	base_edge_dialog.get_ok_button().visible = false
	base_edge_dialog.get_cancel_button().text = "Cancel"
	
	var vbox := VBoxContainer.new()
	vbox.add_theme_constant_override("separation", 14)
	
	var prompt := Label.new()
	prompt.text = "Choose the main base edge for %s:\n(Can choose once; cannot be changed later)" % region_name
	prompt.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	vbox.add_child(prompt)
	
	var hbox := HBoxContainer.new()
	hbox.alignment = BoxContainer.ALIGNMENT_CENTER
	hbox.add_theme_constant_override("separation", 16)
	vbox.add_child(hbox)
	
	var edges := ["AB", "BC", "CA"]
	for edge_idx in range(3):
		var btn := Button.new()
		btn.text = edges[edge_idx]
		btn.custom_minimum_size = Vector2(80, 36)
		var current_idx := edge_idx
		btn.pressed.connect(func():
			_on_base_edge_selected(current_idx)
		)
		hbox.add_child(btn)
	
	base_edge_dialog.add_child(vbox)
	add_child(base_edge_dialog)
	base_edge_dialog.popup_centered()


func _on_base_edge_selected(edge_index: int) -> void:
	if is_instance_valid(base_edge_dialog):
		base_edge_dialog.hide()
	
	if pending_base_edge_row.is_empty():
		return
	
	var session := UIHelpers.find_parent_with_method(self, "set_region_base_edge")
	if session == null:
		push_error("Table cannot find set_region_base_edge on session.")
		return
	
	var region_idx := int(pending_base_edge_row.get("region_index", -1))
	var success: bool = session.call("set_region_base_edge", region_idx, edge_index)
	if success:
		_on_update_pressed()
	else:
		push_error("Failed to commit base edge %d for region %d." % [edge_index, region_idx])
	
	pending_base_edge_row = {}
#endregion


#region Window Movement And Closing
func _process(_delta: float) -> void:
	if not Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		dragging = false
		resizing = false
		set_process(false)
		return

	if dragging:
		global_position = get_global_mouse_position() - drag_offset

	if resizing:
		var mouse_delta := get_global_mouse_position() - resize_start_mouse_pos
		size = (resize_start_size + mouse_delta).max(get_combined_minimum_size())


func _close_window() -> void:
	dragging = false
	resizing = false
	set_process(false)

	if is_instance_valid(position_popup):
		position_popup.hide()
	if is_instance_valid(size_popup):
		size_popup.hide()

	hide()


func _on_moving_panel_gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
			dragging = false
			resizing = false
			set_process(false)
			_open_position_popup()
			moving_panel.accept_event()
		elif event.button_index == MOUSE_BUTTON_LEFT:
			dragging = event.pressed
			resizing = false
			drag_offset = get_global_mouse_position() - global_position
			set_process(dragging)
			moving_panel.accept_event()


func _on_resize_handle_gui_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
			dragging = false
			resizing = false
			set_process(false)
			_open_size_popup()
			resize_handle.accept_event()
		elif event.button_index == MOUSE_BUTTON_LEFT:
			resizing = event.pressed
			dragging = false
			resize_start_size = size
			resize_start_mouse_pos = get_global_mouse_position()
			set_process(resizing)
			resize_handle.accept_event()
#endregion


#region Exact Position And Size Popups
func _open_position_popup() -> void:
	if is_instance_valid(size_popup):
		size_popup.hide()

	if not is_instance_valid(position_popup):
		position_popup = TWO_VALUE_POPUP_SCENE.instantiate()
		add_child(position_popup)
		position_popup.connect("submitted", _on_position_popup_submitted)

	position_popup.position = get_local_mouse_position()
	position_popup.call("open", global_position)


func _on_position_popup_submitted(values: Vector2) -> void:
	global_position = values


func _open_size_popup() -> void:
	if is_instance_valid(position_popup):
		position_popup.hide()

	if not is_instance_valid(size_popup):
		size_popup = TWO_VALUE_POPUP_SCENE.instantiate()
		add_child(size_popup)
		size_popup.connect("submitted", _on_size_popup_submitted)

	size_popup.position = get_local_mouse_position()
	size_popup.call("open", size)


func _on_size_popup_submitted(values: Vector2) -> void:
	size = values.max(get_combined_minimum_size())
#endregion
