#include "bullet_spawner/weapon_presets2d.hpp"

#include "bullet_spawner/bullet_spawner2d.hpp"
#include "bullet_spawner/laser_spawner2d.hpp"
#include "core/color_math2d.hpp"
#include "data/laser_effect_data2d.hpp"

#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

using Look = BulletLook2D;
using Body = LaserBodyLook2D;
using Effect = LaserEffectData2D;

// When a weapon fires and where to: what both kinds of spawners have.
struct Trigger2D {
	int pattern = PATTERN_SHAPE_FAN;
	int amount = 1;
	double spread_degrees = 0.0; // of a fan
	double interval_sec = 0.25;
	int burst = 1; // shots at a pull of the trigger
	double burst_interval_sec = 0.06;
	double inaccuracy_degrees = 0.0; // each bullet up to this much off its line

	void write(Dictionary &r_settings) const {
		r_settings["pattern_source"] = pattern;
		r_settings["helper_bullets_amount"] = amount;
		r_settings["helper_fan_spread"] = Math::deg_to_rad(spread_degrees);
		r_settings["helper_fan_centered"] = true;
		r_settings["helper_fan_step_offset"] = 0.0;
		r_settings["helper_fan_angle_jitter"] = 0.0;
		r_settings["helper_fan_direction_angle"] = 0.0;
		r_settings["helper_ring_radius"] = 24.0;
		r_settings["helper_ring_arc"] = Math::TAU;
		r_settings["helper_ring_face_outward"] = true;
		r_settings["shoot_interval_sec"] = interval_sec;
		r_settings["shoot_interval_max_sec"] = 0.0;
		r_settings["burst_enabled"] = burst > 1;
		r_settings["burst_count"] = burst;
		r_settings["burst_interval_sec"] = burst_interval_sec;
		r_settings["burst_interval_max_sec"] = 0.0;
		r_settings["burst_alternate_mirror"] = false;
		r_settings["telegraph_enabled"] = false;
		r_settings["spin_enabled"] = false;
		r_settings["bullet_rotation_min_degrees"] = -inaccuracy_degrees;
		r_settings["bullet_rotation_max_degrees"] = inaccuracy_degrees;
		r_settings["bullet_position_jitter_min"] = 0.0;
		r_settings["bullet_position_jitter_max"] = 0.0;
	}
};

// ---- Bullets -----------------------------------------------------------------------

Ref<BulletVolleyData2D> bullets_of(Look::Preset look, double size, double radius, double speed, double life_sec) {
	Ref<BulletVolleyData2D> data;
	data.instantiate();
	data->set_look(Look::create_preset(look));
	data->set_texture_size(Vector2(1, 1) * (real_t)size);
	Ref<CircleShape2D> circle;
	circle.instantiate();
	circle->set_radius((real_t)radius);
	data->set_collision_shape(circle);
	Ref<BulletSpeedData2D> flight;
	flight.instantiate();
	flight->set_speed((real_t)speed);
	flight->set_max_speed((real_t)speed);
	data->set_shared_bullet_speed_data(flight);
	data->set_max_life_time(life_sec);
	return data;
}

struct BulletWeapon2D {
	Ref<BulletVolleyData2D> bullets;
	Trigger2D trigger;
	double speed_min = 1.0;
	double speed_max = 1.0;
	double life_min = 1.0;
	double life_max = 1.0;
	double scale_min = 1.0;
	double scale_max = 1.0;
	double homing = 0.0; // how fast a bullet turns to its target; 0: it flies straight
	double homing_delay_sec = 0.0;
	Ref<BulletSplitData2D> split;

	BulletWeapon2D(Look::Preset look, double size, double radius, double speed, double life_sec) :
			bullets(bullets_of(look, size, radius, speed, life_sec)) {}

	// A stream out of a nozzle: puffs that grow, slow down and burn everything
	// they pass.
	void spray(double inaccuracy_degrees, double interval_sec, double drag) {
		trigger.interval_sec = interval_sec;
		trigger.inaccuracy_degrees = inaccuracy_degrees;
		speed_min = 0.85;
		speed_max = 1.1;
		life_min = 0.8;
		life_max = 1.15;
		scale_min = 0.85;
		scale_max = 1.2;
		bullets->set_bullet_max_collision_count(0);
		bullets->set_linear_drag(drag);
		bullets->set_scale_in_sec(0.35);
		bullets->set_scale_in_from(0.35);
	}

