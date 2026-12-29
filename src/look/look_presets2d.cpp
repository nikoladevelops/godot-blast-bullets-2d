#include "look/look_presets2d.hpp"

#include "look/bullet_look2d.hpp"

#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>

#include <algorithm>
#include <iterator>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {

using L = LookLayer2D;
using P = BulletLook2D;

struct PresetName {
	const char *constant;
	const char *name;
};

constexpr PresetName NAMES[BulletLook2D::PRESET_COUNT] = {
	{ "PRESET_CUSTOM", "Custom" },
	{ "PRESET_FIREBALL", "Fireball" },
	{ "PRESET_FLAME", "Flame" },
	{ "PRESET_METEOR", "Meteor" },
	{ "PRESET_MAGMA", "Magma" },
	{ "PRESET_ICE_SHARD", "Ice Shard" },
	{ "PRESET_FROST_ORB", "Frost Orb" },
	{ "PRESET_SNOWFLAKE", "Snowflake" },
	{ "PRESET_FROST_BREATH", "Frost Breath" },
	{ "PRESET_POISON_DROP", "Poison Drop" },
	{ "PRESET_POISON_CLOUD", "Poison Cloud" },
	{ "PRESET_ACID", "Acid" },
	{ "PRESET_LIGHTNING_BALL", "Lightning Ball" },
	{ "PRESET_THUNDER_SPEAR", "Thunder Spear" },
	{ "PRESET_SPARK", "Spark" },
	{ "PRESET_ARCANE_ORB", "Arcane Orb" },
	{ "PRESET_MAGIC_MISSILE", "Magic Missile" },
	{ "PRESET_SHADOW", "Shadow" },
	{ "PRESET_VOID", "Void" },
	{ "PRESET_HOLY_STAR", "Holy Star" },
	{ "PRESET_SPIRIT", "Spirit" },
	{ "PRESET_NATURE", "Nature" },
	{ "PRESET_BLOOD", "Blood" },
	{ "PRESET_WATER", "Water" },
	{ "PRESET_BUBBLE", "Bubble" },
	{ "PRESET_SMOKE", "Smoke" },
	{ "PRESET_DUST", "Dust" },
	{ "PRESET_NEON_BOLT", "Neon Bolt" },
	{ "PRESET_PLASMA", "Plasma" },
	{ "PRESET_TRACER", "Tracer" },
	{ "PRESET_ROCKET", "Rocket" },
	{ "PRESET_ORB", "Orb" },
	{ "PRESET_RAINBOW_STAR", "Rainbow Star" },
	{ "PRESET_SAND", "Sand" },
	{ "PRESET_SANDSTORM", "Sandstorm" },
	{ "PRESET_ROCK", "Rock" },
	{ "PRESET_MUD", "Mud" },
	{ "PRESET_CRYSTAL", "Crystal" },
	{ "PRESET_ASH", "Ash" },
	{ "PRESET_STEAM", "Steam" },
	{ "PRESET_WIND", "Wind" },
	{ "PRESET_STEEL", "Steel" },
	{ "PRESET_GOLD", "Gold" },
	{ "PRESET_ARROW", "Arrow" },
	{ "PRESET_SHURIKEN", "Shuriken" },
	{ "PRESET_SOUND_WAVE", "Sound Wave" },
	{ "PRESET_MUSIC", "Music" },
	{ "PRESET_SLIME", "Slime" },
	{ "PRESET_INK", "Ink" },
	{ "PRESET_BLOSSOM", "Blossom" },
	{ "PRESET_HEART", "Heart" },
	{ "PRESET_CONFETTI", "Confetti" },
	{ "PRESET_SUN", "Sun" },
	{ "PRESET_MOON", "Moon" },
	{ "PRESET_CURSE", "Curse" },
	{ "PRESET_RADIATION", "Radiation" },
	{ "PRESET_HEAL", "Heal" },
	{ "PRESET_SOUL_FIRE", "Soul Fire" },
	{ "PRESET_BLIZZARD", "Blizzard" },
	{ "PRESET_INFERNO", "Inferno" },
	{ "PRESET_THUNDERSTORM", "Thunderstorm" },
};

} // namespace

// ---- Building blocks -----------------------------------------------------------------

void LookPresets2D::add(const Ref<LookLayer2D> &layer, const Ramp &ramp, double brightness, double glow) {
	PackedFloat32Array offsets;
	PackedColorArray colors;
	for (const auto &[offset, color] : ramp) {
		offsets.push_back(offset);
		colors.push_back(color);
	}
	Ref<Gradient> gradient;
	gradient.instantiate();
	gradient->set_offsets(offsets);
	gradient->set_colors(colors);
	layer->set_gradient(gradient);
	layer->set_brightness(brightness);
	layer->set_glow(glow);
	if (open_burst != nullptr) {
		TypedArray<LookLayer2D> held = open_burst->get_layers();
		held.push_back(layer);
	} else {
		layers.push_back(layer);
	}
}

LookBody2D &LookPresets2D::body(int picture, double size, const Ramp &ramp, double brightness, double glow) {
	Ref<LookBody2D> made;
	made.instantiate();
	made->picture = picture;
	made->size = size;
	add(made, ramp, brightness, glow);
	return **made;
}

LookTail2D &LookPresets2D::tail(double length, double width, const Ramp &ramp, double brightness, double glow) {
	Ref<LookTail2D> made;
	made.instantiate();
	made->length = length;
	made->width = width;
	made->end_width = width * 0.12;
	add(made, ramp, brightness, glow);
	return **made;
}

LookParticles2D &LookPresets2D::particles(int picture, int count, double life_sec, double size, double end_size, const Ramp &ramp, double brightness, double glow) {
	Ref<LookParticles2D> made;
	made.instantiate();
	made->picture = picture;
	made->count = count;
	made->life_sec = life_sec;
	made->size = size;
	made->end_size = end_size;
	add(made, ramp, brightness, glow);
	return **made;
}

LookParticles2D &LookPresets2D::thrown(int picture, int count, double life_sec, double size, double end_size, const Ramp &ramp, double speed, double drag, double brightness, double glow) {
	LookParticles2D &made = particles(picture, count, life_sec, size, end_size, ramp, brightness, glow);
	made.speed = speed;
	made.drag = drag;
	made.fade_in = 0.0;
	return made;
}

LookSatellites2D &LookPresets2D::satellites(int picture, int count, double size, double radius, double orbit_degrees, const Ramp &ramp, double brightness, double glow) {
	Ref<LookSatellites2D> made;
	made.instantiate();
	made->picture = picture;
	made->count = count;
	made->size = size;
	made->radius = radius;
	made->orbit_degrees = orbit_degrees;
	add(made, ramp, brightness, glow);
	return **made;
}

LookBurst2D &LookPresets2D::burst(int64_t triggers, double flash_sec, double flash_from, double flash_to) {
	Ref<LookBurst2D> made;
	made.instantiate();
	made->triggers = triggers;
	made->flash_sec = flash_sec;
	made->flash_from = flash_from;
	made->flash_to = flash_to;
	bursts.push_back(made);
	open_burst = *made;
	return **made;
}

// ---- The presets ---------------------------------------------------------------------

