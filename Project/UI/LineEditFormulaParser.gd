extends Node

const CONNECTED_META := "_formula_connected"

func _ready() -> void:
	_connect_tree(get_tree().root)
	get_tree().node_added.connect(_on_node_added)


func _on_node_added(node: Node) -> void:
	if node is LineEdit:
		_connect_line_edit(node)


func _connect_tree(node: Node) -> void:
	if node is LineEdit:
		_connect_line_edit(node)

	for child in node.get_children():
		_connect_tree(child)


func _connect_line_edit(line_edit: LineEdit) -> void:
	if line_edit.has_meta(CONNECTED_META):
		return

	line_edit.set_meta(CONNECTED_META, true)
	line_edit.text_submitted.connect(func(_text: String): _evaluate(line_edit))


func _evaluate(line_edit: LineEdit) -> void:
	var raw := line_edit.text.strip_edges()

	if not raw.begins_with("="):
		return

	var formula := raw.substr(1).strip_edges()
	if formula.is_empty():
		return

	var expression := Expression.new()
	var error := expression.parse(formula)

	if error != OK:
		return

	var result = expression.execute([], null, false, true)

	if expression.has_execute_failed():
		return

	if result is float and is_equal_approx(result, round(result)):
		line_edit.text = str(int(round(result)))
	else:
		line_edit.text = str(result)
