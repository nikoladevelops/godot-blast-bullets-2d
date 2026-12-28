#pragma once

#include "look/look_burst2d.hpp"

#include <vector>

namespace BlastBullets2D {

// The colors a whole look takes on top of its layers' own (plain data for
// look/look_paint2d.hpp).
struct LookColoring2D {
	double size = 1.0;
	bool recolor = false;
	Color color = Color(1.0f, 0.4f, 0.1f);
	Ref<Gradient> gradient;
	int gradient_mode = 0;
	double gradient_length = 3.0;
	double gradient_speed = 0.5;
	double gradient_random = 1.0;
	double hue_shift_degrees = 0.0;
	double hue_random_degrees = 0.0;
	double hue_cycle_degrees = 0.0;
	double saturation = 1.0;
	double brightness = 1.0;
	Ref<ShaderInclude> shader; // look_color() and look_move() (look/look_own_code2d.hpp)
};

// How a bullet looks when the graphics card draws all of it: layers of bodies,
// tails, particle streams and circling shapes, and the bursts it throws when
// it is fired, hits or ends. Set it as BulletVolleyData2D.look: any spawner,
// turret, split or script then fires it. It is only the picture: hits, homing
// and everything else stay what the spawn data says, and no particle is ever
// simulated on the CPU, so thousands of bullets may wear one. Looks start from
// a preset and mix with any settings; edits reach bullets in flight. Every
// accepted change emits `changed`.
class BulletLook2D : public Resource {
	GDCLASS(BulletLook2D, Resource)

public:
	// All serialized: never renumber.
	enum Preset : int {
		PRESET_CUSTOM = 0,
		PRESET_FIREBALL = 1,
		PRESET_FLAME = 2,
		PRESET_METEOR = 3,
		PRESET_MAGMA = 4,
		PRESET_ICE_SHARD = 5,
		PRESET_FROST_ORB = 6,
		PRESET_SNOWFLAKE = 7,
		PRESET_FROST_BREATH = 8,
		PRESET_POISON_DROP = 9,
		PRESET_POISON_CLOUD = 10,
		PRESET_ACID = 11,
		PRESET_LIGHTNING_BALL = 12,
		PRESET_THUNDER_SPEAR = 13,
		PRESET_SPARK = 14,
		PRESET_ARCANE_ORB = 15,
		PRESET_MAGIC_MISSILE = 16,
		PRESET_SHADOW = 17,
		PRESET_VOID = 18,
		PRESET_HOLY_STAR = 19,
		PRESET_SPIRIT = 20,
		PRESET_NATURE = 21,
		PRESET_BLOOD = 22,
		PRESET_WATER = 23,
		PRESET_BUBBLE = 24,
		PRESET_SMOKE = 25,
		PRESET_DUST = 26,
		PRESET_NEON_BOLT = 27,
		PRESET_PLASMA = 28,
		PRESET_TRACER = 29,
		PRESET_ROCKET = 30,
		PRESET_ORB = 31,
		PRESET_RAINBOW_STAR = 32,
		PRESET_SAND = 33,
		PRESET_SANDSTORM = 34,
		PRESET_ROCK = 35,
		PRESET_MUD = 36,
		PRESET_CRYSTAL = 37,
		PRESET_ASH = 38,
		PRESET_STEAM = 39,
		PRESET_WIND = 40,
		PRESET_STEEL = 41,
		PRESET_GOLD = 42,
		PRESET_ARROW = 43,
		PRESET_SHURIKEN = 44,
		PRESET_SOUND_WAVE = 45,
		PRESET_MUSIC = 46,
		PRESET_SLIME = 47,
		PRESET_INK = 48,
		PRESET_BLOSSOM = 49,
		PRESET_HEART = 50,
		PRESET_CONFETTI = 51,
		PRESET_SUN = 52,
		PRESET_MOON = 53,
		PRESET_CURSE = 54,
		PRESET_RADIATION = 55,
		PRESET_HEAL = 56,
		PRESET_SOUL_FIRE = 57,
		PRESET_BLIZZARD = 58,
		PRESET_INFERNO = 59,
		PRESET_THUNDERSTORM = 60,
		PRESET_COUNT = 61,
	};
	enum GradientMode : int {
		GRADIENT_IN_EACH_PICTURE = 0,
		GRADIENT_FRONT_TO_BACK = 1,
		GRADIENT_SIDE_TO_SIDE = 2,
		GRADIENT_OVER_TIME = 3,
	};

