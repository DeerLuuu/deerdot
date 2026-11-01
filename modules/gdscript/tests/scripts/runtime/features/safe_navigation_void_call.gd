extends Node

class Counter:
	var calls := 0

	func bump() -> void:
		calls += 1

	func bump_twice() -> void:
		bump()
		bump()

	func get_calls() -> int:
		return calls

func test() -> void:
	var nil_counter: Counter = null
	nil_counter?.bump()
	print("null target ok")

	var counter := Counter.new()
	counter?.bump()
	counter?.bump_twice()
	print(counter.calls)
	print(counter?.get_calls())

	var nil_node: Node = null
	nil_node?.queue_free()
	print("null node ok")

	var node := Node.new()
	node?.set_name("safe")
	print(node.name)
	node.free()
