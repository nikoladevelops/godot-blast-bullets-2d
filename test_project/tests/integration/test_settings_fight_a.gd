extends BlastTest
## Slice a of the settings fight (common/settings_fight.gd): every setting of
## both spawners is turned off its default inside a small running fight, alone or
## with up to five others. The fight stays sound, and the setting does something:
## without it the same fight runs otherwise. New settings join by themselves.
## Soak with SETTINGS_SEEDS=<turns each> (SETTINGS_FROM=<first turn>), one setting
## with SETTINGS_ONLY=<name,...>, SETTINGS_LOG=1 names each fight before it runs.
## own process: long
## single worker: many small physics steps

const PART := 0


## The fight brings factories of its own.
func before_each() -> void:
	await super()
	check_factory_after = false
	factory.free()


func test_every_setting_does_something_and_breaks_nothing() -> void:
	var wrong: Array[String] = await SettingsFight.judge(self, SettingsFight.slice(PART, 4), PART)
	assert_eq("\n".join(wrong.slice(0, 8)), "", "%d problems" % wrong.size())


func test_a_fight_replays_when_nothing_is_turned() -> void:
	for row in SettingsFight.slice(PART, 4 * 9):
		var got: Dictionary = await SettingsFight.duel(self, row[0], row[1], 5, false, true)
		assert_false(got.effect, "%s.%s: the same fight twice" % row)


func test_the_tables_name_real_settings() -> void:
	var known := SettingsFight.settings("BulletSpawner2D") + SettingsFight.settings("LaserSpawner2D")
	for k: String in SettingsFight.COMPANIONS.keys() + SettingsFight.NO_TRACE.keys():
		assert_true(known.any(func(name): return name == k or (k.ends_with("*") and name.begins_with(k.trim_suffix("*")))), k)
	for row in SettingsFight.COMPANIONS.values() + [SettingsFight.BASE]:
		for k: String in row:
			assert_true(k.begins_with("@") or k in known, k)
