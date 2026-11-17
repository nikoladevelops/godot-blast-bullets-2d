extends BlastTest
## BulletFactory2D.hit_stop: the bullet world slows to a scale for a moment
## of real time, then the scale it had comes back. Overlapping hit-stops
## keep the longest and the strongest; a script that writes time_scale
## during one owns the scale from then on; cancel_hit_stop restores at once.


func test_a_hit_stop_slows_then_restores() -> void:
	factory.time_scale = 0.8
	factory.hit_stop(0.1, 0.05)
	assert_true(factory.is_hit_stopping(), "running")
	assert_almost_eq(factory.time_scale, 0.05, 0.0001, "the world slows at once")
	await idle(3)
	assert_almost_eq(factory.time_scale, 0.05, 0.0001, "for its duration (real time)")
	await idle(5)
	assert_false(factory.is_hit_stopping(), "over after 0.1 s")
	assert_almost_eq(factory.time_scale, 0.8, 0.0001, "the scale it had comes back")


func test_overlapping_hit_stops_keep_the_longest_and_the_strongest() -> void:
	factory.hit_stop(0.1, 0.2)
	factory.hit_stop(0.05, 0.0)
	assert_almost_eq(factory.time_scale, 0.0, 0.0001, "the stronger scale wins")
	factory.hit_stop(0.02, 0.5)
	assert_almost_eq(factory.time_scale, 0.0, 0.0001, "a weaker one later never lifts it")
	await idle(4)
	assert_true(factory.is_hit_stopping(), "the longer duration wins (0.1 s)")
	await idle(4)
	assert_almost_eq(factory.time_scale, 1.0, 0.0001, "then the original scale")


func test_a_script_write_takes_over_and_cancel_restores() -> void:
	factory.hit_stop(1.0)
	factory.time_scale = 0.5
	assert_false(factory.is_hit_stopping(), "a script write ends the hit-stop")
	await idle(3)
	assert_almost_eq(factory.time_scale, 0.5, 0.0001, "and its value stays")
	factory.hit_stop(1.0, 0.1)
	factory.cancel_hit_stop()
	assert_almost_eq(factory.time_scale, 0.5, 0.0001, "cancel restores at once")
	assert_false(factory.is_hit_stopping(), "and ends it")


func test_bad_values_are_refused() -> void:
	factory.hit_stop(NAN)
	expect_error_sequence(["BulletFactory2D: hit_stop duration_sec must be finite and >= 0, nothing changed."])
	factory.hit_stop(0.1, -1.0)
	expect_error_sequence(["BulletFactory2D: hit_stop time_scale must be finite and >= 0, nothing changed."])
	assert_false(factory.is_hit_stopping(), "nothing started")
	factory.hit_stop(0.0)
	assert_false(factory.is_hit_stopping(), "a zero duration is no hit-stop")
	assert_almost_eq(factory.time_scale, 1.0, 0.0001, "and changes nothing")


func test_bullets_freeze_during_a_full_stop() -> void:
	var v := quick_volley()
	await idle(1)
	var before := v.get_bullet_transform(0).origin
	factory.hit_stop(0.1, 0.0)
	await idle(3)
	assert_eq(v.get_bullet_transform(0).origin, before, "a 0 scale freezes the bullets")
	await idle(6)
	assert_ne(v.get_bullet_transform(0).origin, before, "they move again after it")


## A duration that is no multiple of the tick (the countdown overshoots 0)
## still restores the scale.
func test_a_duration_between_ticks_still_restores() -> void:
	factory.time_scale = 0.9
	factory.hit_stop(0.12, 0.05)
	await idle(10)
	assert_false(factory.is_hit_stopping(), "over")
	assert_almost_eq(factory.time_scale, 0.9, 0.0001, "the scale it had comes back")
