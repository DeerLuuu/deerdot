# A class that uses the trait gets the trait's static variables and its
# _static_init(). The static data must be initialized even though the class
# itself declares no static data (audit T07/H4): the compiler only creates the
# static initializer when the using class is marked as having static data.

trait Counted:
	static var total := 5
	static var scaled := 0

	static func _static_init() -> void:
		scaled = total * 2


class User:
	uses Counted


class Plain:
	uses Counted


func test():
	print(User.total)
	print(User.scaled)
	print(Plain.total)
	print(Plain.scaled)