void LookPresets2D::fire(int preset) {
	const Color hot(1.0f, 0.93f, 0.62f);
	const Color orange(1.0f, 0.5f, 0.08f);
	const Color red(0.78f, 0.08f, 0.02f);
	const Color dark(0.2f, 0.05f, 0.03f, 0.0f);

	if (preset == P::PRESET_FLAME) {
		// Made for streams (a flamethrower): each bullet is a puff that grows
		// and burns out on its way.
		LookParticles2D &puff = particles(L::PICTURE_FLAME, 14, 0.31, 0.5, 1.05, { { 0, Color(1, 0.88f, 0.45f, 0.8f) }, { 0.35f, Color(1, 0.42f, 0.06f, 0.65f) }, { 1, Color(0.45f, 0.05f, 0.02f, 0) } }, 1.5, 0.75);
		puff.size_random = 0.4;
		puff.area = 0.25;
		puff.speed = 1.2;
		puff.pull = Vector2(0, -1.6f);
		puff.follow = 0.45;
		puff.spin_degrees = 160;
		LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 4, 0.7, 0.5, 1.3, { { 0, Color(0.3f, 0.2f, 0.17f, 0.0f) }, { 0.4f, Color(0.22f, 0.17f, 0.16f, 0.3f) }, { 1, Color(0.1f, 0.1f, 0.1f, 0) } }, 1.0, 0.0);
		smoke.pull = Vector2(0, -2.5f);
		LookParticles2D &embers = particles(L::PICTURE_TWINKLE, 5, 0.55, 0.16, 0.05, { { 0, Color(1, 0.85f, 0.4f) }, { 1, Color(1, 0.25f, 0.05f, 0) } }, 1.8, 1.0);
		embers.speed = 2.2;
		embers.pull = Vector2(0, -1.5f);
		burst(ON_HIT);
		LookParticles2D &splash = particles(L::PICTURE_FLAME, 7, 0.35, 0.55, 0.2, { { 0, Color(1, 0.8f, 0.35f, 0.9f) }, { 1, Color(0.7f, 0.08f, 0.02f, 0) } }, 1.5);
		splash.speed = 4.0;
		splash.drag = 5.0;
		return;
	}

	const bool big = preset == P::PRESET_METEOR;
	const bool lava = preset == P::PRESET_MAGMA;
	if (big || lava) {
		LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 10, 1.1, 0.7, 1.7, { { 0, Color(0.45f, 0.2f, 0.12f, 0.0f) }, { 0.15f, Color(0.35f, 0.22f, 0.18f, 0.6f) }, { 1, Color(0.09f, 0.08f, 0.09f, 0) } }, 1.0, 0.0);
		smoke.spin_degrees = 40;
		smoke.speed = 0.6;
		smoke.pull = Vector2(0, -0.8f);
	}
	LookTail2D &flames = tail(big ? 4.2 : 2.4, big ? 1.25 : 0.85, { { 0, Color(1, 0.55f, 0.12f, 0.95f) }, { 0.5f, Color(1, 0.26f, 0.05f, 0.6f) }, { 1, Color(0.7f, 0.05f, 0.02f, 0) } }, 1.4);
	flames.fraying = 1.1;
	flames.flow_speed = 1.75;
	flames.pieces = big ? 12 : 8;
	if (lava) {
		LookParticles2D &drops = particles(L::PICTURE_DROP, 7, 0.6, 0.34, 0.12, { { 0, hot }, { 0.4f, orange }, { 1, Color(0.35f, 0.03f, 0.01f, 0.2f) } }, 1.3, 0.35);
		drops.pull = Vector2(0, 7.0f);
		drops.speed = 1.6;
	}
	LookParticles2D &licks = particles(L::PICTURE_FLAME, big ? 20 : 14, 0.34, 0.6, 0.12, { { 0, Color(1, 0.78f, 0.28f, 0.9f) }, { 0.5f, Color(1, 0.3f, 0.05f, 0.6f) }, { 1, dark } }, 1.35);
	licks.area = 0.22;
	licks.pull = Vector2(0, -1.2f);
	licks.spin_degrees = 115;
	LookParticles2D &embers = particles(L::PICTURE_TWINKLE, big ? 14 : 7, 0.6, 0.17, 0.04, { { 0, Color(1, 0.9f, 0.5f) }, { 1, Color(1, 0.2f, 0.04f, 0) } }, 1.9, 1.0);
	embers.area = 0.35;
	embers.speed = 1.6;
	embers.pull = Vector2(0, -0.8f);
	if (big) {
		satellites(L::PICTURE_SHARD, 6, 0.3, 0.95, 300, { { 0, hot }, { 0.6f, Color(0.5f, 0.16f, 0.08f) }, { 1, Color(0.2f, 0.08f, 0.07f) } }, 1.1, 0.2).radius_random = 0.3;
	}
	body(L::PICTURE_FIRE, big ? 1.9 : 1.5, { { 0, hot }, { 0.5f, orange }, { 1, red } }, 1.5, 0.75).animation_speed = 0.625;
	if (lava) {
		body(L::PICTURE_DROP, 1.05, { { 0, hot }, { 0.45f, orange }, { 1, Color(0.3f, 0.04f, 0.02f) } }, 1.2, 0.1).animation_speed = 0.3;
	}

	LookBurst2D &hit = burst(ON_HIT, 0.16, 0.7, big ? 2.4 : 1.7);
	hit.scale = big ? 1.7 : 1.0;
	LookParticles2D &puffs = particles(L::PICTURE_SMOKE, big ? 10 : 5, 0.75, 0.6, 1.4, { { 0, Color(0.5f, 0.2f, 0.1f, 0.6f) }, { 0.3f, Color(0.25f, 0.18f, 0.16f, 0.5f) }, { 1, Color(0.1f, 0.1f, 0.1f, 0) } }, 1.0, 0.0);
	puffs.speed = 2.4;
	puffs.drag = 3.0;
	puffs.pull = Vector2(0, -1.0f);
	LookParticles2D &blast = particles(L::PICTURE_FLAME, 14, 0.36, 0.7, 0.15, { { 0, Color(1, 0.85f, 0.4f, 0.95f) }, { 0.5f, Color(1, 0.35f, 0.05f, 0.7f) }, { 1, dark } }, 1.5);
	blast.speed = 7.0;
	blast.drag = 5.0;
	blast.spin_degrees = 180;
	LookParticles2D &sparks = particles(L::PICTURE_SPARK, 10, 0.4, 0.42, 0.1, { { 0, Color(1, 0.95f, 0.7f) }, { 1, Color(1, 0.3f, 0.05f, 0) } }, 1.8, 1.0);
	sparks.stretch = 1.6;
	sparks.facing = L::FACING_OUTWARD;
	sparks.speed = 12.0;
	sparks.drag = 4.0;
	sparks.fade_in = 0.0;
	body(L::PICTURE_GLOW, 2.0, { { 0, Color(1, 1, 0.9f) }, { 0.5f, Color(1, 0.6f, 0.15f, 0.8f) }, { 1, Color(1, 0.2f, 0.03f, 0.5f) } }, 1.6, 1.0);
}

