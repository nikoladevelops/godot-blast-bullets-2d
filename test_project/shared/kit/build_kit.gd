extends Node
## Builds the shared resource library from the art and sound files:
##   res://shared/kit/frames/   SpriteFrames (bullets, effects, ships, creeps)
##   res://shared/kit/effects/  EffectLayerData2D (sparks, explosions, flashes)
##   res://shared/kit/sounds/   BulletSoundData2D / LaserSoundData2D entries
##   res://shared/kit/ui/       the neon Theme of the examples, the games and the test lab
## Scenes reference these files; rerun after regenerating art or sounds:
##   godot --headless --path test_project res://shared/kit/build_kit.tscn

const ART := "res://shared/art/"
const SND := "res://shared/sound/"
const OUT := "res://shared/kit/"
const COLORS := ["cyan", "magenta", "amber", "green", "violet", "red", "white"]
const SHAPES := ["orb", "big", "ring", "rice", "shard", "needle", "star", "bolt", "dart"]

var _failed := false


func _ready() -> void:
	for dir in ["frames", "effects", "sounds", "ui"]:
		DirAccess.make_dir_recursive_absolute(OUT + dir)
	_build_frames()
	_build_effects()
	_build_sounds()
	_build_theme()
	print("kit built" if not _failed else "kit build FAILED")
	get_tree().quit(1 if _failed else 0)


func _save(res: Resource, path: String) -> void:
	res.take_over_path(path) # an existing file keeps being THE resource at that path
	var err := ResourceSaver.save(res, path)
	if err != OK:
		push_error("could not save %s (%d)" % [path, err])
		_failed = true


func _tex(path: String) -> Texture2D:
	var t := load(ART + path) as Texture2D
	if t == null:
		push_error("missing art: " + path)
		_failed = true
	return t


## One animation from numbered files ("effects/explosion" -> explosion_01.png ...; count 1 = the file itself).
func _add(frames: SpriteFrames, anim: StringName, stem: String, count: int, fps: float, loop: bool) -> void:
	if not frames.has_animation(anim):
		frames.add_animation(anim)
	frames.set_animation_speed(anim, fps)
	frames.set_animation_loop(anim, loop)
	for i in count:
		frames.add_frame(anim, _tex(stem + ".png" if count == 1 else "%s_%02d.png" % [stem, i + 1]))


func _frames(file: String, stem: String, count: int, fps: float, loop: bool) -> SpriteFrames:
	var f := SpriteFrames.new()
	_add(f, &"default", stem, count, fps, loop)
	_save(f, OUT + "frames/%s.tres" % file)
	return f


func _build_frames() -> void:
	for shape in SHAPES:
		for color in COLORS:
			_frames("bullet_%s_%s" % [shape, color], "bullets/%s_%s" % [shape, color], 1, 1.0, true)
	_frames("explosion", "effects/explosion", 16, 26.0, false)
	_frames("hit_spark", "effects/hit_spark", 8, 32.0, false)
	_frames("laser_impact", "effects/laser_impact", 8, 30.0, false)
	_frames("muzzle_flash", "effects/muzzle_flash", 4, 36.0, false)
	_frames("shockwave", "effects/shockwave", 8, 22.0, false)
	_frames("twinkle", "effects/twinkle", 6, 26.0, false)
	_frames("laser_beam", "effects/laser_beam", 4, 14.0, true)
	_frames("laser_orb", "effects/laser_orb", 8, 14.0, true)
	_frames("laser_charge", "effects/laser_charge", 8, 16.0, true)
	for ship in [["player_ship", "player_ship"], ["enemy_fighter", "enemy_ship"]]:
		var f := SpriteFrames.new()
		_add(f, &"default", ship[1] + "/idle", 8, 12.0, true)
		_add(f, &"moving", ship[1] + "/moving", 8, 14.0, true)
		_save(f, OUT + "frames/%s.tres" % ship[0])
	for enemy in ["drone", "bomber", "lancer"]:
		_frames("enemy_" + enemy, "enemy_%s/%s" % [enemy, enemy], 8, 12.0, true)
	for boss in ["warden", "hive", "sovereign"]:
		_frames("boss_" + boss, "bosses/" + boss, 4, 6.0, true)
	for creep in ["scout", "brute", "mite", "guard", "titan"]:
		_frames("creep_" + creep, "creeps/" + creep, 4, 10.0, true)
	for item in ["gem", "coin", "power", "bomb", "heart"]:
		_frames("pickup_" + item, "pickups/" + item, 1, 1.0, true)


func _fx(file: String, frames: String, trigger: EffectLayerData2D.EffectTrigger, scale := 1.0, tint := Color.WHITE) -> EffectLayerData2D:
	var e := EffectLayerData2D.new()
	e.trigger = trigger
	e.sprite_frames = load(OUT + "frames/%s.tres" % frames)
	e.scale = Vector2(scale, scale)
	e.self_modulate = tint
	e.randomize_rotation = true
	e.z_index = 20 # over the bullets
	_save(e, OUT + "effects/%s.tres" % file)
	return e


