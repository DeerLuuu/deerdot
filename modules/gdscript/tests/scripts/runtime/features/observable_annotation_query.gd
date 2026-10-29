extends Node

signal hp_changed(new_hp)

@observable("hp_changed")
var hp := 10

@observable
var automatic := 1

@export var exported := 5


func test() -> void:
	var script: GDScript = get_script()
	# "@observable" is a built-in annotation, but it is still queryable metadata:
	# registering it must not make the query API forget it (audit B-2a).
	print(script.has_annotation(&"hp", &"observable"))
	print(script.get_annotation(&"hp", &"observable"))
	print(script.has_annotation(&"automatic", &"observable"))
	print(script.get_annotation(&"automatic", &"observable"))
	var all := script.get_annotations(&"hp")
	print(all.size())
	print(all[0]["name"], all[0]["args"])
	# Other built-in annotations keep their own behavior and are not metadata.
	print(script.has_annotation(&"exported", &"export"))
	var symbols := script.get_annotation_symbols()
	var names: Array[String] = []
	for symbol: StringName in symbols:
		names.append(String(symbol))
	names.sort()
	print(names)
