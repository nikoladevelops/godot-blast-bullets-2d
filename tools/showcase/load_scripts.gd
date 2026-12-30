extends "../tool_tree.gd"
func _initialize() -> void:
	for path in OS.get_cmdline_user_args():
		var s := load(path)
		if s == null:
			print("FAILED ", path)
	quit()