func _build_effects() -> void:
	# Tints above 1 bloom in the examples' WorldEnvironment (HDR 2D glow).
	# On Any Hit: a spark for every hit that counts, the killing one too (On Hit is for hits a bullet survives).
	_fx("hit_spark", "hit_spark", EffectLayerData2D.EFFECT_ON_ANY_HIT, 0.6, Color(1.4, 1.2, 1.0))
	_fx("hit_spark_cyan", "hit_spark", EffectLayerData2D.EFFECT_ON_ANY_HIT, 0.55, Color(0.5, 1.3, 1.6))
	_fx("hit_spark_magenta", "hit_spark", EffectLayerData2D.EFFECT_ON_ANY_HIT, 0.55, Color(1.6, 0.5, 1.0))
	_fx("pop", "twinkle", EffectLayerData2D.EFFECT_ON_DESTROY, 0.7)
	_fx("clear_pop", "twinkle", EffectLayerData2D.EFFECT_ON_CLEAR, 0.8, Color(1.3, 1.3, 1.6))
	_fx("graze_glint", "twinkle", EffectLayerData2D.EFFECT_ON_HIT, 0.9, Color(1.6, 1.6, 2.0))
	var boom := _fx("explosion", "explosion", EffectLayerData2D.EFFECT_ON_DESTROY, 1.0, Color(1.25, 1.25, 1.25))
	boom.random_scale_min = 0.85
	boom.random_scale_max = 1.15
	_save(boom, boom.resource_path)
	_fx("explosion_small", "explosion", EffectLayerData2D.EFFECT_ON_DESTROY, 0.45, Color(1.25, 1.25, 1.25))
	_fx("explosion_big", "explosion", EffectLayerData2D.EFFECT_ON_DESTROY, 2.4, Color(1.3, 1.3, 1.3))
	_fx("shockwave", "shockwave", EffectLayerData2D.EFFECT_ON_DESTROY, 1.0, Color(1.2, 1.5, 2.0)).randomize_rotation = false
	_fx("shockwave_big", "shockwave", EffectLayerData2D.EFFECT_ON_DESTROY, 4.0, Color(1.2, 1.5, 2.0))
	var flash := _fx("muzzle_flash", "muzzle_flash", EffectLayerData2D.EFFECT_ON_SPAWN, 0.5, Color(1.3, 1.3, 1.3))
	flash.randomize_rotation = false
	flash.offset = Vector2(14, 0)
	_save(flash, flash.resource_path)


func _streams(stem: String, count: int) -> Array[AudioStream]:
	var out: Array[AudioStream] = []
	for i in count:
		var path := SND + (stem + ".wav" if count == 1 else "%s_%02d.wav" % [stem, i + 1])
		var s := load(path) as AudioStream
		if s == null:
			push_error("missing sound: " + path)
			_failed = true
		out.append(s)
	return out


func _mix(sound: Resource, stem: String, count: int, volume_db: float, pitch_spread: float, min_interval: float, voices: int) -> void:
	sound.streams = _streams(stem, count)
	sound.stream_mode = BulletSoundData2D.STREAM_SHUFFLE if count > 1 else BulletSoundData2D.STREAM_RANDOM
	sound.volume_db = volume_db
	sound.random_pitch = pitch_spread
	sound.random_volume_offset_db = 1.0
	sound.min_interval_sec = min_interval
	sound.max_voices = voices


func _sound(file: String, trigger: BulletSoundData2D.SoundTrigger, stem: String, count: int, volume_db: float, pitch_spread := 1.05, min_interval := 0.03, voices := 4) -> BulletSoundData2D:
	var s := BulletSoundData2D.new()
	s.trigger = trigger
	_mix(s, stem, count, volume_db, pitch_spread, min_interval, voices)
	_save(s, OUT + "sounds/%s.tres" % file)
	return s


func _laser_sound(file: String, trigger: LaserSoundData2D.LaserSoundTrigger, stem: String, count: int, volume_db: float) -> LaserSoundData2D:
	var s := LaserSoundData2D.new()
	s.trigger = trigger
	_mix(s, stem, count, volume_db, 1.04, 0.05, 3)
	_save(s, OUT + "sounds/%s.tres" % file)
	return s


