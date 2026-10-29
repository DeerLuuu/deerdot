# `?.` must behave the same when the base is a compile-time constant: the
# chain still runs on the evaluated base value, never on a folded null.

func test() -> void:
	var non_constant := "abc"
	print(non_constant?.length())
	print("literal"?.length())
	const constant := "x"
	print(constant?.length())
	print(Vector2(3, 4)?.x)
