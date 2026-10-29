# A file-level trait with an @onready variable. The class that uses the trait
# must initialize the copied variable in its own @implicit_ready().

extends Node

trait ReadyMarker

@onready var ready_marker := 7