void LookPresets2D::frost(int preset) {
	const Color white(1, 1, 1);
	const Color pale(0.72f, 0.93f, 1.0f);
	const Color blue(0.2f, 0.55f, 1.0f);
	const Color deep(0.06f, 0.2f, 0.75f);
	const Color none(0.1f, 0.35f, 1.0f, 0.0f);

	if (preset == P::PRESET_FROST_BREATH) {
		LookParticles2D &mist = particles(L::PICTURE_SMOKE, 9, 0.45, 0.45, 1.15, { { 0, Color(0.92f, 0.98f, 1, 0.0f) }, { 0.15f, Color(0.75f, 0.93f, 1, 0.5f) }, { 1, Color(0.25f, 0.55f, 1, 0) } }, 1.1, 0.45);
		mist.follow = 0.45;
		mist.speed = 1.0;
		mist.spin_degrees = 60;
		LookParticles2D &flakes = particles(L::PICTURE_SNOWFLAKE, 4, 0.6, 0.34, 0.16, { { 0, white }, { 1, Color(0.6f, 0.85f, 1, 0) } }, 1.3, 0.8);
		flakes.follow = 0.3;
		flakes.speed = 1.4;
		flakes.spin_degrees = 180;
		LookParticles2D &chips = particles(L::PICTURE_SHARD, 3, 0.4, 0.3, 0.12, { { 0, white }, { 1, Color(0.4f, 0.75f, 1, 0) } }, 1.2, 0.5);
		chips.follow = 0.6;
		chips.facing = L::FACING_FLIGHT;
	} else if (preset == P::PRESET_SNOWFLAKE) {
		LookParticles2D &dust = particles(L::PICTURE_TWINKLE, 9, 0.7, 0.2, 0.05, { { 0, white }, { 1, none } }, 1.4, 1.0);
		dust.area = 0.5;
		dust.speed = 0.4;
		body(L::PICTURE_GLOW, 1.5, { { 0, Color(0.55f, 0.85f, 1, 0.45f) }, { 1, Color(0.15f, 0.45f, 1, 0.3f) } }, 1.0, 1.0);
		body(L::PICTURE_SNOWFLAKE, 1.35, { { 0, white }, { 1, pale } }, 1.4, 0.4).spin_degrees = 90;
	} else {
		const bool orb = preset == P::PRESET_FROST_ORB;
		LookTail2D &trail = tail(orb ? 1.8 : 2.3, orb ? 0.9 : 0.55, { { 0, Color(0.7f, 0.95f, 1, 0.75f) }, { 1, none } }, 1.15, 0.9);
		trail.fraying = 0.5;
		trail.flow_speed = 0.625;
		LookParticles2D &mist = particles(L::PICTURE_SMOKE, 6, 0.7, 0.45, 1.1, { { 0, Color(0.7f, 0.9f, 1, 0.0f) }, { 0.2f, Color(0.6f, 0.85f, 1, 0.32f) }, { 1, none } }, 1.0, 0.5);
		mist.speed = 0.4;
		mist.spin_degrees = 45;
		LookParticles2D &chips = particles(L::PICTURE_SHARD, orb ? 5 : 8, 0.55, 0.26, 0.08, { { 0, white }, { 0.5f, pale }, { 1, none } }, 1.2, 0.35);
		chips.area = 0.3;
		chips.speed = 1.3;
		chips.pull = Vector2(0, 1.5f);
		chips.spin_degrees = 260;
		LookParticles2D &glitter = particles(L::PICTURE_TWINKLE, 6, 0.6, 0.22, 0.05, { { 0, white }, { 1, none } }, 1.6, 1.0);
		glitter.area = 0.4;
		glitter.speed = 0.5;
		body(L::PICTURE_GLOW, orb ? 1.9 : 1.6, { { 0, Color(0.45f, 0.8f, 1, 0.35f) }, { 1, Color(0.1f, 0.4f, 1, 0.25f) } }, 1.0, 1.0);
		if (orb) {
			body(L::PICTURE_ORB, 1.0, { { 0, white }, { 0.5f, Color(0.5f, 0.85f, 1) }, { 1, blue } }, 1.1, 0.15);
			body(L::PICTURE_SNOWFLAKE, 0.72, { { 0, white }, { 1, white } }, 1.4, 0.3).spin_degrees = 60;
			satellites(L::PICTURE_CRYSTAL, 6, 0.42, 1.05, 150, { { 0, white }, { 0.5f, pale }, { 1, blue } }, 1.1, 0.2).breathing = 0.12;
		} else {
			body(L::PICTURE_CRYSTAL, 1.2, { { 0, white }, { 0.5f, Color(0.55f, 0.88f, 1) }, { 1, deep } }, 1.15, 0.15);
			satellites(L::PICTURE_SHARD, 5, 0.36, 0.78, 240, { { 0, white }, { 1, Color(0.4f, 0.78f, 1) } }, 1.15, 0.2).radius_random = 0.15;
		}
	}

	burst(ON_HIT, 0.2, 0.5, 1.7);
	LookParticles2D &fog = particles(L::PICTURE_SMOKE, 6, 0.7, 0.5, 1.3, { { 0, Color(0.8f, 0.95f, 1, 0.5f) }, { 1, none } }, 1.0, 0.5);
	fog.speed = 2.2;
	fog.drag = 3.5;
	LookParticles2D &shards = particles(L::PICTURE_SHARD, preset == P::PRESET_SNOWFLAKE ? 6 : 14, 0.55, 0.42, 0.12, { { 0, white }, { 0.5f, pale }, { 1, Color(0.2f, 0.55f, 1, 0) } }, 1.25, 0.25);
	shards.speed = 7.5;
	shards.drag = 3.0;
	shards.pull = Vector2(0, 6.0f);
	shards.spin_degrees = 420;
	shards.stretch = 1.3;
	shards.fade_in = 0.0;
	LookParticles2D &flakes = particles(L::PICTURE_SNOWFLAKE, 5, 0.8, 0.34, 0.1, { { 0, white }, { 1, Color(0.6f, 0.85f, 1, 0) } }, 1.3, 0.8);
	flakes.speed = 3.0;
	flakes.drag = 2.5;
	flakes.spin_degrees = 200;
	body(L::PICTURE_RING, 2.0, { { 0, Color(0.85f, 0.97f, 1, 0.8f) }, { 1, Color(0.3f, 0.7f, 1, 0.5f) } }, 1.2, 1.0);
}

