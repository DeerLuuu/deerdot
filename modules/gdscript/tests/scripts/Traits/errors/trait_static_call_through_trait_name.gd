# Calling a trait's function through the trait name used to crash the
# compiler/VM (a null "class" constant reached the bytecode generator). It is
# an analysis error instead: a trait has no instance of its own.

trait T:
	static func make() -> int:
		return 1


func test():
	print(T.make())