	TypedArray<LookLayer2D> get_layers() const { return layers; }
	void set_layers(const TypedArray<LookLayer2D> &value);
	TypedArray<LookBurst2D> get_bursts() const { return bursts; }
	void set_bursts(const TypedArray<LookBurst2D> &value);
	Ref<Gradient> get_gradient() const { return coloring.gradient; }
	void set_gradient(const Ref<Gradient> &value);
	Ref<ShaderInclude> get_shader() const { return coloring.shader; }
	void set_shader(const Ref<ShaderInclude> &value);
	Dictionary get_shader_parameters() const { return shader_parameters.duplicate(); }
	void set_shader_parameters(const Dictionary &value);
	// One of them, cheap enough for every frame.
	void set_shader_parameter(const StringName &name, const Variant &value);
	Variant get_shader_parameter(const StringName &name) const { return shader_parameters.get(name, Variant()); }

#define PROPERTY_FIELD(name) BLAST_LOOK_FIELD_##name
#define BLAST_LOOK_FIELD_afterglow afterglow
#define BLAST_LOOK_FIELD_size coloring.size
#define BLAST_LOOK_FIELD_recolor coloring.recolor
#define BLAST_LOOK_FIELD_color coloring.color
#define BLAST_LOOK_FIELD_gradient_mode coloring.gradient_mode
#define BLAST_LOOK_FIELD_gradient_length coloring.gradient_length
#define BLAST_LOOK_FIELD_gradient_speed coloring.gradient_speed
#define BLAST_LOOK_FIELD_gradient_random coloring.gradient_random
#define BLAST_LOOK_FIELD_hue_shift_degrees coloring.hue_shift_degrees
#define BLAST_LOOK_FIELD_hue_random_degrees coloring.hue_random_degrees
#define BLAST_LOOK_FIELD_hue_cycle_degrees coloring.hue_cycle_degrees
#define BLAST_LOOK_FIELD_saturation coloring.saturation
#define BLAST_LOOK_FIELD_brightness coloring.brightness
#define PROPERTY_TABLE "look/look_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD

	// Replaces the layers and bursts with a preset's (the colors stay).
	void apply_preset(Preset preset);
	// The preset the layers and bursts are right now (Custom: none).
	Preset get_matching_preset() const;
	static Ref<BulletLook2D> create_preset(Preset preset);
	static PackedStringArray get_preset_names();

	const LookColoring2D &get_coloring() const { return coloring; }
	void collect_layers(std::vector<LookLayerPlan2D> &r_plans) const;
	// Goes up with every change, a layer's included. An array edited in place
	// is noticed by refresh() (every spawn calls it).
	uint32_t get_serial() const { return serial; }
	// Goes up with the shader parameters alone.
	uint32_t get_parameter_serial() const { return parameter_serial; }
	const Dictionary &shader_parameter_values() const { return shader_parameters; }
	void refresh();

	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	TypedArray<LookLayer2D> layers;
	TypedArray<LookBurst2D> bursts;
	bool afterglow = true;
	LookColoring2D coloring;
	Dictionary shader_parameters; // StringName -> value

	std::vector<uint64_t> watched;
	uint32_t serial = 1;
	uint32_t parameter_serial = 1;

	void on_setting_changed(bool gates);
	void on_part_changed();
	void swap_watched(const Ref<Resource> &old_value, const Ref<Resource> &new_value);
};

// The enabled layers of an array as the shader takes them.
void collect_look_layers2d(const TypedArray<LookLayer2D> &layers, std::vector<LookLayerPlan2D> &r_plans);
// Connects `owner`'s `watch` to every resource of `values` that `watched` does
// not hold yet and lets go of the ones that left. True when anything changed.
bool watch_resources2d(const Array &values, const Callable &watch, std::vector<uint64_t> &watched);

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletLook2D::Preset);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletLook2D::GradientMode);
