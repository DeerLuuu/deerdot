# A file-level trait whose short name is also declared by a trait of an inner
# class in another script: a type test must not confuse the two.

trait Marked

var global_mark := 1
