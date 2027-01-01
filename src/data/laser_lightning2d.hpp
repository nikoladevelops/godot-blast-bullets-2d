#pragma once

#include "core/variant_enum_cast2d.hpp"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/canvas_item_material.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/texture2d.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// LaserLightning2D's settings as plain data (the arcs are built from it:
// laser/lightning_arc2d.hpp). The defaults are the Blue and Storm presets.
struct LightningSettings2D {
	Color color = Color(0.2f, 0.5f, 1.0f);
	Color core_color = Color(0.85f, 0.95f, 1.0f);
	double brightness = 1.0;
	int blend = 0;
	int texture_style = 0;
	double texture_length = 160.0;
	double texture_scroll_speed = 0.0;
	double jaggedness = 8.0;
	double bend_length = 20.0;
	double sway = 9.0;
	double sway_length = 75.0;
	int strands = 2;
	double arc_width_scale = 2.0;
	double core_width_scale = 0.9;
	double halo_width_scale = 8.0;
	double halo_strength = 0.4;
	double flare_scale = 6.0;
	bool keep_body = false;
	double fork_chance = 0.16;
	double fork_length = 90.0;
	double fork_angle_degrees = 38.0;
	double fork_width_scale = 0.6;
	double flicker_rate = 18.0;
	double flicker_dimming = 0.35;
	bool flowing = false;
};

// Draws a laser as lightning (LaserData2D.lightning): a jagged arc with a hot
// core, forks and a glow, rolled anew many times a second. Only the picture:
// hits, graze and walls follow the laser itself, and the rolls never touch the
// game's random numbers. Colors and shapes come as presets that mix freely,
// textures are ready-made (`texture_style`) or the user's own. Lasers read it
// for every frame they draw. Every accepted change emits `changed`.
class LaserLightning2D : public Resource {
	GDCLASS(LaserLightning2D, Resource)

public:
	// All serialized: never renumber.
	enum Blend : int {
		BLEND_ADD = 0,
		BLEND_MIX = 1,
	};
	enum TextureStyle : int {
		TEXTURE_GLOW = 0,
		TEXTURE_SHARP = 1,
		TEXTURE_PLASMA = 2,
		TEXTURE_FILAMENTS = 3,
		TEXTURE_PULSES = 4,
		TEXTURE_FRAYED = 5,
	};
	enum ColorPreset : int {
		COLOR_CUSTOM = 0,
		COLOR_BLUE = 1,
		COLOR_RED = 2,
		COLOR_GREEN = 3,
		COLOR_PURPLE = 4,
		COLOR_GOLD = 5,
		COLOR_CYAN = 6,
		COLOR_ORANGE = 7,
		COLOR_PINK = 8,
		COLOR_WHITE = 9,
	};
	enum ShapePreset : int {
		SHAPE_CUSTOM = 0,
		SHAPE_STORM = 1,
		SHAPE_TESLA = 2,
		SHAPE_PLASMA = 3,
		SHAPE_WHIP = 4,
		SHAPE_STATIC = 5,
		SHAPE_ZAP = 6,
	};

#define PROPERTY_TABLE "data/lightning_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
	Ref<Texture2D> get_custom_texture() const { return custom_texture; }
	void set_custom_texture(const Ref<Texture2D> &value);
	Ref<Material> get_material() const { return material; }
	void set_material(const Ref<Material> &value);

	// A preset writes its half of the settings: the two colors, or everything
	// about the shape (the texture and the flicker included).
	void apply_color_preset(ColorPreset preset);
	void apply_shape_preset(ShapePreset preset);
	// The preset the settings are right now (Custom: none).
	ColorPreset get_matching_color_preset() const;
	ShapePreset get_matching_shape_preset() const;
	static Ref<LaserLightning2D> create(ColorPreset color = COLOR_BLUE, ShapePreset shape = SHAPE_STORM);
	// A ready-made texture for the game's own use.
	static Ref<ImageTexture> create_texture(TextureStyle style);

	// The editor-only preset menus.
	ColorPreset read_color_menu() const;
	ShapePreset read_shape_menu() const;

	const LightningSettings2D &get_settings() const { return settings; }
	// What the arcs are drawn with: the user's own, else the one made for the
	// settings (made on first use, kept until they change).
	Ref<Texture2D> texture_in_use();
	Ref<Material> material_in_use();
	// Flares drawn as instances of one mesh: only light that adds up, drawn with
	// the plugin's own material (with any other the order could show).
	bool instances_flares() const { return settings.blend == BLEND_ADD && material.is_null(); }
	Ref<ArrayMesh> disc_mesh_in_use(); // one flare (LightningArc2D::make_disc_mesh)

	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	LightningSettings2D settings;
	Ref<Texture2D> custom_texture;
	Ref<Material> material;
	Ref<ImageTexture> made_texture;
	int made_style = -1;
	Ref<CanvasItemMaterial> made_material;
	int made_blend = -1;
	Ref<ArrayMesh> made_disc;
	// What the inspector's menus last showed (-1: never read).
	mutable int shown_color = -1;
	mutable int shown_shape = -1;

	void on_setting_changed(bool gates);
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserLightning2D::Blend);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserLightning2D::TextureStyle);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserLightning2D::ColorPreset);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserLightning2D::ShapePreset);