void LookPresets2D::poison(int preset) {
	const Color sick(0.8f, 1.0f, 0.35f);
	const Color green(0.35f, 0.85f, 0.12f);
	const Color moss(0.07f, 0.3f, 0.05f);
	const Color none(0.08f, 0.35f, 0.05f, 0.0f);

	if (preset == P::PRESET_POISON_CLOUD) {
		LookParticles2D &cloud = particles(L::PICTURE_SMOKE, 12, 0.6, 0.45, 1.2, { { 0, Color(0.7f, 0.95f, 0.3f, 0.0f) }, { 0.15f, Color(0.5f, 0.85f, 0.2f, 0.55f) }, { 1, none } }, 1.0, 0.15);
		cloud.follow = 0.4;
		cloud.speed = 0.7;
		cloud.spin_degrees = 50;
		cloud.size_random = 0.4;
		LookParticles2D &bubbles = particles(L::PICTURE_BUBBLE, 5, 0.7, 0.14, 0.3, { { 0, sick }, { 1, Color(0.4f, 0.9f, 0.2f, 0) } }, 1.2, 0.3);
		bubbles.follow = 0.3;
		bubbles.pull = Vector2(0, -1.8f);
		bubbles.area = 0.45;
	} else {
		const bool acid = preset == P::PRESET_ACID;
		const Color core = acid ? Color(1, 1, 0.55f) : Color(0.9f, 1, 0.55f);
		const Color middle = acid ? Color(0.78f, 0.95f, 0.08f) : green;
		const Color rim = acid ? Color(0.3f, 0.42f, 0.02f) : moss;
		LookTail2D &slime = tail(1.7, 0.7, { { 0, Color(middle, 0.85f) }, { 1, Color(rim, 0.0f) } }, 1.0, 0.2);
		slime.fraying = 1.0;
		slime.flow_speed = 0.625;
		LookParticles2D &fumes = particles(L::PICTURE_SMOKE, 6, 0.75, 0.35, 0.95, { { 0, Color(middle, 0.0f) }, { 0.2f, Color(middle, 0.35f) }, { 1, Color(rim, 0.0f) } }, 1.0, 0.2);
		fumes.pull = Vector2(0, -1.2f);
		fumes.speed = 0.4;
		LookParticles2D &drips = particles(L::PICTURE_DROP, acid ? 8 : 5, 0.55, 0.3, 0.1, { { 0, core }, { 0.5f, middle }, { 1, Color(rim, 0.1f) } }, 1.1, 0.1);
		drips.pull = Vector2(0, 8.0f);
		drips.speed = 1.2;
		LookParticles2D &bubbles = particles(L::PICTURE_BUBBLE, 5, 0.7, 0.12, 0.3, { { 0, core }, { 1, Color(middle, 0.0f) } }, 1.2, 0.3);
		bubbles.pull = Vector2(0, -2.0f);
		bubbles.area = 0.35;
		body(L::PICTURE_DROP, 1.3, { { 0, core }, { 0.5f, middle }, { 1, rim } }, 1.05, 0.1).animation_speed = 0.375;
		satellites(L::PICTURE_BUBBLE, 4, 0.24, 0.72, 100, { { 0, core }, { 1, middle } }, 1.2, 0.3).breathing = 0.25;
	}

	burst(ON_HIT, 0.18, 0.6, 1.4);
	LookParticles2D &gas = particles(L::PICTURE_SMOKE, 7, 0.9, 0.5, 1.5, { { 0, Color(0.6f, 0.9f, 0.25f, 0.6f) }, { 1, none } }, 1.0, 0.15);
	gas.speed = 2.0;
	gas.drag = 3.0;
	gas.spin_degrees = 40;
	LookParticles2D &splash = particles(L::PICTURE_DROP, 11, 0.5, 0.34, 0.08, { { 0, sick }, { 0.5f, green }, { 1, Color(moss, 0.2f) } }, 1.1, 0.1);
	splash.speed = 6.0;
	splash.drag = 1.5;
	splash.pull = Vector2(0, 14.0f);
	splash.fade_in = 0.0;
	LookParticles2D &pops = particles(L::PICTURE_BUBBLE, 6, 0.8, 0.12, 0.4, { { 0, sick }, { 1, Color(green, 0.0f) } }, 1.2, 0.3);
	pops.speed = 2.0;
	pops.drag = 2.0;
	pops.pull = Vector2(0, -2.0f);
}

void LookPresets2D::lightning(int preset) {
	const Color white(1, 1, 1);
	const Color sky(0.5f, 0.82f, 1.0f);
	const Color blue(0.16f, 0.35f, 1.0f);
	const Color none(0.1f, 0.2f, 1.0f, 0.0f);

	const bool spear = preset == P::PRESET_THUNDER_SPEAR;
	const bool spark = preset == P::PRESET_SPARK;
	// Arcs that jump about behind the bullet.
	for (int k = 0; k < (spear ? 3 : 2); ++k) {
		LookTail2D &arc = tail(spear ? 4.2 : 2.4, spark ? 0.1 : 0.16, { { 0, Color(0.9f, 0.97f, 1) }, { 0.5f, Color(sky, 0.9f) }, { 1, none } }, 1.8, 1.0);
		arc.fraying = 0.0;
		arc.jaggedness = spear ? 0.4 : 0.3;
		arc.pieces = spear ? 14 : 9;
	}
	LookTail2D &haze = tail(spear ? 3.2 : 1.9, spark ? 0.45 : 0.8, { { 0, Color(0.35f, 0.6f, 1, 0.5f) }, { 1, none } }, 1.1, 1.0);
	haze.fraying = 1.2;
	haze.flow_speed = 3.0;
	LookParticles2D &sparks = particles(L::PICTURE_SPARK, spark ? 5 : 9, 0.3, 0.36, 0.08, { { 0, white }, { 0.5f, sky }, { 1, none } }, 1.8, 1.0);
	sparks.facing = L::FACING_OUTWARD;
	sparks.speed = 3.2;
	sparks.stretch = 1.5;
	if (spear) {
		body(L::PICTURE_GLOW, 1.7, { { 0, Color(sky, 0.4f) }, { 1, Color(blue, 0.35f) } }, 1.0, 1.0).stretch = 1.5;
		body(L::PICTURE_BOLT, 1.9, { { 0, white }, { 0.5f, Color(0.7f, 0.92f, 1) }, { 1, blue } }, 1.6, 0.8);
	} else {
		body(L::PICTURE_ELECTRIC, spark ? 1.2 : 1.7, { { 0, white }, { 0.5f, sky }, { 1, blue } }, 1.6, 0.95);
	}
	if (!spark) {
		LookSatellites2D &motes = satellites(L::PICTURE_ELECTRIC, spear ? 3 : 4, 0.4, 0.95, 420, { { 0, white }, { 0.5f, sky }, { 1, blue } }, 1.4, 1.0);
		motes.radius_random = 0.25;
		motes.breathing = 0.2;
		motes.breathing_speed = 3.0;
	}

	burst(ON_HIT | ON_BOUNCE, 0.12, 0.8, 1.5);
	LookParticles2D &shower = particles(L::PICTURE_SPARK, spark ? 7 : 16, 0.32, 0.55, 0.1, { { 0, white }, { 0.5f, sky }, { 1, none } }, 1.9, 1.0);
	shower.facing = L::FACING_OUTWARD;
	shower.speed = 13.0;
	shower.drag = 6.0;
	shower.stretch = 1.8;
	shower.fade_in = 0.0;
	LookParticles2D &motes = particles(L::PICTURE_TWINKLE, 8, 0.6, 0.22, 0.04, { { 0, white }, { 1, none } }, 1.7, 1.0);
	motes.speed = 4.0;
	motes.drag = 3.0;
	body(L::PICTURE_ELECTRIC, 2.2, { { 0, white }, { 0.5f, sky }, { 1, blue } }, 1.8, 1.0);
	body(L::PICTURE_RING, 1.7, { { 0, Color(0.8f, 0.95f, 1, 0.7f) }, { 1, Color(blue, 0.4f) } }, 1.4, 1.0);
}

