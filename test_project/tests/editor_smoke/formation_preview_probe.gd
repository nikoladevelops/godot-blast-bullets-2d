@tool
extends Node
## Editor smoke probe (tools/run_editor_smoke.py): runs INSIDE the headless
## editor on formation_preview_smoke.tscn and walks BulletFormation2D's slot
## preview: drawn in the editor without any runtime flag, redrawn for every
## slot edit, hidden with its switch, never a node, and join() from a tool
## script refused loudly instead of flying bullets in the editor. Prints one
## "SMOKE OK" line, or "SMOKE FAIL: <step>" lines, then quits the editor.
##
## INERT unless the editor was started by the smoke runner (user argument
## --blast-editor-smoke).

const RUNNER_FLAG := "--blast-editor-smoke"

var frame := 0
var failures: Array = []
var formation: BulletFormation2D


func _process(_delta: float) -> void:
	if not Engine.is_editor_hint() or not OS.get_cmdline_user_args().has(RUNNER_FLAG):
		set_process(false)
		return
	frame += 1
	if frame == 1:
		formation = get_parent().get_node_or_null("BulletFormation2D")
		if formation == null:
			_fail("the BulletFormation2D is missing")
			_finish()
			return
	if formation == null or not is_instance_valid(formation):
		return
	match frame:
		20:
			var info := formation.debug_get_preview()
			if not info["visible"] or info["slots"] != 6 or info["draws"] < 1:
				_fail("the slots are not drawn in the editor: %s" % info)
			if formation.get_child_count(true) != 0:
				_fail("the preview is a node")
			formation.layout = BulletFormation2D.LAYOUT_WINGS
			formation.slot_count = 9
		40:
			if formation.debug_get_preview()["slots"] != 9:
				_fail("an edit did not reach the preview")
			formation.preview_enabled = false
		60:
			if formation.debug_get_preview()["visible"]:
				_fail("preview_enabled = false left it visible")
			formation.preview_enabled = true
			formation.position = Vector2(50, 50)
		80:
			if not formation.debug_get_preview()["visible"]:
				_fail("preview_enabled = true did not bring it back")
			if formation.get_member_count() != 0 or formation.launch() != 0:
				_fail("a formation holds bullets in the editor")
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