	void fan(int amount, double spread_degrees) {
		trigger.amount = amount;
		trigger.spread_degrees = spread_degrees;
	}

	void burst(int shots, double interval_sec) {
		trigger.burst = shots;
		trigger.burst_interval_sec = interval_sec;
	}

	void chase(double smoothing, double delay_sec) {
		homing = smoothing;
		homing_delay_sec = delay_sec;
	}

	// Bursts into a ring of `pieces` where it hits or ends.
	void shatter(int count, const Ref<BulletVolleyData2D> &pieces) {
		Ref<BulletSplitStage2D> stage;
		stage.instantiate();
		stage->set_count(count);
		stage->set_direction_mode(BulletSplitStage2D::DIRECTION_RING);
		stage->set_angle_jitter_degrees(12.0);
		stage->set_speed_mode(BulletSplitStage2D::SPEED_FROM_SPAWN_DATA);
		stage->set_child_data(pieces);
		TypedArray<BulletSplitStage2D> stages;
		stages.push_back(stage);
		split.instantiate();
		split->set_stages(stages);
	}

	Dictionary settings() const {
		Dictionary out;
		trigger.write(out);
		out["spawn_data"] = bullets;
		out["bullet_speed_scale_min"] = speed_min;
		out["bullet_speed_scale_max"] = speed_max;
		out["bullet_life_time_scale_min"] = life_min;
		out["bullet_life_time_scale_max"] = life_max;
		out["bullet_scale_mode"] = scale_min == 1.0 && scale_max == 1.0 ? PatternSpawner2D::BULLET_SCALE_OFF : PatternSpawner2D::BULLET_SCALE_UNIFORM;
		out["bullet_scale_min"] = scale_min;
		out["bullet_scale_max"] = scale_max;
		out["shape_burst_mode"] = 0;
		out["homing_enabled"] = homing > 0.0;
		if (homing > 0.0) { // whom it chases stays the spawner's own
			out["homing_smoothing"] = homing;
			out["homing_delay_sec"] = homing_delay_sec;
		}
		out["split_enabled"] = split.is_valid();
		out["split_data"] = split;
		return out;
	}
};

Dictionary flamethrower() {
	BulletWeapon2D w(Look::PRESET_FLAME, 34.0, 15.0, 430.0, 0.75);
	w.spray(6.0, 0.045, 0.9);
	return w.settings();
}

Dictionary frost_thrower() {
	BulletWeapon2D w(Look::PRESET_FROST_BREATH, 36.0, 16.0, 360.0, 0.85);
	w.spray(9.0, 0.05, 1.0);
	return w.settings();
}

Dictionary poison_sprayer() {
	BulletWeapon2D w(Look::PRESET_POISON_CLOUD, 40.0, 18.0, 380.0, 1.5);
	w.spray(12.0, 0.08, 1.5);
	return w.settings();
}

Dictionary water_cannon() {
	BulletWeapon2D w(Look::PRESET_WATER, 22.0, 8.0, 660.0, 0.9);
	w.trigger.interval_sec = 0.035;
	w.trigger.inaccuracy_degrees = 2.5;
	w.speed_min = 0.92;
	w.speed_max = 1.05;
	w.scale_min = 0.8;
	w.scale_max = 1.15;
	return w.settings();
}

Dictionary sandblaster() {
	BulletWeapon2D w(Look::PRESET_SAND, 30.0, 13.0, 560.0, 0.6);
	w.spray(8.0, 0.05, 0.8);
	return w.settings();
}

Dictionary machine_gun() {
	BulletWeapon2D w(Look::PRESET_TRACER, 14.0, 4.0, 1150.0, 1.1);
	w.trigger.interval_sec = 0.08;
	w.trigger.inaccuracy_degrees = 2.5;
	w.bullets->set_continuous_collision(true);
	return w.settings();
}

