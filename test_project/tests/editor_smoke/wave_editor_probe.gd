@tool
extends Node
## Editor smoke probe (tools/run_editor_smoke.py): in the editor a wave is an
## ordinary parent. Its enemies stay where they are and are saved with the
## scene, nothing is sent, even by start(), and a health bar shows itself full
## without working every frame. Prints one "SMOKE OK" line, or "SMOKE FAIL:
## <step>" lines, then quits the editor.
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
	var wave: BulletWave2D = get_parent().get_node("BulletWave2D")
	match frame:
		20:
			var foe := wave.get_node_or_null("Foe") as BulletActor2D
			if foe == null or not foe.is_inside_tree() or foe.owner != get_parent():
				_fail("the enemy left its wave in the editor")
			else:
				var bar := (foe.get_node("Bar") as BulletHealthBar).debug_get_state()
				if not bar["drawn"] or bar["running"]:
					_fail("the bar in the editor: %s" % bar)
			if not wave.debug_get_preview()["visible"]:
				_fail("the rectangle is not drawn")
			wave.start()
		40:
			if wave.get_child_count() != 1 or wave.get_alive_count() != 0:
				_fail("start() sent something in the editor")
			var saved := PackedScene.new()
			saved.pack(get_parent())
			var copy := saved.instantiate()
			if copy.get_node_or_null("BulletWave2D/Foe/Bar") == null:
				_fail("the scene was saved without the enemy")
			copy.free()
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
