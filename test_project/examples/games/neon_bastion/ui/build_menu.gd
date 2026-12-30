extends PanelContainer
## The menu under the board: build on a free pad, upgrade or sell a tower.
## It only shows choices and says what was picked; the game decides.

signal build_pressed(kind: String)
signal upgrade_pressed
signal sell_pressed

const BUILD_BUTTON := preload("res://examples/games/neon_bastion/ui/build_button.tscn")

var _upgrade_cost := 0
@onready var _text: Label = $Lines/Text
@onready var _towers: HBoxContainer = $Lines/Towers
@onready var _actions: HBoxContainer = $Lines/Actions
@onready var _upgrade: Button = $Lines/Actions/Upgrade
@onready var _sell: Button = $Lines/Actions/Sell


## The towers a free pad can get: entries {kind, name, cost, about, icon}.
func show_build_choices(catalog: Array[Dictionary], gold: int) -> void:
	for button in buttons():
		_towers.remove_child(button)
		button.queue_free()
	for entry in catalog:
		var button := BUILD_BUTTON.instantiate()
		_towers.add_child(button)
		button.setup(entry)
		button.pressed.connect(build_pressed.emit.bind(entry.kind))
	_text.text = "Build a tower"
	_towers.show()
	_actions.hide()
	update_gold(gold)
	show()


func show_tower(tower: Node2D, gold: int) -> void:
	_text.text = "%s  tier %d      damage %d   every %.2f s   range %d" % [tower.display_name, tower.tier, tower.damage[tower.tier - 1], tower.interval[tower.tier - 1], tower.range_px]
	_upgrade.visible = tower.tier < 3
	if _upgrade.visible:
		_upgrade_cost = tower.upgrade_cost()
		_upgrade.text = "Upgrade   %d" % _upgrade_cost
	_sell.text = "Sell   +%d" % tower.sell_value()
	_towers.hide()
	_actions.show()
	update_gold(gold)
	show()


## Prices may have become affordable: the buttons change in place
## (rebuilding them would swallow a click that is half way through).
func update_gold(gold: int) -> void:
	for button in buttons():
		button.update_gold(gold)
	_upgrade.disabled = gold < _upgrade_cost


## The buttons of the towers one can build.
func buttons() -> Array[Node]:
	return _towers.get_children()


func _on_upgrade_pressed() -> void:
	upgrade_pressed.emit()


func _on_sell_pressed() -> void:
	sell_pressed.emit()
