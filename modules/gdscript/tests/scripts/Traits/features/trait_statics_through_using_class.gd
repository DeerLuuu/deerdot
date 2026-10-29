# The supported way to reach a trait's static members: through a class that
# uses the trait. The members are copied into the class, so the class is what
# owns them at runtime.

trait T:
	const K := 42

	static func make() -> int:
		return 7


class C:
	uses T


func test():
	print(C.make())
	print(C.K)
