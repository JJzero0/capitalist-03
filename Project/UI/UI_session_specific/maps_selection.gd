extends OptionButton

const MAPS_ID := 0
const GLOBE_ID := 1
const REGIONS_ID := 2
const CITY_ID := 3

func _ready() -> void:
	item_selected.connect(_on_item_selected)

func _on_item_selected(index: int) -> void:
	var method := ""

	match get_item_id(index):
		GLOBE_ID:
			method = "open_globe_window"
		REGIONS_ID:
			method = "open_regions_table"
		CITY_ID:
			method = "open_cities_table"
		_:
			return

	_select_item_by_id(MAPS_ID)

	var session := UIHelpers.find_parent_with_method(self, method)
	if session != null:
		session.call(method)
	else:
		print("Session method not found: ", method)

func _select_item_by_id(id: int) -> void:
	for i in range(get_item_count()):
		if get_item_id(i) == id:
			select(i)
			return
