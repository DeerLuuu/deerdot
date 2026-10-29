# A file-level trait whose short name is also declared by the script that
# imports this file: the two traits must not answer for each other.

trait Shared

var helper_mark := 1


class HelperUser:
	uses Shared