Dictionary shotgun() {
	BulletWeapon2D w(Look::PRESET_TRACER, 12.0, 4.0, 980.0, 0.42);
	w.fan(8, 26.0);
	w.trigger.interval_sec = 0.8;
	w.trigger.inaccuracy_degrees = 2.0;
	w.speed_min = 0.82;
	w.speed_max = 1.08;
	w.bullets->set_continuous_collision(true);
	return w.settings();
}

Dictionary sniper_rifle() {
	BulletWeapon2D w(Look::PRESET_NEON_BOLT, 22.0, 5.0, 2600.0, 1.0);
	w.trigger.interval_sec = 1.4;
	w.bullets->set_bullet_max_collision_count(4);
	w.bullets->set_continuous_collision(true);
	return w.settings();
}

Dictionary rocket_launcher() {
	BulletWeapon2D w(Look::PRESET_ROCKET, 30.0, 9.0, 140.0, 3.0);
	w.trigger.interval_sec = 1.1;
	const Ref<BulletSpeedData2D> flight = w.bullets->get_shared_bullet_speed_data();
	flight->set_max_speed(900.0);
	flight->set_acceleration(1100.0);
	return w.settings();
}

Dictionary homing_missiles() {
	BulletWeapon2D w(Look::PRESET_ROCKET, 20.0, 6.0, 340.0, 4.0);
	w.fan(4, 110.0);
	w.trigger.interval_sec = 1.3;
	w.chase(5.0, 0.2);
	return w.settings();
}

Dictionary plasma_rifle() {
	BulletWeapon2D w(Look::PRESET_PLASMA, 24.0, 8.0, 760.0, 1.4);
	w.trigger.interval_sec = 0.5;
	w.trigger.inaccuracy_degrees = 1.0;
	w.burst(3, 0.07);
	return w.settings();
}

Dictionary lightning_ball() {
	BulletWeapon2D w(Look::PRESET_LIGHTNING_BALL, 46.0, 18.0, 170.0, 4.0);
	w.trigger.interval_sec = 1.2;
	w.bullets->set_bullet_max_collision_count(0);
	return w.settings();
}

Dictionary ice_shards() {
	BulletWeapon2D w(Look::PRESET_ICE_SHARD, 26.0, 7.0, 640.0, 1.4);
	w.fan(5, 34.0);
	w.trigger.interval_sec = 0.55;
	return w.settings();
}

Dictionary fireball() {
	BulletWeapon2D w(Look::PRESET_FIREBALL, 40.0, 14.0, 460.0, 1.6);
	w.trigger.interval_sec = 0.7;
	w.shatter(8, bullets_of(Look::PRESET_FIREBALL, 14.0, 5.0, 260.0, 0.35));
	return w.settings();
}

Dictionary shurikens() {
	BulletWeapon2D w(Look::PRESET_SHURIKEN, 26.0, 9.0, 700.0, 1.4);
	w.fan(3, 22.0);
	w.trigger.interval_sec = 0.45;
	w.bullets->set_bullet_max_collision_count(2);
	return w.settings();
}

Dictionary bow() {
	BulletWeapon2D w(Look::PRESET_ARROW, 34.0, 6.0, 940.0, 1.5);
	w.trigger.interval_sec = 0.6;
	w.bullets->set_continuous_collision(true);
	return w.settings();
}

Dictionary magic_missiles() {
	BulletWeapon2D w(Look::PRESET_MAGIC_MISSILE, 22.0, 7.0, 430.0, 3.0);
	w.trigger.interval_sec = 1.3;
	w.trigger.inaccuracy_degrees = 55.0;
	w.burst(6, 0.06);
	w.chase(6.0, 0.15);
	return w.settings();
}

Dictionary sound_cannon() {
	BulletWeapon2D w(Look::PRESET_SOUND_WAVE, 46.0, 20.0, 420.0, 1.2);
	w.trigger.interval_sec = 1.0;
	w.burst(3, 0.09);
	w.bullets->set_bullet_max_collision_count(0);
	w.bullets->set_scale_in_sec(0.9);
	w.bullets->set_scale_in_from(0.35);
	return w.settings();
}

Dictionary nova() {
	BulletWeapon2D w(Look::PRESET_HOLY_STAR, 22.0, 7.0, 330.0, 1.8);
	w.trigger.pattern = PATTERN_SHAPE_RING;
	w.trigger.amount = 24;
	w.trigger.interval_sec = 1.5;
	return w.settings();
}