func _build_sounds() -> void:
	var shot := BulletSoundData2D.SOUND_ON_SHOT
	_sound("shot_rapid", shot, "game/shot_rapid", 4, -13.0, 1.06, 0.04, 3)
	_sound("shot_spread", shot, "game/shot_spread", 3, -11.0)
	_sound("shot_homing", shot, "game/shot_homing", 3, -12.0)
	_sound("shot_nova", shot, "game/shot_nova", 2, -10.0)
	_sound("enemy_shot", shot, "game/enemy_shot", 4, -20.0, 1.1, 0.07, 3)
	_sound("hit", BulletSoundData2D.SOUND_ON_ANY_HIT, "enemy_hit", 4, -9.0, 1.06, 0.03, 4) # every hit that counts, the killing one too
	_sound("player_hurt", BulletSoundData2D.SOUND_ON_HIT, "player_hurt", 4, -5.0, 1.03, 0.1, 2)
	_sound("explosion", BulletSoundData2D.SOUND_ON_DESTROY, "explosion", 4, -6.0, 1.1, 0.05, 4)
	_sound("graze", BulletSoundData2D.SOUND_ON_GRAZE, "game/graze", 4, -14.0, 1.08, 0.03, 4)
	_sound("gem", BulletSoundData2D.SOUND_ON_HIT, "gem_collect", 3, -12.0, 1.05, 0.03, 4)
	_sound("coin", BulletSoundData2D.SOUND_ON_HIT, "game/coin", 3, -12.0, 1.05, 0.03, 4)
	for one in ["powerup", "heart", "bomb", "build", "upgrade", "sell", "wave_start", "boss_warning", "phase_break", "victory", "defeat",
			"ui_hover", "ui_click", "ui_back", "ui_error"]:
		var s := _sound(one, BulletSoundData2D.SOUND_ON_HIT, "game/" + one, 1, -6.0 if not one.begins_with("ui_") else -12.0, 1.0, 0.0, 2)
		s.positional = false # interface and announcements: the same everywhere
		_save(s, s.resource_path)
	_laser_sound("laser_charge", LaserSoundData2D.LASER_SOUND_ON_CHARGE, "game/laser_charge", 1, -12.0)
	_laser_sound("laser_fire", LaserSoundData2D.LASER_SOUND_ON_FIRE, "laser_fire", 6, -9.0)
	_laser_sound("laser_impact", LaserSoundData2D.LASER_SOUND_ON_HIT, "laser_impact", 4, -12.0)
	var hum := _laser_sound("laser_hum", LaserSoundData2D.LASER_SOUND_ON_FIRE, "game/laser_hum", 1, -18.0)
	hum.follow_beam = true
	hum.random_pitch = 1.0
	hum.fade_out_sec = 0.15
	_save(hum, hum.resource_path)


# ---------------------------------------------------------------- the UI theme
const INK := Color(0.86, 0.93, 1.0)
const CYAN := Color(0.21, 0.91, 1.0)
const PANEL := Color(0.035, 0.05, 0.11, 0.88)


func _box(bg: Color, border: Color, width := 1, radius := 8, pad := 10) -> StyleBoxFlat:
	var b := StyleBoxFlat.new()
	b.bg_color = bg
	b.border_color = border
	b.set_border_width_all(width)
	b.set_corner_radius_all(radius)
	b.set_content_margin_all(pad)
	b.anti_aliasing = true
	return b


func _build_theme() -> void:
	var t := Theme.new()
	t.default_font = load("res://shared/ui/fonts/Exo2.ttf")
	t.default_font_size = 16
	t.set_color(&"font_color", &"Label", INK)
	t.set_color(&"font_shadow_color", &"Label", Color(0, 0, 0, 0.6))
	t.set_constant(&"shadow_offset_x", &"Label", 0)
	t.set_constant(&"shadow_offset_y", &"Label", 1)
	t.set_stylebox(&"panel", &"PanelContainer", _box(PANEL, Color(CYAN, 0.35)))
	t.set_stylebox(&"panel", &"Panel", _box(PANEL, Color(CYAN, 0.35)))
	# Buttons: dim outline, lit when hovered, filled when pressed.
	t.set_stylebox(&"normal", &"Button", _box(Color(0.06, 0.09, 0.18, 0.9), Color(CYAN, 0.45), 1, 8, 12))
	var hover := _box(Color(0.08, 0.16, 0.28, 0.95), CYAN, 2, 8, 12)
	hover.shadow_color = Color(CYAN, 0.35)
	hover.shadow_size = 8
	t.set_stylebox(&"hover", &"Button", hover)
	t.set_stylebox(&"pressed", &"Button", _box(Color(0.10, 0.36, 0.48, 1.0), CYAN, 2, 8, 12))
	t.set_stylebox(&"disabled", &"Button", _box(Color(0.05, 0.06, 0.10, 0.7), Color(0.4, 0.45, 0.55, 0.3), 1, 8, 12))
	var focus := _box(Color(0, 0, 0, 0), Color(CYAN, 0.9), 2, 8, 12)
	focus.draw_center = false
	t.set_stylebox(&"focus", &"Button", focus)
	t.set_color(&"font_color", &"Button", INK)
	t.set_color(&"font_hover_color", &"Button", Color.WHITE)
	t.set_color(&"font_pressed_color", &"Button", Color.WHITE)
	t.set_color(&"font_disabled_color", &"Button", Color(0.5, 0.55, 0.65, 0.6))
	# Bars: a dark trough, the fill is tinted per bar through `modulate`.
	t.set_stylebox(&"background", &"ProgressBar", _box(Color(0.03, 0.04, 0.09, 0.9), Color(1, 1, 1, 0.18), 1, 6, 0))
	t.set_stylebox(&"fill", &"ProgressBar", _box(Color.WHITE, Color(1, 1, 1, 0), 0, 5, 0))
	t.set_color(&"font_color", &"ProgressBar", Color(1, 1, 1, 0))
	_save(t, OUT + "ui/neon_theme.tres")
