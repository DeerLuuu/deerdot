# @observable inside a trait: the class that uses the trait gets the copied
# variable together with the generated setter and signal, so the property stays
# observable. Using the trait from more than one class must not report
# "already has a setter" (audit T08/L2/H5).

trait Observed:
	@observable var hp := 100


class First:
	uses Observed


class Second:
	uses Observed


var received := -1


func on_hp_changed(value: int) -> void:
	received = value


func test():
	var first := First.new()
	first.hp_changed.connect(on_hp_changed)
	print(first.hp)
	first.hp = 42
	print(first.hp)
	print(received)

	received = -1
	var second := Second.new()
	second.hp_changed.connect(on_hp_changed)
	second.hp = 7
	print(second.hp)
	print(received)

	# Setting the same value again does not emit the signal.
	second.hp = 7
	print(received)
