#include "combat/explosion_presets2d.hpp"

#include "look/look_presets2d.hpp"

using namespace godot;

namespace BlastBullets2D {

namespace {

using E = BulletExplosion2D;
using S = BulletStatus2D;

struct Row {
	const char *constant;
	const char *name;
	double radius;
	double damage;
	int status; // a preset of BulletStatus2D, 0 = none
	double shake_px;
	double shake_sec;
	double hit_stop_sec;
};

constexpr Row ROWS[E::PRESET_COUNT] = {
	{ "PRESET_CUSTOM", "Custom", 80, 0, 0, 0, 0.3, 0 },
	{ "PRESET_FIREBALL", "Fireball", 70, 2, S::PRESET_BURNING, 4, 0.25, 0 },
	{ "PRESET_BIG_BLAST", "Big Blast", 150, 6, S::PRESET_BURNING, 14, 0.55, 0.05 },
	{ "PRESET_FROST_NOVA", "Frost Nova", 130, 2, S::PRESET_FROZEN, 5, 0.3, 0 },
	{ "PRESET_ICE_SHATTER", "Ice Shatter", 45, 0, 0, 2, 0.15, 0 },
	{ "PRESET_TOXIC_CLOUD", "Toxic Cloud", 110, 0, S::PRESET_POISONED, 0, 0.3, 0 },
	{ "PRESET_ACID_SPLASH", "Acid Splash", 75, 1, S::PRESET_CORRODED, 2, 0.2, 0 },
	{ "PRESET_THUNDERCLAP", "Thunderclap", 120, 4, S::PRESET_SHOCKED, 9, 0.35, 0.03 },
	{ "PRESET_LAVA_BURST", "Lava Burst", 95, 4, S::PRESET_MOLTEN, 7, 0.4, 0 },
	{ "PRESET_SAND_BLAST", "Sand Blast", 110, 1, S::PRESET_SANDED, 3, 0.3, 0 },
	{ "PRESET_STONE_CRUMBLE", "Stone Crumble", 60, 0, 0, 5, 0.3, 0 },
	{ "PRESET_WATER_SPLASH", "Water Splash", 85, 1, S::PRESET_SOAKED, 2, 0.2, 0 },
	{ "PRESET_VOID_COLLAPSE", "Void Collapse", 120, 5, S::PRESET_CURSED, 8, 0.6, 0.04 },
	{ "PRESET_HOLY_FLASH", "Holy Flash", 120, 3, 0, 4, 0.3, 0 },
	{ "PRESET_PLASMA_BURST", "Plasma Burst", 90, 3, S::PRESET_GLITCHED, 5, 0.25, 0 },
	{ "PRESET_SHOCKWAVE", "Shockwave", 140, 1, 0, 8, 0.3, 0 },
	{ "PRESET_SMOKE_PUFF", "Smoke Puff", 60, 0, 0, 0, 0.3, 0 },
	{ "PRESET_SCRAP_METAL", "Scrap Metal", 90, 2, 0, 8, 0.35, 0.03 },
	{ "PRESET_BLOOD_BURST", "Blood Burst", 60, 0, 0, 2, 0.15, 0 },
	{ "PRESET_CONFETTI", "Confetti", 110, 0, 0, 0, 0.3, 0 },
	{ "PRESET_CLUSTER", "Cluster", 130, 4, S::PRESET_BURNING, 9, 0.6, 0 },
};

} // namespace

BulletExplosion2D::Settings ExplosionPresets2D::make(int preset) {
	E::Settings r;
	if (preset <= E::PRESET_CUSTOM || preset >= E::PRESET_COUNT) {
		return r;
	}
	const Row &row = ROWS[preset];
	r.radius = row.radius;
	r.damage = row.damage;
	r.shake_px = row.shake_px;
	r.shake_sec = row.shake_sec;
	r.hit_stop_sec = row.hit_stop_sec;
	r.bursts = LookPresets2D::make_explosion_bursts(preset);
	if (row.status != 0) { // (none of these may explode into one that gives it again)
		r.statuses.push_back(S::create_preset((S::Preset)row.status));
	}
	switch (preset) {
		case E::PRESET_SHOCKWAVE:
			r.bullet_response = E::BULLETS_PUSH_AWAY;
			break;
		case E::PRESET_HOLY_FLASH:
			r.bullet_response = E::BULLETS_CLEAR;
			break;
		case E::PRESET_FROST_NOVA:
			r.bullet_response = E::BULLETS_GET_STATUSES;
			break;
		case E::PRESET_VOID_COLLAPSE:
			r.damage_delay_sec = 0.3; // when it bursts
			break;
		case E::PRESET_SMOKE_PUFF:
		case E::PRESET_CONFETTI:
			r.random_rotation = false;
			break;
		default:
			break;
	}
	return r;
}

String ExplosionPresets2D::name_of(int preset) {
	return preset >= 0 && preset < E::PRESET_COUNT ? ROWS[preset].name : "";
}

StringName ExplosionPresets2D::constant_of(int preset) {
	return ROWS[preset].constant;
}

String ExplosionPresets2D::menu_hint() {
	String hint;
	for (int p = 0; p < E::PRESET_COUNT; ++p) {
		hint += vformat("%s%s:%d", p == 0 ? "" : ",", ROWS[p].name, p);
	}
	return hint;
}

} // namespace BlastBullets2D