void LookPresets2D::magic(int preset) {
	const Color white(1, 1, 1);
	switch (preset) {
		case P::PRESET_ARCANE_ORB: {
			const Color pink(0.85f, 0.5f, 1.0f);
			const Color violet(0.4f, 0.12f, 1.0f);
			tail(2.4, 0.7, { { 0, Color(pink, 0.7f) }, { 1, Color(violet, 0.0f) } }, 1.3, 0.9).flow_speed = 0.75;
			LookParticles2D &runes = particles(L::PICTURE_TWINKLE, 10, 0.7, 0.26, 0.05, { { 0, white }, { 0.5f, pink }, { 1, Color(violet, 0.0f) } }, 1.6, 1.0);
			runes.area = 0.45;
			runes.swirl_degrees = 240;
			runes.hue_random_degrees = 50;
			body(L::PICTURE_SWIRL, 1.55, { { 0, white }, { 0.5f, pink }, { 1, violet } }, 1.4, 0.85).animation_speed = 0.25;
			satellites(L::PICTURE_TWINKLE, 3, 0.4, 0.9, 260, { { 0, white }, { 1, pink } }, 1.7, 1.0).tilt_degrees = 62;
			satellites(L::PICTURE_TWINKLE, 3, 0.3, 1.1, -190, { { 0, white }, { 1, violet } }, 1.7, 1.0);
			break;
		}
		case P::PRESET_MAGIC_MISSILE: {
			const Color rose(1.0f, 0.45f, 0.85f);
			const Color violet(0.55f, 0.2f, 1.0f);
			for (int k = 0; k < 2; ++k) {
				LookTail2D &strand = tail(3.6, 0.24, { { 0, white }, { 0.3f, k == 0 ? rose : Color(0.5f, 0.75f, 1) }, { 1, Color(violet, 0.0f) } }, 1.5, 1.0);
				strand.fraying = 0.0;
				strand.wave = 0.42;
				strand.wave_count = 1.5;
				strand.wave_speed = 2.0;
				strand.wave_phase_degrees = k * 180.0;
				strand.pieces = 18;
			}
			LookParticles2D &glitter = particles(L::PICTURE_TWINKLE, 9, 0.6, 0.22, 0.04, { { 0, white }, { 1, Color(rose, 0.0f) } }, 1.6, 1.0);
			glitter.hue_random_degrees = 60;
			glitter.speed = 0.7;
			body(L::PICTURE_GLOW, 1.3, { { 0, white }, { 0.5f, rose }, { 1, Color(violet, 0.8f) } }, 1.5, 0.9);
			break;
		}
		case P::PRESET_SHADOW: {
			LookTail2D &dark = tail(2.8, 0.95, { { 0, Color(0.16f, 0.03f, 0.28f, 0.95f) }, { 0.6f, Color(0.1f, 0.02f, 0.2f, 0.6f) }, { 1, Color(0.03f, 0, 0.08f, 0) } }, 1.0, 0.0);
			dark.fraying = 1.2;
			dark.flow_speed = 0.875;
			LookTail2D &edge = tail(2.2, 1.1, { { 0, Color(0.75f, 0.2f, 1, 0.4f) }, { 1, Color(0.4f, 0, 0.9f, 0) } }, 1.2, 1.0);
			edge.fraying = 1.6;
			LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 9, 0.65, 0.55, 1.0, { { 0, Color(0.2f, 0.05f, 0.3f, 0.0f) }, { 0.2f, Color(0.12f, 0.03f, 0.2f, 0.7f) }, { 1, Color(0.02f, 0, 0.05f, 0) } }, 1.0, 0.0);
			smoke.speed = 0.7;
			LookParticles2D &embers = particles(L::PICTURE_TWINKLE, 6, 0.6, 0.18, 0.04, { { 0, Color(0.95f, 0.6f, 1) }, { 1, Color(0.6f, 0.1f, 1, 0) } }, 1.6, 1.0);
			embers.area = 0.5;
			embers.speed = 0.8;
			body(L::PICTURE_DARK, 1.45, { { 0, Color(0.9f, 0.5f, 1) }, { 0.5f, Color(0.45f, 0.08f, 0.8f) }, { 1, Color(0.04f, 0, 0.08f) } }, 1.3, 0.1);
			break;
		}
		case P::PRESET_VOID: {
			// Everything is pulled in: particles start outside and swirl to it.
			LookParticles2D &in = particles(L::PICTURE_TWINKLE, 16, 0.7, 0.06, 0.24, { { 0, Color(0.3f, 0.5f, 1, 0.0f) }, { 0.3f, Color(0.5f, 0.7f, 1) }, { 1, Color(1, 1, 1, 0.9f) } }, 1.6, 1.0);
			in.follow = 1.0;
			in.area = 1.5;
			in.swirl_degrees = 420;
			LookSatellites2D &disc = satellites(L::PICTURE_SOFT, 18, 0.4, 0.95, 340, { { 0, Color(1, 0.75f, 0.45f, 0.6f) }, { 1, Color(1, 0.35f, 0.2f, 0.3f) } }, 1.4, 1.0);
			disc.tilt_degrees = 68;
			disc.radius_random = 0.22;
			disc.stretch = 1.8;
			body(L::PICTURE_DARK, 1.5, { { 0, Color(0.75f, 0.85f, 1) }, { 0.5f, Color(0.25f, 0.3f, 0.95f) }, { 1, Color(0, 0, 0.02f) } }, 1.4, 0.0);
			break;
		}
		case P::PRESET_HOLY_STAR: {
			const Color gold(1.0f, 0.8f, 0.3f);
			tail(2.6, 0.45, { { 0, Color(1, 0.88f, 0.5f, 0.8f) }, { 1, Color(1, 0.5f, 0.05f, 0) } }, 1.4, 1.0).fraying = 0.2;
			LookParticles2D &glitter = particles(L::PICTURE_TWINKLE, 11, 0.7, 0.28, 0.05, { { 0, white }, { 0.5f, gold }, { 1, Color(1, 0.55f, 0.1f, 0) } }, 1.6, 1.0);
			glitter.area = 0.4;
			glitter.pull = Vector2(0, 0.8f);
			body(L::PICTURE_GLOW, 1.9, { { 0, Color(1, 0.85f, 0.5f, 0.4f) }, { 1, Color(1, 0.6f, 0.15f, 0.3f) } }, 1.0, 1.0).pulse = 0.12;
			body(L::PICTURE_STAR, 1.7, { { 0, white }, { 0.5f, Color(1, 0.92f, 0.6f) }, { 1, Color(1, 0.62f, 0.12f) } }, 1.5, 1.0).spin_degrees = 45;
			satellites(L::PICTURE_TWINKLE, 4, 0.36, 0.95, 120, { { 0, white }, { 1, gold } }, 1.6, 1.0);
			break;
		}
		case P::PRESET_SPIRIT: {
			const Color cyan(0.55f, 1.0f, 0.95f);
			LookTail2D &sheet = tail(3.2, 0.95, { { 0, Color(cyan, 0.6f) }, { 1, Color(0.1f, 0.5f, 0.8f, 0) } }, 1.1, 0.75);
			sheet.fraying = 0.9;
			sheet.wave = 0.22;
			sheet.wave_count = 1.0;
			sheet.wave_speed = 1.0;
			sheet.pieces = 14;
			LookParticles2D &wisps = particles(L::PICTURE_SOFT, 8, 0.9, 0.3, 0.05, { { 0, Color(0.9f, 1, 1, 0.8f) }, { 1, Color(0.2f, 0.7f, 0.9f, 0) } }, 1.3, 1.0);
			wisps.area = 0.35;
			wisps.pull = Vector2(0, -1.0f);
			body(L::PICTURE_GLOW, 1.45, { { 0, white }, { 0.5f, cyan }, { 1, Color(0.15f, 0.55f, 0.9f, 0.8f) } }, 1.25, 0.8).pulse = 0.1;
			break;
		}
		case P::PRESET_NATURE: {
			const Color leaf(0.45f, 0.95f, 0.35f);
			tail(2.0, 0.5, { { 0, Color(0.7f, 1, 0.5f, 0.6f) }, { 1, Color(0.1f, 0.6f, 0.2f, 0) } }, 1.1, 0.8).fraying = 0.4;
			LookParticles2D &leaves = particles(L::PICTURE_LEAF, 7, 0.9, 0.34, 0.2, { { 0, Color(0.85f, 1, 0.5f) }, { 0.7f, leaf }, { 1, Color(0.2f, 0.5f, 0.15f, 0) } }, 1.0, 0.0);
			leaves.area = 0.35;
			leaves.speed = 0.9;
			leaves.pull = Vector2(0, 1.0f);
			leaves.spin_degrees = 220;
			LookParticles2D &pollen = particles(L::PICTURE_TWINKLE, 6, 0.8, 0.16, 0.04, { { 0, Color(1, 1, 0.7f) }, { 1, Color(0.5f, 1, 0.3f, 0) } }, 1.5, 1.0);
			pollen.area = 0.5;
			body(L::PICTURE_GLOW, 1.2, { { 0, Color(1, 1, 0.85f) }, { 0.5f, leaf }, { 1, Color(0.1f, 0.5f, 0.2f, 0.8f) } }, 1.2, 0.6);
			satellites(L::PICTURE_LEAF, 5, 0.46, 0.85, 200, { { 0, Color(0.8f, 1, 0.45f) }, { 1, Color(0.25f, 0.7f, 0.2f) } }, 1.05, 0.0).tilt_degrees = 25;
			break;
		}
		default: { // Blood
			const Color fresh(1.0f, 0.25f, 0.2f);
			const Color deep(0.4f, 0.01f, 0.03f);
			LookTail2D &streak = tail(1.9, 0.6, { { 0, Color(0.8f, 0.05f, 0.06f, 0.9f) }, { 1, Color(deep, 0.0f) } }, 1.0, 0.05);
			streak.fraying = 0.9;
			LookParticles2D &drops = particles(L::PICTURE_DROP, 9, 0.5, 0.3, 0.1, { { 0, fresh }, { 0.5f, Color(0.7f, 0.03f, 0.05f) }, { 1, Color(deep, 0.2f) } }, 1.0, 0.0);
			drops.pull = Vector2(0, 7.0f);
			drops.speed = 1.3;
			body(L::PICTURE_DROP, 1.25, { { 0, Color(1, 0.6f, 0.55f) }, { 0.45f, Color(0.85f, 0.06f, 0.08f) }, { 1, deep } }, 1.0, 0.05).animation_speed = 0.375;
			burst(ON_HIT, 0.15);
			LookParticles2D &splash = particles(L::PICTURE_DROP, 16, 0.55, 0.36, 0.08, { { 0, fresh }, { 0.5f, Color(0.7f, 0.03f, 0.05f) }, { 1, Color(deep, 0.2f) } }, 1.0, 0.0);
			splash.speed = 7.0;
			splash.drag = 1.5;
			splash.pull = Vector2(0, 15.0f);
			splash.fade_in = 0.0;
			return;
		}
	}
	// One burst in the look's own colors: what circled and trailed, thrown out.
	const Ref<LookLayer2D> lead = layers[0];
	const Color tone = lead->get_gradient()->sample(0.25f);
	burst(ON_HIT, 0.18, 0.5, 1.6);
	LookParticles2D &stars = particles(preset == P::PRESET_NATURE ? L::PICTURE_LEAF : L::PICTURE_TWINKLE, 13, 0.6, 0.4, 0.06, { { 0, Color(1, 1, 1) }, { 0.4f, Color(tone, 1.0f) }, { 1, Color(tone, 0.0f) } }, 1.5, preset == P::PRESET_NATURE ? 0.0 : 1.0);
	stars.speed = 6.0;
	stars.drag = 4.0;
	stars.spin_degrees = 180;
	LookParticles2D &streaks = particles(L::PICTURE_SPARK, 8, 0.35, 0.45, 0.1, { { 0, Color(1, 1, 1) }, { 1, Color(tone, 0.0f) } }, 1.6, 1.0);
	streaks.facing = L::FACING_OUTWARD;
	streaks.speed = 10.0;
	streaks.drag = 5.0;
	streaks.fade_in = 0.0;
	body(preset == P::PRESET_VOID || preset == P::PRESET_SHADOW ? L::PICTURE_DARK : L::PICTURE_GLOW, 1.8, { { 0, Color(1, 1, 1) }, { 0.5f, Color(tone, 0.9f) }, { 1, Color(tone, 0.4f) } }, 1.4, 0.7);
	body(L::PICTURE_RING, 1.8, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(tone, 0.5f) } }, 1.3, 1.0);
}

