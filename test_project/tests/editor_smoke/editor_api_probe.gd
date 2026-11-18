@tool
extends Node
## Editor smoke probe (tools/run_editor_smoke.py): a @tool script calling the
## factory's spawn and pool methods in the editor. The factory never starts
## there: each call refuses (null / nothing pooled) with ONE warning per
## factory that names the editor, never the runtime "not in the scene tree"
## ERROR (the factory IS in the tree). An ERROR line fails the smoke run.
## Prints "SMOKE OK", or "SMOKE FAIL: <step>" lines, then quits the editor.
##
## INERT unless the editor was started by the smoke runner (user argument
## --blast-editor-smoke).

const RUNNER_FLAG := "--blast-editor-smoke"

var frame := 0
var failures: Array = []


func _process(_delta: float) -> void:
	if not Engine.is_editor_hint() or not OS.get_cmdline_user_args().has(RUNNER_FLAG):
		set_process(false)
		return
	frame += 1
	if frame != 5:
		return
	var factory: BulletFactory2D = get_parent().get_node_or_null("BulletFactory2D")
	if factory == null:
		_fail("the smoke scene lost its factory")
		_finish()
		return
	var data := BulletVolleyData2D.new()
	data.transforms = [Transform2D(0.0, Vector2(10, 10))]
	data.texture_size = Vector2(8, 8)
	for i in 3: # a tool calls every frame: one warning in total
		if factory.spawn_volley(data) != null:
			_fail("spawn_volley returned a volley in the editor")
	var laser := LaserData2D.new()
	if factory.spawn_laser(laser, [Transform2D()]) != null:
		_fail("spawn_laser returned a laser in the editor")
	var key := VolleyPoolKey2D.new()
	key.amount_bullets = 1
	factory.populate_bullets_pool(key, data, 2)
	if factory.populate_lasers_pool(1, 2) != 0:
		_fail("populate_lasers_pool pooled lasers in the editor")
	print("SMOKE STEP editor spawns refused")
	_finish()


func _fail(message: String) -> void:
	failures.append(message)


func _finish() -> void:
	if failures.is_empty():
		print("SMOKE OK")
	else:
		for f in failures:
			print("SMOKE FAIL: " + f)
	get_tree().quit()
