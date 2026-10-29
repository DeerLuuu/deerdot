extends Node

@Route("/m", method="POST")
func without_spaces() -> void:
	pass

@Route("/m", method = "POST", priority = 2)
func with_spaces() -> void:
	pass

@Tag(id=1, label="one")
var tagged := 1

func test() -> void:
	print("ok")
