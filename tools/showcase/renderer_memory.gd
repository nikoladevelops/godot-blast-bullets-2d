extends "renderers.gd"
## Repeatedly build, draw and destroy the renderer_check fixtures. Compare the
## same point after teardown each lap, allowing delayed GPU frees to drain.
## Run with --fixed-fps 60 --disable-vsync --script <absolute path> -- [laps]


func _run() -> void:
	var args := arguments()
	var laps := 100 if args.is_empty() else args[0].to_int()
	if laps < 1:
		push_error("Expected a positive lap count.")
		quit(1)
		return
	root.size = SIZE
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	orb = _paint(false)
	soft = _paint(true)
	print("MEMORY,lap,video_bytes,texture_bytes,buffer_bytes,static_bytes,objects,resources,nodes,orphans,driver_allocations,device_allocations")
	for lap in range(1, laps + 1):
		for first in range(1, BulletLook2D.get_preset_names().size(), 40):
			await _draw_page(_looks.bind(first))
		for page: Callable in [_beams, _lasers, _status_bullets, _status_sprites, _misc, _explosions]:
			await _draw_page(page)
		mode = "sorted"
		await _draw_page(_misc)
		mode = "plain"
		for frame in 8:
			await process_frame
		await RenderingServer.frame_post_draw
		_sample(lap)
	print("MEMORY DONE ", laps)
	quit()


func _draw_page(page: Callable) -> void:
	_open()
	page.call()
	for frame in 8:
		await process_frame
	await RenderingServer.frame_post_draw
	world.queue_free()
	await process_frame
	await process_frame


func _sample(lap: int) -> void:
	var row := PackedStringArray()
	for monitor: Performance.Monitor in [
		Performance.RENDER_VIDEO_MEM_USED, Performance.RENDER_TEXTURE_MEM_USED,
		Performance.RENDER_BUFFER_MEM_USED, Performance.MEMORY_STATIC,
		Performance.OBJECT_COUNT, Performance.OBJECT_RESOURCE_COUNT,
		Performance.OBJECT_NODE_COUNT, Performance.OBJECT_ORPHAN_NODE_COUNT,
	]:
		row.append(str(int(Performance.get_monitor(monitor))))
	var device := RenderingServer.get_rendering_device()
	row.append(str(device.get_driver_allocation_count()) if device else "")
	row.append(str(device.get_device_allocation_count()) if device else "")
	print("MEMORY,", lap, ",", ",".join(row))
