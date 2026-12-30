#pragma once

#include "combat/bullet_status2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include "data/bullet_sound_data2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "look/look_burst2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource.hpp>

namespace BlastBullets2D {
using namespace godot;

// A whole explosion as one resource: bursts one after another, the damage and
// statuses it deals around it, what it does to bullets, fragments, sound, camera
// shake and hit-stop. BulletFactory2D.explode plays one anywhere; bullets,
// hurtboxes, statuses and boss states play theirs by themselves.
class BulletExplosion2D : public Resource {
	GDCLASS(BulletExplosion2D, Resource)

public:
	// All serialized: never renumber.
	enum BulletResponse : int {
		BULLETS_NOTHING = 0,
		BULLETS_CLEAR = 1,
		BULLETS_PUSH_AWAY = 2,
		BULLETS_GET_STATUSES = 3,
	};
	enum Preset : int {
		PRESET_CUSTOM = 0,
		PRESET_FIREBALL = 1,
		PRESET_BIG_BLAST = 2,
		PRESET_FROST_NOVA = 3,
		PRESET_ICE_SHATTER = 4,
		PRESET_TOXIC_CLOUD = 5,
		PRESET_ACID_SPLASH = 6,
		PRESET_THUNDERCLAP = 7,
		PRESET_LAVA_BURST = 8,
		PRESET_SAND_BLAST = 9,
		PRESET_STONE_CRUMBLE = 10,
		PRESET_WATER_SPLASH = 11,
		PRESET_VOID_COLLAPSE = 12,
		PRESET_HOLY_FLASH = 13,
		PRESET_PLASMA_BURST = 14,
		PRESET_SHOCKWAVE = 15,
		PRESET_SMOKE_PUFF = 16,
		PRESET_SCRAP_METAL = 17,
		PRESET_BLOOD_BURST = 18,
		PRESET_CONFETTI = 19,
		PRESET_CLUSTER = 20,
		PRESET_COUNT = 21,
	};

	struct Settings {
		double radius = 80.0;
		TypedArray<LookBurst2D> bursts;
		bool recolor = false;
		Color color = Color(1, 1, 1);
		bool random_rotation = true;
		int z_index = 10;

		double damage = 0.0;
		double damage_radius = 0.0;
		double damage_falloff = 0.5;
		double damage_delay_sec = 0.0;
		uint32_t collision_mask = 0;
		TypedArray<BulletStatus2D> statuses;
		Ref<Resource> custom_data;

		int bullet_response = BULLETS_NOTHING;
		uint32_t bullet_mask = 0;
		double push_speed = 400.0;
		Ref<BulletVolleyData2D> fragments;
		int fragment_count = 12;

		Ref<BulletSoundData2D> sound;
		double shake_px = 0.0;
		double shake_sec = 0.3;
		double hit_stop_sec = 0.0;
	};

#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "combat/explosion_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	TypedArray<LookBurst2D> get_bursts() const { return settings.bursts; }
	void set_bursts(const TypedArray<LookBurst2D> &value);
	int64_t get_collision_mask() const { return settings.collision_mask; }
	void set_collision_mask(int64_t value);
	TypedArray<BulletStatus2D> get_statuses() const { return settings.statuses; }
	void set_statuses(const TypedArray<BulletStatus2D> &value);
	Ref<Resource> get_custom_data() const { return settings.custom_data; }
	void set_custom_data(const Ref<Resource> &value);
	int64_t get_bullet_mask() const { return settings.bullet_mask; }
	void set_bullet_mask(int64_t value);
	Ref<BulletVolleyData2D> get_fragments() const { return settings.fragments; }
	void set_fragments(const Ref<BulletVolleyData2D> &value);
	Ref<BulletSoundData2D> get_sound() const { return settings.sound; }
	void set_sound(const Ref<BulletSoundData2D> &value);

	void apply_preset(Preset preset);
	Preset get_matching_preset() const;
	static Ref<BulletExplosion2D> create_preset(Preset preset);
	static PackedStringArray get_preset_names();

	const Settings &read() const { return settings; }
	static uint64_t fingerprint(const Settings &of); // presets are told apart by it
	// What handlers read of one that somebody's bullet sets off: its own data
	// comes before the bullet's.
	Variant custom_data_or(const Variant &of_the_bullet) const { return settings.custom_data.is_valid() ? Variant(settings.custom_data) : of_the_bullet; }
	double get_reach() const { return settings.damage_radius > 0.0 ? settings.damage_radius : settings.radius; }
	bool reaches_targets() const { return settings.damage > 0.0 || has_valid_status2d(settings.statuses); }

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &property) const;

private:
	Settings settings;

	void on_setting_changed(bool gates);
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletExplosion2D::BulletResponse);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletExplosion2D::Preset);
