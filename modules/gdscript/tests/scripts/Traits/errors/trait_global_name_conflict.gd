# Two files declare a top-level trait with the same name. Trait names are
# global, so it cannot be told which declaration is meant: the analyzer reports
# the ambiguity instead of silently using whichever file was parsed first.

const HelperA = preload("trait_duplicate_a.notest.gd")
const HelperB = preload("trait_duplicate_b.notest.gd")


class Consumer:
	uses SameName


func test():
	print(HelperA != null)
	print(HelperB != null)
