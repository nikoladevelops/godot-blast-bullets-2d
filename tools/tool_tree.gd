extends SceneTree
## Tool frame numbers and captures use the same clock as the test suites.
func _init() -> void:
	Engine.physics_ticks_per_second = 60


## What stands behind -- on the command line. An exported game on a phone or in a browser
## gets none: tools/device_check.py writes them into the project.
func arguments() -> PackedStringArray:
	var given := OS.get_cmdline_user_args()
	return given if not given.is_empty() else ProjectSettings.get_setting("device_check/arguments", PackedStringArray())


## A file, or a request to the computer that started the device (http://...).
func save(path: String, bytes: PackedByteArray) -> void:
	if not path.begins_with("http"):
		FileAccess.open(path, FileAccess.WRITE).store_buffer(bytes)
		return
	var http := HTTPRequest.new()
	http.process_mode = Node.PROCESS_MODE_ALWAYS # some pages are drawn in a pause
	root.add_child(http)
	http.request_raw(path, [], HTTPClient.METHOD_POST, bytes)
	var answer: Array = await http.request_completed
	if answer[0] != HTTPRequest.RESULT_SUCCESS or answer[1] != 200:
		push_error("not saved: %s (%s, %s)" % [path, answer[0], answer[1]])
	http.queue_free()
