extends BlastTest
## Runner self-test only: MUST pass. Proves the harness can report green at
## all: a GUT that fails to load (a Godot version it does not support) turns
## every canary red, which the failure canaries alone would mistake for
## "detection works" (it did on Godot 4.5 with GUT 9.7).

func test_passes() -> void:
	assert_eq(1 + 1, 2)


func test_runner_keeps_one_physics_tick_per_simulated_frame() -> void:
	assert_eq(Engine.physics_ticks_per_second, 60)
	var start := Engine.get_physics_frames()
	await idle(3)
	assert_eq(Engine.get_physics_frames() - start, 3)
