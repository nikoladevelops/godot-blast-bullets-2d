#pragma once

#include "core/variant_enum_cast2d.hpp"
#include "look/look_burst2d.hpp"

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/shader_include.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletExplosion2D;
class BulletSplitData2D;

String status_surface_hint2d();

// Something that befalls a target or a bullet for a while: burning, frozen,
// poisoned, shocked... What it does (damage, slower, weaker), how it looks (a
// picture painted over the sprite of whoever has it, particles) and how it
// ends. Bullets, lasers, explosions and zones hand it out; BulletHurtbox2D and
// flying bullets carry it, several at once. Presets cover the usual elements,
// every one an ordinary set of these properties.
class BulletStatus2D : public Resource {
	GDCLASS(BulletStatus2D, Resource)

public:
	BulletStatus2D();
	~BulletStatus2D() override;

	// All serialized: never renumber.
	enum Stacking : int {
		STACKING_START_AGAIN = 0,
		STACKING_ADD_TIME = 1,
		STACKING_ADD_STACK = 2,
	};
	enum Surface : int {
#define STATUS_SURFACE(constant, id, name) SURFACE_##constant = id,
#include "combat/status_surfaces2d.inc"
#undef STATUS_SURFACE
	};
	enum BulletEnd : int {
		BULLET_END_FLY_ON = 0,
		BULLET_END_DESTROY = 1,
		BULLET_END_SPLIT = 2,
	};
	enum Preset : int {
		PRESET_CUSTOM = 0,
		PRESET_BURNING = 1,
		PRESET_FROZEN = 2,
		PRESET_CHILLED = 3,
		PRESET_POISONED = 4,
		PRESET_SHOCKED = 5,
		PRESET_MOLTEN = 6,
		PRESET_PETRIFIED = 7,
		PRESET_SOAKED = 8,
		PRESET_CORRODED = 9,
		PRESET_CURSED = 10,
		PRESET_BLESSED = 11,
		PRESET_BLEEDING = 12,
		PRESET_ENRAGED = 13,
		PRESET_GHOSTLY = 14,
		PRESET_GLITCHED = 15,
		PRESET_SLIMED = 16,
		PRESET_SANDED = 17,
		PRESET_SHIELDED = 18,
		PRESET_COUNT = 19,
	};

	struct Settings {
		StringName status_name;
		double duration_sec = 3.0;
		int stacking = STACKING_START_AGAIN;
		int max_stacks = 5;
		PackedStringArray ends_statuses;

		double damage_per_sec = 0.0;
		double damage_interval_sec = 0.5;
		double speed_scale = 1.0;
		double fire_rate_scale = 1.0;
		double damage_taken_scale = 1.0;

		int surface = SURFACE_TINT;
		Ref<ShaderInclude> surface_shader;
		Color surface_color = Color(1, 1, 1);
		Color surface_second_color = Color(0.5f, 0.5f, 0.5f);
		double surface_strength = 1.0;
		double surface_cover = 1.0;
		double surface_glow = 1.0;
		double surface_size = 28.0;
		double surface_speed = 1.0;
		double grow_sec = 0.25;
		double fade_sec = 0.25;

		TypedArray<LookBurst2D> bursts;
		Ref<BulletExplosion2D> end_explosion;
		Ref<BulletExplosion2D> death_explosion;

		int bullet_end = BULLET_END_FLY_ON;
		Ref<BulletSplitData2D> bullet_split;
		double bullet_shell_scale = 1.35;
	};

#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "combat/status_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	StringName get_status_name() const { return settings.status_name; }
	void set_status_name(const StringName &value);
	PackedStringArray get_ends_statuses() const { return settings.ends_statuses; }
	void set_ends_statuses(const PackedStringArray &value);
	Ref<ShaderInclude> get_surface_shader() const { return settings.surface_shader; }
	void set_surface_shader(const Ref<ShaderInclude> &value);
	TypedArray<LookBurst2D> get_bursts() const { return settings.bursts; }
	void set_bursts(const TypedArray<LookBurst2D> &value);
	Ref<BulletExplosion2D> get_end_explosion() const;
	void set_end_explosion(const Ref<BulletExplosion2D> &value);
	Ref<BulletExplosion2D> get_death_explosion() const;
	void set_death_explosion(const Ref<BulletExplosion2D> &value);
	Ref<BulletSplitData2D> get_bullet_split() const;
	void set_bullet_split(const Ref<BulletSplitData2D> &value);

	void apply_preset(Preset preset);
	Preset get_matching_preset() const;
	static Ref<BulletStatus2D> create_preset(Preset preset);
	static PackedStringArray get_preset_names();

	const Settings &read() const { return settings; }
	// The same thing to whoever has it: the same name, or the same resource.
	bool is_same_as(const BulletStatus2D &other) const {
		return this == &other || (!settings.status_name.is_empty() && settings.status_name == other.settings.status_name);
	}
	// Cached once per resource, outside repeated engine lookups in a swarm.
	uint64_t shell_id() const {
		if (cached_id == 0) {
			cached_id = get_instance_id();
		}
		return cached_id;
	}
	// Goes up with every change.
	uint32_t get_serial() const { return serial; }
	// Everything it is, in one number (presets are told apart by it).
	static uint64_t fingerprint(const Settings &of);

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &property) const;

private:
	Settings settings;
	mutable uint64_t cached_id = 0;
	uint32_t serial = 1;

	void on_setting_changed(bool gates);
};

inline bool has_valid_status2d(const TypedArray<BulletStatus2D> &statuses) {
	for (int64_t i = 0; i < statuses.size(); ++i) {
		const Ref<BulletStatus2D> status = statuses[i];
		if (status.is_valid()) {
			return true;
		}
	}
	return false;
}

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletStatus2D::Stacking);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletStatus2D::Surface);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletStatus2D::BulletEnd);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletStatus2D::Preset);