void LookPresets2D::water(int preset) {
	const Color foam(0.92f, 0.99f, 1.0f);
	const Color sea(0.28f, 0.68f, 1.0f);
	const Color deep(0.04f, 0.2f, 0.75f);
	const bool bubble = preset == P::PRESET_BUBBLE;
	if (bubble) {
		LookParticles2D &small = particles(L::PICTURE_BUBBLE, 7, 0.9, 0.16, 0.3, { { 0, foam }, { 1, Color(sea, 0.0f) } }, 1.1, 0.3);
		small.pull = Vector2(0, -1.6f);
		small.area = 0.4;
		small.hue_random_degrees = 90;
		body(L::PICTURE_GLOW, 1.4, { { 0, Color(sea, 0.12f) }, { 1, Color(sea, 0.12f) } }, 1.0, 1.0);
		LookBody2D &skin = body(L::PICTURE_BUBBLE, 1.3, { { 0, foam }, { 1, Color(0.6f, 0.85f, 1) } }, 1.2, 0.3);
		skin.pulse = 0.05;
	} else {
		LookTail2D &stream = tail(1.9, 0.7, { { 0, Color(0.45f, 0.8f, 1, 0.85f) }, { 1, Color(deep, 0.0f) } }, 1.05, 0.3);
		stream.fraying = 0.9;
		stream.flow_speed = 1.125;
		LookParticles2D &drops = particles(L::PICTURE_DROP, 10, 0.5, 0.26, 0.08, { { 0, foam }, { 0.5f, sea }, { 1, Color(deep, 0.1f) } }, 1.05, 0.15);
		drops.pull = Vector2(0, 6.0f);
		drops.speed = 1.6;
		LookParticles2D &spray = particles(L::PICTURE_SMOKE, 6, 0.5, 0.3, 0.8, { { 0, Color(foam, 0.0f) }, { 0.2f, Color(0.7f, 0.9f, 1, 0.35f) }, { 1, Color(sea, 0.0f) } }, 1.0, 0.4);
		spray.speed = 0.6;
		body(L::PICTURE_DROP, 1.3, { { 0, foam }, { 0.5f, sea }, { 1, deep } }, 1.05, 0.15);
	}
	burst(bubble ? ON_HIT | ON_END : ON_HIT, 0.18, 0.7, 1.4);
	LookParticles2D &splash = particles(L::PICTURE_DROP, bubble ? 8 : 16, 0.5, bubble ? 0.18 : 0.32, 0.06, { { 0, foam }, { 0.5f, sea }, { 1, Color(deep, 0.1f) } }, 1.1, 0.2);
	splash.speed = 6.5;
	splash.drag = 1.5;
	splash.pull = Vector2(0, 15.0f);
	splash.fade_in = 0.0;
	body(L::PICTURE_RING, 1.5, { { 0, Color(foam, 0.8f) }, { 1, Color(sea, 0.5f) } }, 1.1, 0.6);
}

