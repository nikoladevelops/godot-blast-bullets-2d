extends BlastTest
## The live inspector on a spawner: every property has a row that writes it and takes it back, a refused
## value is said, arrays grow and shrink, a search leaves the groups as they were, and a freed object is no error.

const INSPECTOR := preload("res://shared/live_inspector/live_inspector.tscn")

var _spawner: BulletSpawner2D
var _inspector: LiveInspector


func before_each() -> void:
	await super.before_each()
	_spawner = make_spawner()
	_inspector = INSPECTOR.instantiate()
	add(_inspector)
	(_inspector.get_node("Toggle") as Button).pressed.emit()
	var picker: OptionButton = _inspector.get_node("%Picker")
	for i in picker.item_count:
		if picker.get_item_text(i).contains("BulletSpawner2D"):
			picker.select(i)
			picker.item_selected.emit(i)
	assert_eq(_inspector.call("_current"), _spawner, "the spawner is open")


func _rows() -> Array[PropertyRow]:
	var rows: Array[PropertyRow] = []
	rows.assign(_inspector.get_node("%List").find_children("*", "PropertyRow", true, false))
	return rows


func _row(property: String) -> PropertyRow:
	for row in _rows():
		if row.property.name == property:
			return row
	return null


func _status() -> String:
	return (_inspector.get_node("%Status") as Label).text


func _button(root: Node, text: String) -> Button:
	for button: Button in root.find_children("*", "Button", true, false):
		if button.text.begins_with(text) and button.visible:
			return button
	return null


func test_every_property_has_a_row_that_writes_and_undoes() -> void:
	var expected := InspectorProperties.editable(_spawner)
	assert_gt(expected.size(), 20, "the spawner has properties")
	assert_eq(_rows().size(), expected.size(), "one row for each")
	var flipped := 0
	for row in _rows():
		if row.property.type != TYPE_BOOL:
			continue
		var before: bool = _spawner.get(row.property.name)
		var box: CheckBox = row.get_node("Box")
		box.button_pressed = not before
		assert_eq(_spawner.get(row.property.name), not before, "%s: written" % row.property.name)
		box.button_pressed = before
		assert_eq(_spawner.get(row.property.name), before, "%s: undone" % row.property.name)
		flipped += 1
	assert_gt(flipped, 3, "switches were tried")
	expect_no_errors()


func test_a_row_follows_the_game() -> void:
	_spawner.helper_bullets_amount = 9
	_inspector.call("_on_refresh_timeout")
	assert_eq((_row("helper_bullets_amount").get_node("Field") as SpinBox).value, 9.0, "the row shows what the game wrote")


func test_a_refused_value_is_said_and_the_old_one_stays() -> void:
	var data := BulletVolleyData2D.new()
	_inspector.call("_open_child", data, "data")
	var before := data.bounce_cooldown_sec
	(_row("bounce_cooldown_sec").get_node("Field") as SpinBox).value = -3.0
	assert_eq(data.bounce_cooldown_sec, before, "the old value stays")
	assert_string_contains(_status(), "bounce_cooldown_sec refused")
	assert_almost_eq((_row("bounce_cooldown_sec").get_node("Field") as SpinBox).value, before, 0.0001, "and is shown again")
	expect_error("bounce_cooldown_sec")


func test_a_search_leaves_the_groups_as_they_were() -> void:
	var before := _open_groups()
	assert_true(before.values().has(true) and before.values().has(false), "some groups are open, some closed")
	var search: LineEdit = _inspector.get_node("%Search")
	search.text_changed.emit("helper")
	search.text_changed.emit("")
	assert_eq(_open_groups(), before, "as before the search")
	for group: InspectorGroup in _inspector.get_node("%List").get_children():
		var is_open: bool = (group.get_node("Rows") as Control).visible
		assert_true((group.get_node("Header") as Button).text.begins_with("v" if is_open else ">"), "%s: the arrow tells the truth" % group.title)


func _open_groups() -> Dictionary:
	var open := {}
	for group: InspectorGroup in _inspector.get_node("%List").get_children():
		open[group.title] = (group.get_node("Rows") as Control).visible
	return open


func test_resources_and_arrays_grow_open_and_shrink() -> void:
	var data := BulletVolleyData2D.new()
	_inspector.call("_open_child", data, "data")
	var row := _row("effect_layers")
	assert_not_null(_button(row, "+ EffectLayerData2D"), "an array of a Resource class can grow")
	_button(row, "+").pressed.emit()
	_button(row, "+").pressed.emit()
	assert_eq(data.effect_layers.size(), 2, "two layers added")
	var second := data.effect_layers[1]
	_button(row, "x").pressed.emit()
	assert_eq(data.effect_layers, [second], "x takes out its own")
	assert_eq((row.get_node("Lines/Head/Count") as Label).text, "1 item")
	_button(row, "[0]").pressed.emit()
	assert_eq(_inspector.call("_current"), second, "a layer opens")
	(_inspector.get_node("%Back") as Button).pressed.emit()
	assert_eq(_inspector.call("_current"), data, "Back returns")
	assert_null(_button(_row("transforms"), "+"), "plain values cannot")
	expect_no_errors()


func test_rows_of_a_freed_object_do_nothing() -> void:
	var field: SpinBox = _row("helper_bullets_amount").get_node("Field")
	_spawner.free()
	field.value += 1.0
	for row in _rows():
		if row.has_node("Buttons/Open"):
			(row.get_node("Buttons/Open") as Button).pressed.emit()
	_inspector.call("_on_refresh_timeout")
	assert_eq(_inspector.call("_current"), null, "nothing is open")
	expect_no_errors()


## Some names are longer than the column: they end in "..." and the tooltip says all of it.
func test_a_name_too_long_for_its_column_says_so() -> void:
	var long := 0
	for row in _rows():
		var title: Label = row.get_node("Name")
		var width := title.get_theme_font(&"font").get_string_size(title.text, HORIZONTAL_ALIGNMENT_LEFT, -1, title.get_theme_font_size(&"font_size")).x
		if width > title.custom_minimum_size.x:
			long += 1
			assert_eq(title.text_overrun_behavior, TextServer.OVERRUN_TRIM_ELLIPSIS, title.text)
			assert_string_contains(title.tooltip_text, row.property.name)
	assert_gt(long, 0, "a spawner has such names")
