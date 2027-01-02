extends BlastTest
## Slice b of the sweep over what plugin nodes inherit from Godot
## (common/inherited_settings.gd: rules and knobs).
## own process: long
## single worker: many small physics steps


func before_each() -> void:
	await super()
	check_factory_after = false # the level brings its own
	factory.free()


func test_inherited_settings() -> void:
	var wrong: Array[String] = await InheritedSettings.new(self).sweep(1, 2)
	assert_eq("\n".join(wrong.slice(0, 8)), "", "%d problems" % wrong.size())
