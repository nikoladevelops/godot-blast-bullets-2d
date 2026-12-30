extends BlastTest
## The live inspector on a spawner: every property has a row that writes it and takes it back, a refused
## value is said, and a freed object is no error.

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