void LookPresets2D::haze(int preset) {
	const bool dust = preset == P::PRESET_DUST;
	const Color light = dust ? Color(0.86f, 0.74f, 0.55f) : Color(0.82f, 0.82f, 0.86f);
	const Color dark = dust ? Color(0.45f, 0.35f, 0.24f) : Color(0.32f, 0.32f, 0.36f);
	LookParticles2D &puffs = particles(L::PICTURE_SMOKE, 16, 0.9, 0.5, 1.25, { { 0, Color(light, 0.0f) }, { 0.12f, Color(light, 0.65f) }, { 0.5f, Color(dark, 0.4f) }, { 1, Color(dark, 0.0f) } }, 1.0, 0.0);
	puffs.size_random = 0.4;
	puffs.area = 0.2;
	puffs.speed = 0.5;
	puffs.pull = dust ? Vector2() : Vector2(0, -0.8f);
	puffs.spin_degrees = 35;
	puffs.follow = 0.15;
	if (dust) {
		LookParticles2D &grit = particles(L::PICTURE_SHARD, 7, 0.6, 0.14, 0.06, { { 0, light }, { 1, Color(dark, 0.0f) } }, 1.0, 0.0);
		grit.speed = 1.6;
		grit.pull = Vector2(0, 5.0f);
		grit.spin_degrees = 300;
	}
	body(L::PICTURE_SMOKE, 1.15, { { 0, light }, { 1, dark } }, 1.0, 0.0).spin_degrees = 45;
	burst(ON_HIT | ON_END, 0.25, 0.7, 1.5);
	LookParticles2D &blow = particles(L::PICTURE_SMOKE, 12, 0.9, 0.55, 1.5, { { 0, Color(light, 0.7f) }, { 1, Color(dark, 0.0f) } }, 1.0, 0.0);
	blow.speed = 3.5;
	blow.drag = 3.0;
	blow.spin_degrees = 50;
}

void LookPresets2D::machine(int preset) {
	const Color white(1, 1, 1);
	if (preset == P::PRESET_ROCKET) {
		LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 16, 1.0, 0.35, 1.15, { { 0, Color(1, 0.75f, 0.45f, 0.7f) }, { 0.15f, Color(0.75f, 0.73f, 0.74f, 0.6f) }, { 1, Color(0.35f, 0.35f, 0.38f, 0) } }, 1.0, 0.0);
		smoke.area = 0.1;
		smoke.speed = 0.4;
		smoke.spin_degrees = 40;
		LookTail2D &jet = tail(1.6, 0.55, { { 0, Color(1, 0.95f, 0.75f) }, { 0.4f, Color(1, 0.55f, 0.12f, 0.9f) }, { 1, Color(1, 0.15f, 0.02f, 0) } }, 1.7, 1.0);
		jet.fraying = 0.8;
		jet.flow_speed = 3.0;
		LookBody2D &hull = body(L::PICTURE_BOLT, 1.25, { { 0, Color(0.95f, 0.96f, 1) }, { 0.5f, Color(0.62f, 0.66f, 0.74f) }, { 1, Color(0.85f, 0.2f, 0.12f) } }, 1.0, 0.0);
		hull.stretch = 1.15;
		LookBurst2D &muzzle = burst(ON_SPAWN, 0.12, 0.5, 1.2);
		muzzle.scale = 0.9;
		body(L::PICTURE_GLOW, 1.6, { { 0, white }, { 0.5f, Color(1, 0.7f, 0.25f, 0.8f) }, { 1, Color(1, 0.3f, 0.05f, 0.4f) } }, 1.5, 1.0);
		LookBurst2D &hit = burst(ON_HIT | ON_END, 0.18, 0.6, 1.9);
		hit.scale = 1.6;
		LookParticles2D &black = particles(L::PICTURE_SMOKE, 11, 1.0, 0.6, 1.6, { { 0, Color(0.5f, 0.3f, 0.2f, 0.8f) }, { 0.3f, Color(0.25f, 0.24f, 0.25f, 0.6f) }, { 1, Color(0.1f, 0.1f, 0.1f, 0) } }, 1.0, 0.0);
		black.speed = 3.2;
		black.drag = 3.0;
		LookParticles2D &fire_ball = particles(L::PICTURE_FLAME, 14, 0.4, 0.85, 0.2, { { 0, Color(1, 0.9f, 0.5f) }, { 0.5f, Color(1, 0.4f, 0.05f, 0.8f) }, { 1, Color(0.3f, 0.05f, 0.03f, 0) } }, 1.6);
		fire_ball.speed = 6.0;
		fire_ball.drag = 5.0;
		LookParticles2D &metal = particles(L::PICTURE_SPARK, 13, 0.5, 0.4, 0.1, { { 0, Color(1, 0.95f, 0.7f) }, { 1, Color(1, 0.35f, 0.05f, 0) } }, 1.8, 1.0);
		metal.facing = L::FACING_OUTWARD;
		metal.speed = 14.0;
		metal.drag = 4.0;
		metal.pull = Vector2(0, 8.0f);
		metal.fade_in = 0.0;
		body(L::PICTURE_GLOW, 2.3, { { 0, white }, { 0.5f, Color(1, 0.65f, 0.2f, 0.9f) }, { 1, Color(1, 0.25f, 0.03f, 0.5f) } }, 1.7, 1.0);
		body(L::PICTURE_RING, 2.4, { { 0, Color(1, 0.9f, 0.7f, 0.7f) }, { 1, Color(1, 0.5f, 0.2f, 0.4f) } }, 1.3, 1.0);
		return;
	}
	const bool plasma = preset == P::PRESET_PLASMA;
	const bool tracer = preset == P::PRESET_TRACER;
	const Color middle = plasma ? Color(0.35f, 1.0f, 0.85f) : (tracer ? Color(1.0f, 0.82f, 0.4f) : Color(1.0f, 0.35f, 0.6f));
	const Color rim = plasma ? Color(0.05f, 0.45f, 1.0f) : (tracer ? Color(1.0f, 0.4f, 0.08f) : Color(1.0f, 0.02f, 0.3f));
	LookTail2D &streak = tail(tracer ? 5.0 : 2.8, tracer ? 0.22 : 0.42, { { 0, Color(middle, 0.85f) }, { 1, Color(rim, 0.0f) } }, 1.5, 1.0);
	streak.fraying = plasma ? 0.8 : 0.0;
	streak.flow_speed = 2.0;
	if (plasma) {
		LookParticles2D &blobs = particles(L::PICTURE_SOFT, 10, 0.35, 0.45, 0.05, { { 0, Color(0.85f, 1, 1, 0.9f) }, { 1, Color(rim, 0.0f) } }, 1.4, 1.0);
		blobs.area = 0.25;
		blobs.speed = 0.8;
		body(L::PICTURE_FIRE, 1.35, { { 0, white }, { 0.5f, middle }, { 1, rim } }, 1.5, 0.9).animation_speed = 1.0;
		satellites(L::PICTURE_SOFT, 2, 0.34, 0.6, 700, { { 0, white }, { 1, middle } }, 1.5, 1.0);
	} else {
		body(L::PICTURE_BOLT, tracer ? 1.1 : 1.6, { { 0, white }, { 0.5f, middle }, { 1, rim } }, 1.5, 0.7);
	}
	burst(ON_SPAWN, 0.08, 0.6, 1.2);
	body(L::PICTURE_STAR, 1.3, { { 0, white }, { 0.5f, middle }, { 1, Color(rim, 0.5f) } }, 1.4, 1.0);
	burst(ON_HIT | ON_BOUNCE, 0.12, 0.6, 1.4);
	LookParticles2D &sparks = particles(L::PICTURE_SPARK, tracer ? 7 : 11, 0.3, 0.42, 0.08, { { 0, white }, { 0.5f, middle }, { 1, Color(rim, 0.0f) } }, 1.7, 1.0);
	sparks.facing = L::FACING_OUTWARD;
	sparks.speed = 11.0;
	sparks.drag = 6.0;
	sparks.fade_in = 0.0;
	body(L::PICTURE_GLOW, 1.5, { { 0, white }, { 0.5f, Color(middle, 0.8f) }, { 1, Color(rim, 0.4f) } }, 1.5, 1.0);
}

