extends Button
## One tower to build, with its price.

var cost := 0


## entry: {kind, name, cost, about, icon}
func setup(entry: Dictionary) -> void:
	cost = entry.cost
	text = "%s   %d" % [entry.name, cost]
	tooltip_text = entry.about
	icon = entry.icon


func update_gold(gold: int) -> void:
	disabled = gold < cost
