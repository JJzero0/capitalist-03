extends Node
class_name UIFormattingAndFormula

## Shared UI Date & Money Formatting + Exact Decimal Price Input + Dollar Formula Parser
## Designed per Project/TODO_IDEAS.txt (Work Package 1).
## Zero floating-point drift for money values: all dollar parsing, arithmetic, and display
## operate strictly on 64-bit integer cents.

const CONNECTED_META := "_formula_connected"
const MONEY_MODE_META := "_is_money_input"
const MAX_SAFE_I64 := 9223372036854775807
const SECONDS_PER_DAY := 86400


#region Autoload / Scene Tree LineEdit Hook
func _ready() -> void:
	_connect_tree(get_tree().root)
	get_tree().node_added.connect(_on_node_added)


func _on_node_added(node: Node) -> void:
	_connect_tree.call_deferred(node)


func _connect_tree(node: Node) -> void:
	if node is LineEdit:
		_connect_line_edit(node)

	for child in node.get_children():
		_connect_tree(child)


func _connect_line_edit(line_edit: LineEdit) -> void:
	if line_edit.has_meta(CONNECTED_META):
		return

	line_edit.set_meta(CONNECTED_META, true)
	line_edit.text_submitted.connect(func(_text: String): _evaluate_line_edit(line_edit))


func _evaluate_line_edit(line_edit: LineEdit) -> void:
	var raw := line_edit.text.strip_edges()
	if raw.is_empty():
		return

	# Check if this LineEdit is tagged as a money input or contains a '$' sign
	var is_money := bool(line_edit.get_meta(MONEY_MODE_META, false)) or raw.contains("$")

	if is_money:
		var eval_res := evaluate_money_expression_cents(raw)
		if bool(eval_res.get("ok", false)):
			var cents: int = int(eval_res["cents"])
			line_edit.set_meta("_last_valid_cents", cents)
			line_edit.text = format_money_input_plain(cents)
		return

	# Standard formula mode (starts with '=' or contains arithmetic in a money-like expression)
	if not raw.begins_with("="):
		return

	var formula := raw.substr(1).strip_edges()
	if formula.is_empty():
		return

	# First try exact integer-cent evaluation if the formula only uses +, -, *, /, (, ), ., ,
	var exact_res := evaluate_money_expression_cents(formula)
	if bool(exact_res.get("ok", false)):
		var cents: int = int(exact_res["cents"])
		if cents % 100 == 0:
			line_edit.text = str(cents / 100)
		else:
			line_edit.text = format_money_input_plain(cents)
		return

	# Fallback to Godot Expression for general functions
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
#endregion


#region Exact Integer Cent Formatting (No Float Conversion)
static func format_money_cents(cents: int) -> String:
	var negative := cents < 0
	var abs_cents := absi(cents)
	var dollars := abs_cents / 100
	var rem_cents := abs_cents % 100
	var prefix := "-$" if negative else "$"
	return "%s%d.%02d" % [prefix, dollars, rem_cents]


static func format_money_input_plain(cents: int) -> String:
	var negative := cents < 0
	var abs_cents := absi(cents)
	var dollars := abs_cents / 100
	var rem_cents := abs_cents % 100
	var prefix := "-" if negative else ""
	return "%s%d.%02d" % [prefix, dollars, rem_cents]
#endregion


#region Shared Date Formatting (dd/mm/yyyy from Unix Seconds)
static func floor_div_days(unix_seconds: int) -> int:
	var q := unix_seconds / SECONDS_PER_DAY
	var r := unix_seconds % SECONDS_PER_DAY
	if r < 0:
		q -= 1
	return q


