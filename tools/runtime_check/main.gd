extends Control
## Calls the plugin's load check (src/register_types.cpp) and prints the outcome
## on stdout and on screen. tools/load_check.py reads these lines:
##   GODOTPP_CHECK_OK <the plugin's own line>   the plugin loaded and answered
##   GODOTPP_CHECK_FAIL <why>                   it did not (the game exits with 1)
##   GODOTPP_CHECK_DONE                         the game ran its frames and quits cleanly

const PREFIX := "PluginLoadCheck_"
const EXPECTED := "Plugin successfully loaded on "
const FRAMES := 10 # run a few frames (rendering, physics) before quitting


func _ready() -> void:
	var line := _call_the_plugin()
	if line.begins_with(EXPECTED):
		_show("GODOTPP_CHECK_OK " + line)
	else:
		_show("GODOTPP_CHECK_FAIL " + line)
		get_tree().quit(1)
		return
	# Load only after report() so a missing library still gets a useful diagnostic.
	if has_meta("checks"):
		var scene := load(get_meta("checks")) as PackedScene
		if scene == null or not await _run_checks(scene):
			_show("GODOTPP_CHECK_FAIL runtime checks")
			get_tree().quit(1)
			return
	else:
		for i in FRAMES:
			await get_tree().process_frame
	print("GODOTPP_CHECK_DONE")
	get_tree().quit(0)


func _call_the_plugin() -> String:
	for singleton: StringName in Engine.get_singleton_list():
		if String(singleton).begins_with(PREFIX):
			var check: Object = Engine.get_singleton(singleton)
			if not check.has_method("report"):
				return "%s has no report() method" % singleton
			return str(check.call("report"))
	var loaded := GDExtensionManager.get_loaded_extensions()
	if not loaded.is_empty():
		return ("%s loaded but has no load check: copy the PluginLoadCheck class and its two"
			+ " registration lines from the template's src/register_types.cpp") % ", ".join(loaded)
	return "no %s* singleton: the plugin library was not loaded (is it in addons/, and was it built for this platform?)" % PREFIX


func _show(text: String) -> void:
	print(text)
	($Result as Label).text = text


func _run_checks(scene: PackedScene) -> bool:
	var checks := scene.instantiate()
	add_child(checks)
	return await checks.run()
