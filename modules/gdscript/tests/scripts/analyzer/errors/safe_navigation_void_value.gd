extends Node

class Counter:
	func bump() -> void:
		pass

func test() -> void:
	var counter := Counter.new()
	var x = counter?.bump()