Dictionary flak_cannon() {
	BulletWeapon2D w(Look::PRESET_MAGMA, 26.0, 9.0, 680.0, 0.5);
	w.trigger.interval_sec = 0.9;
	w.life_min = 0.85;
	w.life_max = 1.15;
	w.shatter(12, bullets_of(Look::PRESET_TRACER, 12.0, 4.0, 700.0, 0.3));
	return w.settings();
}

// ---- Lasers ------------------------------------------------------------------------

struct LaserWeapon2D {
	Ref<LaserData2D> laser;
	Trigger2D trigger;
	bool burns = false;

	LaserWeapon2D(LaserData2D::LaserType type, double length, double width) {
		laser.instantiate();
		laser->set_type(type);
		laser->set_length(length);
		laser->set_width(width);
		laser->set_charge_sec(0.0);
		laser->set_grow_sec(0.0);
	}

	void paint(Body::Preset body) { laser->set_body_look(Body::create_preset(body)); }

	// Burns while the trigger is held, and hits ten times a second.
	void hold() {
		burns = true;
		laser->set_grow_sec(0.06);
		laser->set_active_sec(0.4); // of a single shot (shoot_once)
		laser->set_fade_sec(0.1);
		laser->set_hit_interval_sec(0.1);
		trigger.interval_sec = 0.15; // dark for that long once it went out
	}

	// Throws what bullets of `look` throw when they hit.
	void add_burst(Effect::LaserEffectTrigger event, Effect::EffectPoint at, Look::Preset look, double size, double chance = 1.0) {
		const TypedArray<LookBurst2D> bursts = Look::create_preset(look)->get_bursts();
		for (int64_t i = 0; i < bursts.size(); ++i) {
			const Ref<LookBurst2D> burst = bursts[i];
			if (!(burst->get_triggers() & 1 << EffectLayerData2D::EFFECT_ON_ANY_HIT)) {
				continue;
			}
			burst->set_chance(chance);
			Ref<LaserEffectData2D> effect;
			effect.instantiate();
			effect->set_trigger(event);
			effect->set_at(at);
			effect->set_burst(burst);
			effect->set_burst_size(size);
			Array effects = laser->get_effects().duplicate();
			effects.push_back(effect);
			laser->set_effects(effects);
			return;
		}
	}

	Dictionary settings() const {
		Dictionary out;
		trigger.write(out);
		out["laser_data"] = laser;
		out["keep_burning"] = burns;
		return out;
	}
};

Dictionary laser_rifle() {
	LaserWeapon2D w(LaserData2D::LASER_BOLT, 70.0, 7.0);
	w.laser->set_speed(1700.0);
	w.laser->set_active_sec(1.2);
	w.laser->set_fade_sec(0.08);
	w.laser->set_pierce_limit(1);
	w.laser->set_hit_interval_sec(0.0);
	w.laser->set_body_look(Body::create_preset(Body::PRESET_NEON, Color(1.0f, 0.12f, 0.1f)));
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_NEON_BOLT, 20.0);
	w.trigger.interval_sec = 0.14;
	w.trigger.inaccuracy_degrees = 1.0;
	return w.settings();
}

Dictionary laser_beam() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 700.0, 8.0);
	w.laser->set_body_look(Body::create_preset(Body::PRESET_NEON, Color(0.15f, 1.0f, 0.35f)));
	w.hold();
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_NEON_BOLT, 18.0);
	return w.settings();
}

Dictionary flame_jet() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 260.0, 20.0);
	w.paint(Body::PRESET_FLAME_JET);
	w.hold();
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_FLAME, 26.0);
	w.add_burst(Effect::LASER_EFFECT_ON_ACTIVE, Effect::AT_BODY, Look::PRESET_FLAME, 14.0, 0.35);
	return w.settings();
}

Dictionary freeze_ray() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 460.0, 11.0);
	w.paint(Body::PRESET_FREEZE_RAY);
	w.hold();
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_FROST_ORB, 22.0);
	w.add_burst(Effect::LASER_EFFECT_ON_ACTIVE, Effect::AT_BODY, Look::PRESET_FROST_BREATH, 14.0, 0.3);
	return w.settings();
}

