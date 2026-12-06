extends Node
## Count creeps of one kind, entering the road Interval Sec apart.

@export var creep: PackedScene
@export_range(1, 200) var count := 8
@export var interval_sec := 0.9
