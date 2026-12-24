extends Control

signal submitted(values: Vector2)

@onready var first_input: LineEdit = $VBoxContainer/FirstInput
@onready var second_input: LineEdit = $VBoxContainer/SecondInput

#region Setup
func _ready() -> void:
	hide()

	first_input.placeholder_text = "X"
	second_input.placeholder_text = "Y"

	# Keep the global formula parser away; this popup evaluates its own formulas.
	first_input.set_meta("_formula_connected", true)
	second_input.set_meta("_formula_connected", true)

	first_input.focus_entered.connect(func(): _select_all_deferred(first_input))
	second_input.focus_entered.connect(func(): _select_all_deferred(second_input))

	first_input.text_submitted.connect(func(_text: String): _focus_second())
	second_input.text_submitted.connect(func(_text: String): _submit())
#endregion

#region Public API
func open(initial_values: Vector2) -> void:
	first_input.text = str(roundi(initial_values.x))
	second_input.text = str(roundi(initial_values.y))

	show()
	first_input.grab_focus()
	_select_all_deferred(first_input)
#endregion

#region Focus Flow
func _focus_second() -> void:
	_evaluate_input(first_input)

	second_input.grab_focus()
	_select_all_deferred(second_input)

func _select_all_deferred(input: LineEdit) -> void:
	input.call_deferred("select_all")
#endregion

#region Submit Flow
func _submit() -> void:
	if not _evaluate_input(first_input):
		first_input.grab_focus()
		_select_all_deferred(first_input)
		return

	if not _evaluate_input(second_input):
		second_input.grab_focus()
		_select_all_deferred(second_input)
		return

	hide()
	submitted.emit(Vector2(float(first_input.text), float(second_input.text)))
#endregion

#region Formula Evaluation
func _evaluate_input(input: LineEdit) -> bool:
	var raw := input.text.strip_edges()

	if raw.begins_with("="):
		var result = _evaluate_formula(raw.substr(1).strip_edges())

		if result == null:
			return false

		input.text = _format_number(float(result))
		return true

	if not raw.is_valid_float():
		return false

	input.text = _format_number(float(raw))
	return true

func _evaluate_formula(formula: String):
	if formula.is_empty():
		return null

	var expression := Expression.new()
	var error := expression.parse(formula)

	if error != OK:
		return null

	var result = expression.execute([], null, false, true)

	if expression.has_execute_failed():
		return null

	if result is int or result is float:
		return result

	return null

func _format_number(value: float) -> String:
	if is_equal_approx(value, round(value)):
		return str(int(round(value)))

	return str(value)
#endregion

#region Cancel
func _unhandled_input(event: InputEvent) -> void:
	if not visible:
		return

	if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
		hide()
#endregion
