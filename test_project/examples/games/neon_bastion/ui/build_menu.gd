extends PanelContainer
## The menu under the board: build on a free pad, upgrade or sell a tower.
## It only shows choices and says what was picked; the game decides.

signal build_pressed(kind: String)
signal upgrade_pressed
signal sell_pressed

@onready var _text: Label = $Lines/Text
@onready var _buttons: HBoxContainer = $Lines/Buttons


## The towers a free pad can get: entries {kind, name, cost, about, icon}.
func show_build_choices(catalog: Array[Dictionary], gold: int) -> void:
	_clear()
	_text.text = "Build a tower"
	for entry in catalog:
		var icon: Texture2D = entry.get("icon", null)
		var button := _add_button("%s   %d" % [entry.name, entry.cost], entry.cost, build_pressed.emit.bind(entry.kind), icon)
		button.tooltip_text = entry.about
	update_gold(gold)
	show()


func show_tower(tower: Node2D, gold: int) -> void:
	_clear()
	_text.text = "%s  tier %d      damage %d   every %.2f s   range %d" % [tower.display_name, tower.tier, tower.damage[tower.tier - 1], tower.interval[tower.tier - 1], tower.range_px]
	if tower.tier < 3:
		_add_button("Upgrade   %d" % tower.upgrade_cost(), tower.upgrade_cost(), upgrade_pressed.emit)
	_add_button("Sell   +%d" % tower.sell_value(), 0, sell_pressed.emit)
	update_gold(gold)
	show()


## Prices may have become affordable: the buttons change in place
## (rebuilding them would swallow a click that is half way through).
func update_gold(gold: int) -> void:
	for button: Button in _buttons.get_children():
		button.disabled = gold < int(button.get_meta(&"cost"))


func buttons() -> Array[Node]:
	return _buttons.get_children()


func _clear() -> void:
	for button in _buttons.get_children():
		_buttons.remove_child(button)
		button.queue_free()


func _add_button(text: String, cost: int, action: Callable, icon: Texture2D = null) -> Button:
	var button := Button.new()
	button.text = text
	if icon != null:
		button.icon = icon
		button.expand_icon = true
		button.add_theme_constant_override(&"icon_max_width", 28)
		button.add_theme_constant_override(&"h_separation", 8)
		button.custom_minimum_size = Vector2(0, 42)
	button.focus_mode = Control.FOCUS_NONE
	button.set_meta(&"cost", cost)
	button.pressed.connect(action)
	_buttons.add_child(button)
	return button
