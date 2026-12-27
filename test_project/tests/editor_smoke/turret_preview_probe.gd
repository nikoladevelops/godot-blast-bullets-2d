@tool
extends Node
## Editor smoke probe (tools/run_editor_smoke.py): runs INSIDE the headless
## editor on turret_preview_smoke.tscn and walks BulletTurret2D's outline: its
## range is drawn without any runtime flag, redrawn for an edit, hidden with
## its switch, never a node, and the turret never turns there (a turned tower
## would be saved with the scene). Prints one "SMOKE OK" line, or
## "SMOKE FAIL: <step>" lines, then quits the editor.
##
## INERT unless the editor was started by the smoke runner (user argument
## --blast-editor-smoke).

const RUNNER_FLAG := "--blast-editor-smoke"

var frame := 0
var failures: Array = []
var turret: BulletTurret2D
var circle_points := 0


func _process(_delta: float) -> void:
	if not Engine.is_editor_hint() or not OS.get_cmdline_user_args().has(RUNNER_FLAG):
		set_process(false)
		return
	frame += 1
	if frame == 1:
		turret = get_parent().get_node_or_null("BulletTurret2D")
		if turret == null:
			_fail("the BulletTurret2D is missing")
			_finish()
			return
	if turret == null or not is_instance_valid(turret):
		return
	match frame:
		20:
			var info := turret.debug_get_preview()
			circle_points = info["points"]
			if not info["visible"] or circle_points < 32 or info["draws"] < 1:
				_fail("the range is not drawn in the editor: %s" % info)
			if turret.get_child_count(true) != 0:
				_fail("the preview is a node")
			turret.min_range = 20.0
		40:
			if turret.debug_get_preview()["points"] <= circle_points:
				_fail("an edit did not reach the preview")
			turret.preview_enabled = false
		60:
			if turret.debug_get_preview()["visible"]:
				_fail("preview_enabled = false left it visible")
			turret.preview_enabled = true
		80:
			if not turret.debug_get_preview()["visible"]:
				_fail("preview_enabled = true did not bring it back")
			if turret.rotation != 0.0 or turret.has_target():
				_fail("a turret aims in the editor")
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
