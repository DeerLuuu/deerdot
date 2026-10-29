# Reading a trait's constant through the trait name is an error for the same
# reason: the members are copied into each class that uses the trait, so the
# trait itself has no value to give.

trait T:
	const K := 42


func test():
	print(T.K)
