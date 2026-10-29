# Two inner classes each declare a trait with the same name. A type test must
# tell them apart: the identity of a trait is its fully-qualified name, not the
# short name both declare.

class O1:
	trait Stamp:
		func tag() -> String:
			return "o1"


class O2:
	trait Stamp:
		func tag() -> String:
			return "o2"


class A:
	uses O1.Stamp


class B:
	uses O2.Stamp


func test():
	var a := A.new()
	var b := B.new()
	print(a is O1.Stamp)
	print(a is O2.Stamp)
	print(b is O1.Stamp)
	print(b is O2.Stamp)
	print(a.tag())
	print(b.tag())
