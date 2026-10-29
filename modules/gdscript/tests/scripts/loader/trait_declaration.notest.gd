# T01: declaration script for a cross-file "uses" dependency. It is not run by
# the test runner; the loader pulls it in because of the consumer's "uses".

trait LoadOrderTrait

var health: int = 100


func heal(amount: int) -> int:
	health += amount
	return health