// Bullet hell: crisp at any count, nothing that hides the next bullet.
void LookPresets2D::curtain(int preset) {
	const Color white(1, 1, 1);
	afterglow = false;
	if (preset == P::PRESET_RAINBOW_STAR) {
		LookParticles2D &glitter = particles(L::PICTURE_TWINKLE, 8, 0.6, 0.26, 0.04, { { 0, white }, { 0.4f, Color(1, 0.35f, 0.35f) }, { 1, Color(1, 0.2f, 0.2f, 0) } }, 1.5, 1.0);
		glitter.hue_random_degrees = 360;
		glitter.speed = 0.5;
		body(L::PICTURE_TWINKLE, 1.8, { { 0, white }, { 1, Color(1, 0.5f, 0.7f) } }, 1.4, 1.0).spin_degrees = 180;
		body(L::PICTURE_ORB, 0.75, { { 0, white }, { 0.5f, Color(1, 0.55f, 0.75f) }, { 1, Color(1, 0.15f, 0.45f) } }, 1.2, 0.1);
	} else {
		body(L::PICTURE_GLOW, 1.7, { { 0, Color(1, 0.2f, 0.3f, 0.3f) }, { 1, Color(1, 0.1f, 0.25f, 0.3f) } }, 1.0, 1.0);
		body(L::PICTURE_ORB, 1.1, { { 0, white }, { 0.5f, Color(1, 0.4f, 0.5f) }, { 1, Color(0.95f, 0.08f, 0.2f) } }, 1.1, 0.0);
	}
	burst(ON_HIT | ON_END, 0.14, 0.7, 1.5);
	body(L::PICTURE_RING, 1.2, { { 0, white }, { 1, Color(1, 0.4f, 0.5f, 0.7f) } }, 1.1, 0.8);
}

// ---- What the look asks --------------------------------------------------------------

LookPresets2D LookPresets2D::make(int preset) {
	struct Family {
		int last; // the presets up to this one, after the family before
		void (LookPresets2D::*build)(int preset);
	};
	static constexpr Family FAMILIES[] = {
		{ P::PRESET_MAGMA, &LookPresets2D::fire },
		{ P::PRESET_FROST_BREATH, &LookPresets2D::frost },
		{ P::PRESET_ACID, &LookPresets2D::poison },
		{ P::PRESET_SPARK, &LookPresets2D::lightning },
		{ P::PRESET_BLOOD, &LookPresets2D::magic },
		{ P::PRESET_BUBBLE, &LookPresets2D::water },
		{ P::PRESET_DUST, &LookPresets2D::haze },
		{ P::PRESET_ROCKET, &LookPresets2D::machine },
		{ P::PRESET_RAINBOW_STAR, &LookPresets2D::curtain },
		{ P::PRESET_ASH, &LookPresets2D::earth },
		{ P::PRESET_WIND, &LookPresets2D::flow },
		{ P::PRESET_SHURIKEN, &LookPresets2D::metal },
		{ P::PRESET_MUSIC, &LookPresets2D::sound },
		{ P::PRESET_INK, &LookPresets2D::flow },
		{ P::PRESET_CONFETTI, &LookPresets2D::joy },
		{ P::PRESET_RADIATION, &LookPresets2D::omen },
		{ P::PRESET_HEAL, &LookPresets2D::joy },
		{ P::PRESET_COUNT - 1, &LookPresets2D::storm },
	};
	LookPresets2D made;
	if (preset > P::PRESET_CUSTOM && preset < P::PRESET_COUNT) {
		const Family *family = std::find_if(std::begin(FAMILIES), std::end(FAMILIES), [preset](const Family &one) { return preset <= one.last; });
		(made.*family->build)(preset);
		made.open_burst = nullptr;
	}
	return made;
}

uint64_t LookPresets2D::fingerprint(const TypedArray<LookLayer2D> &layers, const TypedArray<LookBurst2D> &bursts, bool afterglow) {
	uint64_t hash = 1469598103934665603ull;
	const auto mix = [&hash](double value) {
		union {
			double number;
			uint64_t bits;
		} both{ value };
		hash = (hash ^ both.bits) * 1099511628211ull;
		hash ^= hash >> 29;
	};
	const auto mix_layers = [&](const TypedArray<LookLayer2D> &values) {
		std::vector<LookLayerPlan2D> plans;
		collect_look_layers2d(values, plans);
		mix((double)values.size());
		for (const LookLayerPlan2D &plan : plans) {
			mix(plan.kind);
			mix(plan.picture);
			mix(plan.quads);
			mix(plan.keep_colors);
			mix(plan.texture.is_valid() ? (double)plan.texture->get_instance_id() : 0.0);
			mix(plan.mesh.is_valid() ? (double)plan.mesh->get_instance_id() : 0.0);
			mix(plan.shader.is_valid() ? (double)plan.shader->get_instance_id() : 0.0);
			for (const auto &row : plan.v) {
				for (const float value : row) {
					mix(value);
				}
			}
			if (plan.gradient.is_valid()) {
				const PackedFloat32Array offsets = plan.gradient->get_offsets();
				const PackedColorArray colors = plan.gradient->get_colors();
				for (int64_t i = 0; i < offsets.size() && i < colors.size(); ++i) {
					mix(offsets[i]);
					mix(colors[i].r);
					mix(colors[i].g);
					mix(colors[i].b);
					mix(colors[i].a);
				}
			}
		}
	};
	mix(afterglow);
	mix_layers(layers);
	mix((double)bursts.size());
	for (int64_t i = 0; i < bursts.size(); ++i) {
		const LookBurst2D *burst = Object::cast_to<LookBurst2D>((Object *)bursts[i]);
		if (burst == nullptr) {
			continue;
		}
		mix((double)burst->get_triggers());
		mix(burst->get_direction());
		mix(burst->get_scale());
		mix(burst->get_every_sec());
		mix(burst->get_delay_sec());
		mix(burst->get_offset().x);
		mix(burst->get_offset().y);
		mix(burst->get_scatter());
		mix(burst->get_chance());
		mix(burst->get_flash_sec());
		mix(burst->get_flash_from());
		mix(burst->get_flash_to());
		mix(burst->get_sound().is_valid());
		mix_layers(burst->get_layers());
	}
	return hash;
}

int LookPresets2D::matching(const TypedArray<LookLayer2D> &layers, const TypedArray<LookBurst2D> &bursts, bool afterglow) {
	static uint64_t known[P::PRESET_COUNT] = {};
	if (known[P::PRESET_FIREBALL] == 0) {
		for (int p = P::PRESET_FIREBALL; p < P::PRESET_COUNT; ++p) {
			const LookPresets2D made = make(p);
			known[p] = fingerprint(made.layers, made.bursts, made.afterglow);
		}
	}
	const uint64_t now = fingerprint(layers, bursts, afterglow);
	for (int p = P::PRESET_FIREBALL; p < P::PRESET_COUNT; ++p) {
		if (known[p] == now) {
			return p;
		}
	}
	return P::PRESET_CUSTOM;
}

String LookPresets2D::name_of(int preset) {
	return preset >= 0 && preset < P::PRESET_COUNT ? NAMES[preset].name : "";
}

StringName LookPresets2D::constant_of(int preset) {
	return NAMES[preset].constant;
}

String LookPresets2D::menu_hint() {
	String hint;
	for (int p = 0; p < P::PRESET_COUNT; ++p) {
		hint += vformat("%s%s:%d", p == 0 ? "" : ",", NAMES[p].name, p);
	}
	return hint;
}

} // namespace BlastBullets2D
