extends RefCounted
class_name UIHelpers

static func find_parent_with_method(start: Node, method_name: StringName) -> Node:
	if start == null:
		return null

	var node := start.get_parent()

	while node != null:
		if node.has_method(method_name):
			return node

		node = node.get_parent()

	return null
