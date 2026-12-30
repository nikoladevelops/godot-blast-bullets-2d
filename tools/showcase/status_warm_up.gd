extends "../tool_tree.gd"
## First freeze of an already flying bullet, in a fresh process. Run once
## with -- cold and once with -- warm, vsync and driver disk cache disabled.
## Read the frame back both times so queued GPU work is included.

const H = preload("res://tests/common/blast_test_helpers.gd")


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var mode := OS.get_cmdline_user_args()[0]
	var factory := BulletFactory2D.new()
	root.add_child(factory)
	var ice := BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)
	ice.bursts = [] # isolate the shell from unrelated look shaders
	ice.end_explosion = null
	ice.death_explosion = null
	var data := H.make_volley_data(1, 0, 60)
	data.transforms = [Transform2D(0, Vector2(320, 220))]
	data.texture_size = Vector2.ONE * 64
	var v := factory.spawn_volley(data)
	if mode == "warm":
		factory.warm_up(ice)
	for i in 45:
		await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	var start := Time.get_ticks_usec()
	v.bullet_add_status(0, ice)
	factory.debug_advance_time(1.0 / 60.0)
	await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	var took := Time.get_ticks_usec() - start
	print("WARM ", RenderingServer.get_current_rendering_method(), " ", mode, " usec ", took, " shells ", factory.debug_get_status_shells().size())
	quit()
