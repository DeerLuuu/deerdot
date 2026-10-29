# A class that uses the trait gets the trait's @onready variable. The variable
# must be initialized even though the class itself declares no @onready member
# (audit T06/H3): the compiler only creates @implicit_ready() when the using
# class is marked as using onready.

const ReadyHelper = preload("trait_copied_onready_helper.notest.gd")


class User extends Node:
	uses ReadyMarker

	func _ready() -> void:
		pass


func test():
	var user := User.new()
	# Before _ready: the initializer of an @onready variable has not run yet,
	# so the member holds the type's default value.
	print(user.ready_marker)
	user._ready()
	# After _ready: @implicit_ready() ran, so the trait's initializer was used.
	print(user.ready_marker)
	print(ReadyHelper != null)
	user.free()
