# A trait that uses another trait keeps its own identity, and a type test works
# inside a trait body: it asks whether the value took the trait the body belongs
# to, by its fully-qualified name.

trait IdentityBase:
	func base_tag() -> String:
		return "base"


trait IdentityDerived:
	uses IdentityBase

	func self_is_derived() -> bool:
		return self is IdentityDerived


class TakesDerived:
	uses IdentityDerived


func test():
	var value := TakesDerived.new()
	print(value is IdentityDerived)
	print(value.self_is_derived())
	print(value.base_tag())
