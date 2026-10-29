# A trait's static variable cannot be reached through the trait name either:
# every class that uses the trait owns its own copy.

trait T:
	static var counter := 0


func test():
	print(T.counter)
