#pragma once

#include "core/variant_enum_cast2d.hpp"
#include "look/look_library2d.hpp"

#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <memory>

namespace BlastBullets2D {
using namespace godot;

// LaserBodyLook2D's settings as plain data. Lengths and speeds count in widths
// of the beam as drawn, so a beam of any width shows the same picture. The
// defaults are the Neon preset.
struct LaserBodySettings2D {
	Color edge_color = Color(0.05f, 0.25f, 1.0f);
	Color color = Color(0.15f, 0.65f, 1.0f);
	Color core_color = Color(0.95f, 1.0f, 1.0f);
	double brightness = 1.1;
	int blend = 0;
	double hue_along_degrees = 0.0;
	double hue_cycle_degrees = 0.0;
	double width_scale = 2.5;
	double core_size = 0.08;
	double softness = 1.4;
	double wobble = 0.0;
	double muzzle_width = 1.0;
	double tip_width = 1.0;
	bool round_ends = true;
	double muzzle_flare = 1.3;
	double tip_flare = 1.3;
	int pattern = 0;
	double pattern_strength = 0.5;
	double pattern_length = 4.0;
	double pattern_speed = 6.0;
	double pulse_rate = 0.0;
	double pulse_strength = 0.2;
};

// Draws the body of a laser by a shader (LaserData2D.body_look): a jet of
// flames, a freezing ray, a stream of water, a neon beam. Presets write every
// setting; any of them can be recolored. Only the picture: hits, graze and
// walls keep LaserData2D.width. Its clock is the factory's, so slow motion and
// a hit-stop reach it. Every accepted change emits `changed` and is seen by the
// lasers in flight.
class LaserBodyLook2D : public Resource {
	GDCLASS(LaserBodyLook2D, Resource)

public:
	// All serialized: never renumber.
	enum Blend : int {
		BLEND_ADD = 0,
		BLEND_MIX = 1,
	};
	enum Pattern : int {
		PATTERN_PLAIN = 0,
		PATTERN_FLAMES = 1,
		PATTERN_PLASMA = 2,
		PATTERN_LIQUID = 3,
		PATTERN_CRYSTAL = 4,
		PATTERN_RINGS = 5,
		PATTERN_HELIX = 6,
		PATTERN_BUBBLES = 7,
		PATTERN_DASHES = 8,
		PATTERN_CLOUD = 9,
	};
	enum Preset : int {
		PRESET_CUSTOM = 0,
		PRESET_NEON = 1,
		PRESET_FLAME_JET = 2,
		PRESET_FREEZE_RAY = 3,
		PRESET_FROST_BREATH = 4,
		PRESET_POISON_SPRAY = 5,
		PRESET_ACID = 6,
		PRESET_WATER_JET = 7,
		PRESET_PLASMA = 8,
		PRESET_ARCANE = 9,
		PRESET_HOLY = 10,
		PRESET_SHADOW = 11,
		PRESET_VOID = 12,
		PRESET_BLOOD = 13,
		PRESET_NATURE = 14,
		PRESET_SMOKE = 15,
		PRESET_STEAM = 16,
		PRESET_SAND = 17,
		PRESET_MAGMA = 18,
		PRESET_SUN = 19,
		PRESET_SOUND_WAVE = 20,
		PRESET_DATA_STREAM = 21,
		PRESET_RAINBOW = 22,
		PRESET_SOUL_FIRE = 23,
		PRESET_COUNT = 24,
	};

#define PROPERTY_TABLE "look/laser_body_look_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
	Ref<Gradient> get_gradient() const { return gradient; }
	void set_gradient(const Ref<Gradient> &value);

	void apply_preset(Preset preset);
	// The preset the settings are right now (Custom: none).
	Preset get_matching_preset() const;
	// Its colors made of one: the edge darker, the core nearly white.
	void recolor(const Color &color);
	// `color` recolors it; an alpha of 0 keeps the preset's own colors.
	static Ref<LaserBodyLook2D> create_preset(Preset preset, const Color &color = Color(0.0f, 0.0f, 0.0f, 0.0f));
	static PackedStringArray get_preset_names();
	Preset read_menu() const; // the editor-only preset menu

	const LaserBodySettings2D &get_settings() const { return settings; }
	// What the beams are drawn with. The object stays the same through every
	// edit; show_at moves its pictures on (`sec`: the bullet world's clock).
	Ref<ShaderMaterial> material_in_use();
	void show_at(double sec);

	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	LaserBodySettings2D settings;
	Ref<Gradient> gradient;
	std::shared_ptr<LookLibrary2D> library; // while there is a material
	Ref<ShaderMaterial> material;
	bool material_is_old = true;
	double shown_sec = -1.0;
	mutable int shown_preset = -1; // what the inspector's menu last showed

	void on_setting_changed(bool gates);
	void on_gradient_changed();
	void paint_material();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserBodyLook2D::Blend);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserBodyLook2D::Pattern);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserBodyLook2D::Preset);