Dictionary water_jet() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 400.0, 13.0);
	w.paint(Body::PRESET_WATER_JET);
	w.hold();
	w.laser->set_pierce_limit(1);
	w.add_burst(Effect::LASER_EFFECT_ON_ACTIVE, Effect::AT_TIP, Look::PRESET_WATER, 18.0, 0.4);
	return w.settings();
}

Dictionary acid_stream() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 320.0, 13.0);
	w.paint(Body::PRESET_ACID);
	w.hold();
	w.laser->set_pierce_limit(1);
	w.add_burst(Effect::LASER_EFFECT_ON_ACTIVE, Effect::AT_TIP, Look::PRESET_ACID, 16.0, 0.35);
	return w.settings();
}

Dictionary tesla_coil() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 420.0, 10.0);
	w.laser->set_aim(LaserData2D::LASER_AIM_LOCK_ON);
	w.laser->set_lightning(LaserLightning2D::create());
	w.laser->set_chain_jumps(3);
	w.laser->set_chain_range(180.0);
	w.laser->set_active_sec(0.18);
	w.laser->set_fade_sec(0.12);
	w.laser->set_hit_interval_sec(0.0);
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_LIGHTNING_BALL, 20.0);
	w.trigger.interval_sec = 0.6;
	return w.settings();
}

Dictionary rail_gun() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 1600.0, 9.0);
	w.paint(Body::PRESET_ARCANE);
	w.laser->set_active_sec(0.06);
	w.laser->set_fade_sec(0.4);
	w.laser->set_hit_interval_sec(0.0);
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_ARCANE_ORB, 26.0);
	w.add_burst(Effect::LASER_EFFECT_ON_FIRE, Effect::AT_MUZZLE, Look::PRESET_ARCANE_ORB, 30.0);
	w.trigger.interval_sec = 1.3;
	return w.settings();
}

Dictionary death_ray() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 1300.0, 40.0);
	w.paint(Body::PRESET_PLASMA);
	w.laser->set_charge_sec(0.9);
	w.laser->set_grow_sec(0.15);
	w.laser->set_active_sec(1.8);
	w.laser->set_fade_sec(0.35);
	w.laser->set_hit_interval_sec(0.1);
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_PLASMA, 34.0);
	w.add_burst(Effect::LASER_EFFECT_ON_ACTIVE, Effect::AT_BODY, Look::PRESET_SPARK, 20.0, 0.5);
	w.trigger.interval_sec = 4.0;
	return w.settings();
}

Dictionary plasma_snake() {
	LaserWeapon2D w(LaserData2D::LASER_CURVY, 200.0, 10.0);
	w.paint(Body::PRESET_PLASMA);
	w.laser->set_aim(LaserData2D::LASER_AIM_TRACK);
	w.laser->set_turn_rate_degrees(400.0);
	w.laser->set_keep_tracking_when_active(true);
	w.laser->set_speed(480.0);
	w.laser->set_wave_amplitude(10.0);
	w.laser->set_active_sec(2.5);
	w.laser->set_fade_sec(0.25);
	w.laser->set_hit_interval_sec(0.0);
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_PLASMA, 24.0);
	w.trigger.interval_sec = 0.9;
	return w.settings();
}

Dictionary prism() {
	LaserWeapon2D w(LaserData2D::LASER_BEAM, 520.0, 8.0);
	w.paint(Body::PRESET_RAINBOW);
	w.trigger.amount = 5;
	w.trigger.spread_degrees = 44.0;
	w.hold();
	w.add_burst(Effect::LASER_EFFECT_ON_HIT, Effect::AT_EVENT, Look::PRESET_RAINBOW_STAR, 20.0);
	return w.settings();
}

// ---- Colors ------------------------------------------------------------------------

void paint_bullets(const Ref<BulletVolleyData2D> &bullets, const Color &color) {
	const Ref<Look> look = bullets.is_valid() ? bullets->get_look() : Ref<Look>();
	if (look.is_valid()) {
		look->set_gradient(Ref<Gradient>());
		look->set_recolor(true);
		look->set_color(color);
	}
}

