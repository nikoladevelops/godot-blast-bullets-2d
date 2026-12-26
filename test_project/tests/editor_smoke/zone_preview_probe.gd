@tool
extends Node
## Editor smoke probe (tools/run_editor_smoke.py): runs INSIDE the headless
## editor on zone_preview_smoke.tscn and walks BulletZone2D's outline: drawn in
## the editor without any runtime flag, redrawn for every edit of the shape,
## hidden with its switch, never a node, and nothing taken there. Prints one
## "SMOKE OK" line, or "SMOKE FAIL: <step>" lines, then quits the editor.
##
## INERT unless the editor was started by the smoke runner (user argument
## --blast-editor-smoke).

const RUNNER_FLAG := "--blast-editor-smoke"

var frame := 0
var failures: Array = []
var zone: BulletZone2D


func _process(_delta: float) -> void:
	if not Engine.is_editor_hint() or not OS.get_cmdline_user_args().has(RUNNER_FLAG):
		set_process(false)
		return
	frame += 1
	if frame == 1:
		zone = get_parent().get_node_or_null("BulletZone2D")
		if zone == null:
			_fail("the BulletZone2D is missing")
			_finish()
			return
	if zone == null or not is_instance_valid(zone):
		return
	match frame:
		20:
			var info := zone.debug_get_preview()
			if not info["visible"] or info["points"] != 65 or info["draws"] < 1:
				_fail("the edge is not drawn in the editor: %s" % info)
			if zone.get_child_count(true) != 0:
				_fail("the preview is a node")
			zone.shape = BulletZone2D.SHAPE_RECTANGLE
		40:
			if zone.debug_get_preview()["points"] != 5:
				_fail("an edit did not reach the preview")
			zone.preview_enabled = false
		60:
			if zone.debug_get_preview()["visible"]:
				_fail("preview_enabled = false left it visible")
			zone.preview_enabled = true
			zone.position = Vector2(50, 50)
		80:
			if not zone.debug_get_preview()["visible"]:
				_fail("preview_enabled = true did not bring it back")
			if zone.count_bullets() != 0 or zone.get_taken_count() != 0:
				_fail("a zone takes bullets in the editor")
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
