# The same two declarations, preloaded in the opposite order: the ambiguity is
# reported the same way, and the same declaration (the smallest path) is used,
# so the answer does not depend on which file is parsed first.

const HelperB = preload("trait_duplicate_b.notest.gd")
const HelperA = preload("trait_duplicate_a.notest.gd")


class Consumer:
	uses SameName


func test():
	print(HelperA != null)
	print(HelperB != null)
