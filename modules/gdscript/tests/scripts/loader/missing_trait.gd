# T17: a trait that no script declares is reported by name (the spelling-error
# case), as opposed to a declaration that exists but fails to analyze.
extends RefCounted
uses ThisTraitDoesNotExist
