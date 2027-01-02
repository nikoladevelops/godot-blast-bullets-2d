class_name WebSuites
extends SceneTree
## Run each suite separately so even a hard crash leaves a useful last report.

var http := HTTPRequest.new()
var url: String = JavaScriptBridge.eval("location.origin")


func _initialize() -> void:
	Engine.physics_ticks_per_second = 60
	root.add_child(http)
	_run.call_deferred()


func _post(data: Dictionary) -> void:
	http.request(url + "/result", [], HTTPClient.METHOD_POST, JSON.stringify(data))
	await http.request_completed


func _run() -> void:
	print("Web suites: ", DisplayServer.get_name(), " ", OS.get_cmdline_args())
	http.request(url + "/files.txt")
	var response: Array = await http.request_completed
	await process_frame
	print("Web frame delta: ", root.get_process_delta_time())
	# The desktop -s runner has no current scene. Name searches start there if one exists.
	if current_scene:
		current_scene.queue_free()
		current_scene = null
		await process_frame
	var errors := 0
	for path in response[3].get_string_from_utf8().split("\n", false):
		await _post({"start": path})
		var gut := GutMain.new()
		root.add_child(gut)
		gut.log_level = 0
		gut.start_test.connect(func(test): print("Running ", test))
		gut.add_script("res://" + path)
		GutErrorTracker.register_logger(gut.error_tracker) # expected errors count, others fail the test
		gut.test_scripts()
		await gut.end_run
		GutErrorTracker.deregister_logger(gut.error_tracker)
		var results: Dictionary = gut.get_summary().get_totals()
		var total_errors: int = results["errors"]
		results["errors"] = total_errors - errors
		errors = total_errors
		results["file"] = path
		await _post(results)
		gut.queue_free()
		await process_frame
	await _post({"done": true})
