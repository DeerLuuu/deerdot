# A type test on the bare name names the global trait of another file. A value
# that took a same-named trait of a local inner class must not answer true.

const GlobalMarked = preload("trait_identity_global_marked.notest.gd")


class Holder:
	trait Marked:
		func holder_tag() -> String:
			return "holder"


class TookHolder:
	uses Holder.Marked


func test():
	var value := TookHolder.new()
	print(value is Holder.Marked)
	print(value is Marked)
	print(GlobalMarked != null)
	print(value.holder_tag())
