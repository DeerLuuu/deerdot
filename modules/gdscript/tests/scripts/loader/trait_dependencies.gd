# T01: the script declaring a used trait is a resource dependency of the script
# that uses it, so an export packs it and the loader can parse it first.

func test():
	var dependencies := ResourceLoader.get_dependencies("res://loader/uses_trait.notest.gd")
	print(dependencies)