static func unix_seconds_to_date_dict(unix_seconds: int) -> Dictionary:
	# Howard Hinnant civil_from_days algorithm (identical to Project/src/simulation/Calendar.h)
	var z := floor_div_days(unix_seconds) + 719468
	var era := (z if z >= 0 else z - 146096) / 146097
	var doe := z - era * 146097
	var yoe := (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365
	var y := yoe + era * 400
	var doy := doe - (365 * yoe + yoe / 4 - yoe / 100)
	var mp := (5 * doy + 2) / 153
	var d := doy - (153 * mp + 2) / 5 + 1
	var m := mp + (3 if mp < 10 else -9)
	y += (1 if m <= 2 else 0)
	return {
		"year": y,
		"month": m,
		"day": d
	}


static func format_date_ddmmyyyy(year: int, month: int, day: int) -> String:
	if year < 0:
		return "%02d/%02d/-%04d" % [day, month, absi(year)]
	return "%02d/%02d/%04d" % [day, month, year]


static func format_unix_date_ddmmyyyy(unix_seconds: int) -> String:
	var d := unix_seconds_to_date_dict(unix_seconds)
	return format_date_ddmmyyyy(int(d["year"]), int(d["month"]), int(d["day"]))
#endregion


#region Shared Table Cell Formatter (Drop-in replacement for Table.gd::_format_value)
static func format_table_cell_value(description: Dictionary, value) -> String:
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
		return format_money_cents(int(value))

	if (unit == "unix_seconds" or key.ends_with("_unix_time")) and (value is int or value is float):
		return format_unix_date_ddmmyyyy(int(value))

	if (unit == "basis_points" or key.ends_with("_bp")) and (value is int or value is float):
		var bp := int(value)
		var whole := bp / 100
		var frac := absi(bp % 100)
		return "%d.%02d%%" % [whole, frac]

	return str(value)
#endregion


#region Exact Decimal Dollar Parser & Expression Evaluator
## Parses a single decimal dollar string into exact integer cents.
## Accepts:
##   "$1200"   -> 120000
##   "$1200.5" -> 120050
##   "1200.50" -> 120050
##   "12,34"   -> 1234
##   ".3"      -> 30
##   ",03"     -> 3
## Rejects:
##   "12.345" (more than 2 fractional digits)
##   "12.3.4" (multiple separators)
##   "" or "." or "$" (no digits)
static func parse_money_cents(raw_input: String) -> Dictionary:
	var s := raw_input.strip_edges()
	if s.is_empty():
		return {"ok": false, "cents": 0, "error": "Empty money input."}

	var idx := 0
	var n := s.length()
	var negative := false

	if idx < n and (s[idx] == "+" or s[idx] == "-"):
		negative = (s[idx] == "-")
		idx += 1

	while idx < n and s[idx] == " ":
		idx += 1

	if idx < n and s[idx] == "$":
		idx += 1
		while idx < n and s[idx] == " ":
			idx += 1

	if idx < n and (s[idx] == "+" or s[idx] == "-"):
		if s[idx] == "-":
			negative = not negative
		idx += 1
		while idx < n and s[idx] == " ":
			idx += 1

	if idx >= n:
		return {"ok": false, "cents": 0, "error": "Missing digits in money input."}

	var whole_dollars: int = 0
	var whole_digits: int = 0
	var frac_cents: int = 0
	var frac_digits: int = 0
	var seen_sep := false

	while idx < n:
		var ch := s[idx]
		if ch >= "0" and ch <= "9":
			var digit := ch.unicode_at(0) - 48
			if not seen_sep:
				if whole_dollars > (MAX_SAFE_I64 / 100 - digit) / 10:
					return {"ok": false, "cents": 0, "error": "Money value overflow."}
				whole_dollars = whole_dollars * 10 + digit
				whole_digits += 1
			else:
				if frac_digits >= 2:
					return {"ok": false, "cents": 0, "error": "More than 2 decimal places are not allowed."}
				frac_cents = frac_cents * 10 + digit
				frac_digits += 1
		elif ch == "." or ch == ",":
			if seen_sep:
				return {"ok": false, "cents": 0, "error": "Multiple decimal separators in money value."}
			seen_sep = true
		elif ch == "_":
			pass
		else:
			return {"ok": false, "cents": 0, "error": "Invalid character '%s' in money input." % ch}
		idx += 1

	if whole_digits == 0 and frac_digits == 0:
		return {"ok": false, "cents": 0, "error": "Money input must contain at least one digit."}

	if frac_digits == 1:
		frac_cents *= 10

	var total_cents := whole_dollars * 100 + frac_cents
	if negative:
		total_cents = -total_cents

	return {"ok": true, "cents": total_cents, "error": ""}


## Evaluates a dollar arithmetic expression into exact integer cents.
## Examples:
##   "12.50 + 3"      -> 1550 ($15.50)
##   "=12,50 + .3"    -> 1280 ($12.80)
##   "($100 - $25)*2" -> 15000 ($150.00)
##   "$10 / 4"        -> 250 ($2.50)
static func evaluate_money_expression_cents(raw_expr: String) -> Dictionary:
	var s := raw_expr.strip_edges()
	if s.begins_with("="):
		s = s.substr(1).strip_edges()
	if s.is_empty():
		return {"ok": false, "cents": 0, "formatted": "", "error": "Empty expression."}

	var parser := _MoneyExprParser.new(s)
	var val := parser.parse_expr()
	parser.skip_ws()
	if not parser.ok or parser.pos < parser.src.length():
		var err := parser.error if not parser.error.is_empty() else "Unexpected trailing characters."
		return {"ok": false, "cents": 0, "formatted": "", "error": err}

	return {
		"ok": true,
		"cents": val,
		"formatted": format_money_cents(val),
		"error": ""
	}


class _MoneyExprParser:
	var src: String
	var pos: int = 0
	var ok: bool = true
	var error: String = ""

	func _init(input_str: String) -> void:
		src = input_str

	func skip_ws() -> void:
		while pos < src.length() and (src[pos] == " " or src[pos] == "\t"):
			pos += 1

	func parse_number_cents() -> int:
		skip_ws()
		if pos < src.length() and src[pos] == "$":
			pos += 1
			skip_ws()

		var start := pos
		var seen_sep := false
		while pos < src.length():
			var c := src[pos]
			if c >= "0" and c <= "9":
				pos += 1
			elif (c == "." or c == ",") and not seen_sep:
				seen_sep = true
				pos += 1
			elif c == "." or c == ",":
				ok = false
				error = "Multiple decimal separators in number."
				return 0
			elif c == "_":
				pos += 1
			else:
				break

		var token := src.substr(start, pos - start)
		var parsed := UIFormattingAndFormula.parse_money_cents(token)
		if not bool(parsed["ok"]):
			ok = false
			error = str(parsed["error"])
			return 0
		return int(parsed["cents"])

	func parse_factor() -> int:
		skip_ws()
		if pos >= src.length():
			ok = false
			error = "Unexpected end of expression."
			return 0

		if src[pos] == "+":
			pos += 1
			return parse_factor()
		if src[pos] == "-":
			pos += 1
			return -parse_factor()

		if src[pos] == "$":
			pos += 1
			skip_ws()

		if pos < src.length() and src[pos] == "(":
			pos += 1
			var inside := parse_expr()
			skip_ws()
			if pos >= src.length() or src[pos] != ")":
				ok = false
				error = "Missing closing parenthesis ')'."
				return 0
			pos += 1
			return inside

		return parse_number_cents()

	func parse_term() -> int:
		var left := parse_factor()
		while ok:
			skip_ws()
			if pos >= src.length():
				break
			var op := src[pos]
			if op != "*" and op != "/":
				break
			pos += 1
			var right_cents := parse_factor()
			if not ok:
				return 0
			if op == "*":
				var prod := left * right_cents
				if prod >= 0:
					left = (prod + 50) / 100
				else:
					left = (prod - 50) / 100
			else:
				if right_cents == 0:
					ok = false
					error = "Division by zero."
					return 0
				var num := left * 100
				if (num >= 0 and right_cents > 0) or (num < 0 and right_cents < 0):
					left = (num + right_cents / 2) / right_cents
				else:
					left = (num - right_cents / 2) / right_cents
		return left

	func parse_expr() -> int:
		var left := parse_term()
		while ok:
			skip_ws()
			if pos >= src.length():
				break
			var op := src[pos]
			if op != "+" and op != "-":
				break
			pos += 1
			var right := parse_term()
			if not ok:
				return 0
			if op == "+":
				left += right
			else:
				left -= right
		return left
#endregion
