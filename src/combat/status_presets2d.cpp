#include "combat/status_presets2d.hpp"

#include "combat/bullet_explosion2d.hpp"
#include "look/look_presets2d.hpp"

using namespace godot;

namespace BlastBullets2D {

namespace {

using S = BulletStatus2D;

struct Row {
	const char *constant;
	const char *name;
	const char *status_name; // the same thing, whichever resource it comes from
};

constexpr Row ROWS[S::PRESET_COUNT] = {
	{ "PRESET_CUSTOM", "Custom", "" },
	{ "PRESET_BURNING", "Burning", "burning" },
	{ "PRESET_FROZEN", "Frozen", "frozen" },
	{ "PRESET_CHILLED", "Chilled", "chilled" },
	{ "PRESET_POISONED", "Poisoned", "poisoned" },
	{ "PRESET_SHOCKED", "Shocked", "shocked" },
	{ "PRESET_MOLTEN", "Molten", "molten" },
	{ "PRESET_PETRIFIED", "Petrified", "petrified" },
	{ "PRESET_SOAKED", "Soaked", "soaked" },
	{ "PRESET_CORRODED", "Corroded", "corroded" },
	{ "PRESET_CURSED", "Cursed", "cursed" },
	{ "PRESET_BLESSED", "Blessed", "blessed" },
	{ "PRESET_BLEEDING", "Bleeding", "bleeding" },
	{ "PRESET_ENRAGED", "Enraged", "enraged" },
	{ "PRESET_GHOSTLY", "Ghostly", "ghostly" },
	{ "PRESET_GLITCHED", "Glitched", "glitched" },
	{ "PRESET_SLIMED", "Slimed", "slimed" },
	{ "PRESET_SANDED", "Sanded", "sanded" },
	{ "PRESET_SHIELDED", "Shielded", "shielded" },
};

// What it looks like.
void paint(S::Settings &r, int surface, const Color &color, const Color &second, double glow = 1.0) {
	r.surface = surface;
	r.surface_color = color;
	r.surface_second_color = second;
	r.surface_glow = glow;
}

// What it does.
void act(S::Settings &r, double duration_sec, double damage_per_sec, double speed, double fire_rate, double damage_taken = 1.0) {
	r.duration_sec = duration_sec;
	r.damage_per_sec = damage_per_sec;
	r.speed_scale = speed;
	r.fire_rate_scale = fire_rate;
	r.damage_taken_scale = damage_taken;
}

PackedStringArray names(std::initializer_list<const char *> of) {
	PackedStringArray made;
	for (const char *name : of) {
		made.push_back(name);
	}
	return made;
}

} // namespace

BulletStatus2D::Settings StatusPresets2D::make(int preset) {
	S::Settings r;
	if (preset <= S::PRESET_CUSTOM || preset >= S::PRESET_COUNT) {
		return r;
	}
	r.status_name = ROWS[preset].status_name;
	r.bursts = LookPresets2D::make_status_bursts(preset);
	switch (preset) {
		case S::PRESET_BURNING:
			act(r, 3.0, 4.0, 1.0, 1.0);
			paint(r, S::SURFACE_FIRE, Color(1.0f, 0.62f, 0.14f), Color(0.86f, 0.15f, 0.02f), 1.35);
			r.ends_statuses = names({ "frozen", "chilled", "soaked" });
			break;
		case S::PRESET_FROZEN:
			act(r, 2.0, 0.0, 0.0, 0.0, 1.25);
			paint(r, S::SURFACE_ICE, Color(0.80f, 0.94f, 1.0f), Color(0.13f, 0.38f, 0.70f));
			r.grow_sec = 0.15;
			r.fade_sec = 0.05;
			r.ends_statuses = names({ "burning", "molten", "chilled" });
			r.end_explosion = BulletExplosion2D::create_preset(BulletExplosion2D::PRESET_ICE_SHATTER);
			r.death_explosion = r.end_explosion;
			r.bullet_end = S::BULLET_END_DESTROY;
			break;
		case S::PRESET_CHILLED:
			act(r, 3.0, 0.0, 0.5, 0.6);
			paint(r, S::SURFACE_ICE, Color(0.74f, 0.91f, 1.0f), Color(0.22f, 0.45f, 0.78f), 0.7);
			r.surface_cover = 0.5;
			r.surface_strength = 0.8;
			r.ends_statuses = names({ "burning" });
			break;
		case S::PRESET_POISONED:
			act(r, 5.0, 2.0, 1.0, 1.0);
			paint(r, S::SURFACE_POISON, Color(0.55f, 1.0f, 0.22f), Color(0.06f, 0.26f, 0.05f));
			r.stacking = S::STACKING_ADD_STACK;
			r.surface_strength = 0.85;
			break;
		case S::PRESET_SHOCKED:
			act(r, 1.5, 0.0, 0.6, 0.5, 1.2);
			paint(r, S::SURFACE_LIGHTNING, Color(0.90f, 0.97f, 1.0f), Color(0.25f, 0.55f, 1.0f), 1.6);
			r.grow_sec = 0.05;
			break;
		case S::PRESET_MOLTEN:
			act(r, 3.0, 6.0, 0.7, 1.0);
			paint(r, S::SURFACE_LAVA, Color(1.0f, 0.42f, 0.05f), Color(0.20f, 0.08f, 0.06f), 1.5);
			r.ends_statuses = names({ "frozen", "chilled", "soaked", "slimed" });
			break;
		case S::PRESET_PETRIFIED:
			act(r, 3.0, 0.0, 0.0, 0.0, 0.5);
			paint(r, S::SURFACE_STONE, Color(0.74f, 0.71f, 0.66f), Color(0.20f, 0.19f, 0.20f), 0.5);
			r.grow_sec = 0.4;
			r.ends_statuses = names({ "burning", "poisoned", "bleeding" });
			r.death_explosion = BulletExplosion2D::create_preset(BulletExplosion2D::PRESET_STONE_CRUMBLE);
			r.end_explosion = r.death_explosion;
			r.bullet_end = S::BULLET_END_DESTROY;
			break;
		case S::PRESET_SOAKED:
			act(r, 5.0, 0.0, 0.85, 1.0);
			paint(r, S::SURFACE_WATER, Color(0.66f, 0.90f, 1.0f), Color(0.05f, 0.25f, 0.62f), 0.8);
			r.surface_strength = 0.75;
			r.ends_statuses = names({ "burning", "molten", "sanded" });
			break;
		case S::PRESET_CORRODED:
			act(r, 4.0, 1.5, 1.0, 1.0, 1.5);
			paint(r, S::SURFACE_ACID, Color(0.85f, 1.0f, 0.18f), Color(0.24f, 0.55f, 0.06f), 1.2);
			r.surface_cover = 0.8;
			break;
		case S::PRESET_CURSED:
			act(r, 6.0, 0.0, 1.0, 0.8, 1.3);
			paint(r, S::SURFACE_DARK, Color(0.66f, 0.22f, 1.0f), Color(0.16f, 0.05f, 0.24f), 1.1);
			r.ends_statuses = names({ "blessed" });
			break;
		case S::PRESET_BLESSED:
			act(r, 5.0, -2.0, 1.0, 1.0, 0.8);
			paint(r, S::SURFACE_HOLY, Color(1.0f, 0.90f, 0.52f), Color(1.0f, 0.68f, 0.20f), 1.1);
			r.ends_statuses = names({ "cursed", "poisoned", "bleeding" });
			break;
		case S::PRESET_BLEEDING:
			act(r, 4.0, 3.0, 1.0, 1.0);
			paint(r, S::SURFACE_BLOOD, Color(0.86f, 0.05f, 0.06f), Color(0.26f, 0.0f, 0.02f), 0.7);
			r.stacking = S::STACKING_ADD_STACK;
			r.surface_cover = 0.7;
			break;
		case S::PRESET_ENRAGED:
			act(r, 5.0, 0.0, 1.4, 1.6);
			paint(r, S::SURFACE_RAGE, Color(1.0f, 0.13f, 0.06f), Color(0.55f, 0.02f, 0.02f), 1.2);
			break;
		case S::PRESET_GHOSTLY:
			act(r, 2.0, 0.0, 1.0, 1.0, 0.0);
			paint(r, S::SURFACE_GHOST, Color(0.78f, 0.95f, 1.0f), Color(0.20f, 0.34f, 0.62f), 1.0);
			break;
		case S::PRESET_GLITCHED:
			act(r, 2.0, 0.0, 0.75, 0.4);
			paint(r, S::SURFACE_GLITCH, Color(0.10f, 1.0f, 0.95f), Color(1.0f, 0.10f, 0.72f), 1.0);
			r.grow_sec = 0.0;
			r.fade_sec = 0.0;
			break;
		case S::PRESET_SLIMED:
			act(r, 4.0, 0.0, 0.45, 1.0);
			paint(r, S::SURFACE_SLIME, Color(0.60f, 1.0f, 0.36f), Color(0.10f, 0.42f, 0.16f), 1.0);
			r.grow_sec = 0.6;
			r.ends_statuses = names({ "sanded" });
			break;
		case S::PRESET_SANDED:
			act(r, 3.0, 0.0, 0.7, 0.7);
			paint(r, S::SURFACE_SAND, Color(0.96f, 0.80f, 0.50f), Color(0.55f, 0.36f, 0.16f), 0.7);
			r.grow_sec = 0.5;
			break;
		default: // Shielded
			act(r, 4.0, 0.0, 1.0, 1.0, 0.35);
			paint(r, S::SURFACE_SHIELD, Color(0.40f, 0.82f, 1.0f), Color(0.70f, 0.90f, 1.0f), 1.2);
			r.bullet_shell_scale = 1.7;
			break;
	}
	return r;
}

String StatusPresets2D::name_of(int preset) {
	return preset >= 0 && preset < S::PRESET_COUNT ? ROWS[preset].name : "";
}

StringName StatusPresets2D::constant_of(int preset) {
	return ROWS[preset].constant;
}

String StatusPresets2D::menu_hint() {
	String hint;
	for (int p = 0; p < S::PRESET_COUNT; ++p) {
		hint += vformat("%s%s:%d", p == 0 ? "" : ",", ROWS[p].name, p);
	}
	return hint;
}

} // namespace BlastBullets2D