void paint_laser(const Ref<LaserData2D> &laser, const Color &color) {
	if (laser.is_null()) {
		return;
	}
	if (laser->get_body_look().is_valid()) {
		laser->get_body_look()->recolor(color);
	}
	if (laser->get_lightning().is_valid()) {
		laser->get_lightning()->set_color(color);
		laser->get_lightning()->set_core_color(color.lerp(Color(1.0f, 1.0f, 1.0f), 0.8f));
	}
	const Array effects = laser->get_effects();
	for (int64_t i = 0; i < effects.size(); ++i) {
		((Ref<LaserEffectData2D>)effects[i])->set_burst_color(color);
	}
}

} // namespace

const std::vector<WeaponPreset2D> &bullet_weapons2d() {
	static const std::vector<WeaponPreset2D> weapons = {
		{ "Choose a Weapon", nullptr },
		{ "Flamethrower", flamethrower },
		{ "Frost Thrower", frost_thrower },
		{ "Poison Sprayer", poison_sprayer },
		{ "Water Cannon", water_cannon },
		{ "Sandblaster", sandblaster },
		{ "Machine Gun", machine_gun },
		{ "Shotgun", shotgun },
		{ "Sniper Rifle", sniper_rifle },
		{ "Rocket Launcher", rocket_launcher },
		{ "Homing Missiles", homing_missiles },
		{ "Plasma Rifle", plasma_rifle },
		{ "Lightning Ball", lightning_ball },
		{ "Ice Shards", ice_shards },
		{ "Fireball", fireball },
		{ "Shurikens", shurikens },
		{ "Bow", bow },
		{ "Magic Missiles", magic_missiles },
		{ "Sound Cannon", sound_cannon },
		{ "Nova", nova },
		{ "Flak Cannon", flak_cannon },
	};
	return weapons;
}

const std::vector<WeaponPreset2D> &laser_weapons2d() {
	static const std::vector<WeaponPreset2D> weapons = {
		{ "Choose a Weapon", nullptr },
		{ "Laser Rifle", laser_rifle },
		{ "Laser Beam", laser_beam },
		{ "Flame Jet", flame_jet },
		{ "Freeze Ray", freeze_ray },
		{ "Water Jet", water_jet },
		{ "Acid Stream", acid_stream },
		{ "Tesla Coil", tesla_coil },
		{ "Rail Gun", rail_gun },
		{ "Death Ray", death_ray },
		{ "Plasma Snake", plasma_snake },
		{ "Prism", prism },
	};
	return weapons;
}

PackedStringArray weapon_names2d(const std::vector<WeaponPreset2D> &weapons) {
	PackedStringArray names;
	for (const WeaponPreset2D &weapon : weapons) {
		names.push_back(weapon.name);
	}
	return names;
}

Dictionary weapon_settings2d(const std::vector<WeaponPreset2D> &weapons, int weapon, const Color &color, const String &class_name, const char *kept) {
	if (weapon <= 0 || weapon >= (int)weapons.size()) {
		UtilityFunctions::push_error(class_name + vformat(": weapon must be between 1 and %d%s.", (int)weapons.size() - 1, kept));
		return Dictionary();
	}
	if (!color_is_finite2d(color)) {
		UtilityFunctions::push_error(class_name + String(": color must be finite") + kept + ".");
		return Dictionary();
	}
	const Dictionary settings = weapons[weapon].make();
	if (color.a > 0.0f) {
		paint_bullets(settings.get("spawn_data", Variant()), color);
		paint_laser(settings.get("laser_data", Variant()), color);
		const Ref<BulletSplitData2D> split = settings.get("split_data", Variant());
		const TypedArray<BulletSplitStage2D> stages = split.is_valid() ? split->get_stages() : TypedArray<BulletSplitStage2D>();
		for (int64_t i = 0; i < stages.size(); ++i) {
			paint_bullets(((Ref<BulletSplitStage2D>)stages[i])->get_child_data(), color);
		}
	}
	return settings;
}

String weapon_menu2d(const std::vector<WeaponPreset2D> &weapons) {
	return String(",").join(weapon_names2d(weapons));
}

} // namespace BlastBullets2D
