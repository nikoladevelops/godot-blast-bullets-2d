#include "data/laser_lightning2d.hpp"

#include "core/color_math2d.hpp"
#include "core/property_table2d.hpp"
#include "data/lightning_texture2d.hpp"

#include <iterator>

using namespace godot;

namespace BlastBullets2D {

namespace {

struct ColorRow {
	Color color;
	Color core;
};
// By id. Custom is never written.
const ColorRow COLORS[] = {
	{},
	{ Color(0.2f, 0.5f, 1.0f), Color(0.85f, 0.95f, 1.0f) },
	{ Color(1.0f, 0.12f, 0.1f), Color(1.0f, 0.86f, 0.8f) },
	{ Color(0.15f, 1.0f, 0.3f), Color(0.9f, 1.0f, 0.88f) },
	{ Color(0.6f, 0.2f, 1.0f), Color(0.95f, 0.87f, 1.0f) },
	{ Color(1.0f, 0.65f, 0.1f), Color(1.0f, 0.97f, 0.8f) },
	{ Color(0.1f, 0.95f, 1.0f), Color(0.9f, 1.0f, 1.0f) },
	{ Color(1.0f, 0.35f, 0.05f), Color(1.0f, 0.9f, 0.7f) },
	{ Color(1.0f, 0.2f, 0.65f), Color(1.0f, 0.88f, 0.96f) },
	{ Color(0.7f, 0.8f, 1.0f), Color(1.0f, 1.0f, 1.0f) },
};

LightningSettings2D shape_settings(int preset) {
	LightningSettings2D s; // Storm
	switch (preset) {
		case LaserLightning2D::SHAPE_TESLA: // many thin arcs, restless
			s.jaggedness = 7.0;
			s.bend_length = 11.0;
			s.sway = 9.0;
			s.sway_length = 45.0;
			s.strands = 4;
			s.arc_width_scale = 1.3;
			s.core_width_scale = 0.5;
			s.halo_width_scale = 6.0;
			s.halo_strength = 0.3;
			s.flare_scale = 7.0;
			s.fork_chance = 0.2;
			s.fork_length = 45.0;
			s.fork_angle_degrees = 55.0;
			s.flicker_rate = 30.0;
			s.flicker_dimming = 0.5;
			break;
		case LaserLightning2D::SHAPE_PLASMA: // a thick, slow stream
			s.texture_style = LaserLightning2D::TEXTURE_PLASMA;
			s.texture_length = 220.0;
			s.texture_scroll_speed = 420.0;
			s.jaggedness = 0.0;
			s.bend_length = 14.0;
			s.sway = 9.0;
			s.sway_length = 110.0;
			s.strands = 3;
			s.arc_width_scale = 3.4;
			s.core_width_scale = 1.3;
			s.halo_strength = 0.45;
			s.flare_scale = 7.0;
			s.fork_chance = 0.0;
			s.flicker_rate = 7.0;
			s.flicker_dimming = 0.15;
			s.flowing = true;
			break;
		case LaserLightning2D::SHAPE_WHIP: // long swinging waves
			s.texture_style = LaserLightning2D::TEXTURE_FILAMENTS;
			s.texture_length = 260.0;
			s.texture_scroll_speed = 300.0;
			s.jaggedness = 0.0;
			s.bend_length = 12.0;
			s.sway = 30.0;
			s.sway_length = 120.0;
			s.arc_width_scale = 2.6;
			s.core_width_scale = 0.7;
			s.halo_width_scale = 6.0;
			s.halo_strength = 0.3;
			s.fork_chance = 0.0;
			s.flicker_rate = 5.0;
			s.flicker_dimming = 0.1;
			s.flowing = true;
			break;
		case LaserLightning2D::SHAPE_STATIC: // crackling, full of short forks
			s.texture_style = LaserLightning2D::TEXTURE_FRAYED;
			s.jaggedness = 11.0;
			s.bend_length = 14.0;
			s.sway = 8.0;
			s.sway_length = 60.0;
			s.arc_width_scale = 1.6;
			s.core_width_scale = 0.6;
			s.fork_chance = 0.42;
			s.fork_length = 55.0;
			s.fork_angle_degrees = 65.0;
			s.flicker_rate = 24.0;
			s.flicker_dimming = 0.5;
			break;
		case LaserLightning2D::SHAPE_ZAP: // a comic bolt: big bends, hard edges
			s.texture_style = LaserLightning2D::TEXTURE_SHARP;
			s.jaggedness = 20.0;
			s.bend_length = 38.0;
			s.sway = 6.0;
			s.sway_length = 200.0;
			s.strands = 1;
			s.arc_width_scale = 1.8;
			s.core_width_scale = 0.9;
			s.halo_strength = 0.0;
			s.flare_scale = 0.0;
			s.fork_chance = 0.12;
			s.fork_length = 70.0;
			s.flicker_rate = 12.0;
			s.flicker_dimming = 0.0;
			break;
		default:
			break;
	}
	return s;
}

// Every setting a shape preset writes: all but the colors, the brightness and
// how it blends.
void copy_shape(const LightningSettings2D &from, LightningSettings2D &r_to) {
	LightningSettings2D s = from;
	s.color = r_to.color;
	s.core_color = r_to.core_color;
	s.brightness = r_to.brightness;
	s.blend = r_to.blend;
	r_to = s;
}

bool same_shape(const LightningSettings2D &a, const LightningSettings2D &b) {
	return a.texture_style == b.texture_style && a.texture_length == b.texture_length && a.texture_scroll_speed == b.texture_scroll_speed && a.jaggedness == b.jaggedness && a.bend_length == b.bend_length && a.sway == b.sway && a.sway_length == b.sway_length && a.strands == b.strands && a.arc_width_scale == b.arc_width_scale && a.core_width_scale == b.core_width_scale && a.halo_width_scale == b.halo_width_scale && a.halo_strength == b.halo_strength && a.flare_scale == b.flare_scale && a.keep_body == b.keep_body && a.fork_chance == b.fork_chance && a.fork_length == b.fork_length && a.fork_angle_degrees == b.fork_angle_degrees && a.fork_width_scale == b.fork_width_scale && a.flicker_rate == b.flicker_rate && a.flicker_dimming == b.flicker_dimming && a.flowing == b.flowing;
}

constexpr int LAST_COLOR = LaserLightning2D::COLOR_WHITE;
constexpr int LAST_SHAPE = LaserLightning2D::SHAPE_ZAP;
static_assert(std::size(COLORS) == LAST_COLOR + 1);

#define COLOR_MENU "Custom:0,Blue:1,Red:2,Green:3,Purple:4,Gold:5,Cyan:6,Orange:7,Pink:8,White:9"
#define SHAPE_MENU "Custom:0,Storm:1,Tesla:2,Plasma:3,Whip:4,Static:5,Zap:6"

} // namespace

void LaserLightning2D::on_setting_changed(bool gates) {
	const bool menus_moved = (shown_color >= 0 && shown_color != (int)get_matching_color_preset()) || (shown_shape >= 0 && shown_shape != (int)get_matching_shape_preset());
	if (menus_moved) {
		shown_color = -1; // the inspector reads them again
		shown_shape = -1;
	}
	if (menus_moved || gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

#define PROPERTY_CLASS LaserLightning2D
#define PROPERTY_TABLE "data/lightning_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void LaserLightning2D::set_color(const Color &value) {
	if (!color_is_finite2d(value)) {
		reject_property2d<LaserLightning2D>("color", "must be a finite color");
	} else if (assign_if_changed2d(settings.color, value)) {
		on_setting_changed(false);
	}
}

void LaserLightning2D::set_core_color(const Color &value) {
	if (!color_is_finite2d(value)) {
		reject_property2d<LaserLightning2D>("core_color", "must be a finite color");
	} else if (assign_if_changed2d(settings.core_color, value)) {
		on_setting_changed(false);
	}
}

void LaserLightning2D::set_custom_texture(const Ref<Texture2D> &value) {
	const Ref<Texture2D> old = custom_texture; // dropped last: a script's own may run code
	if (assign_if_changed2d(custom_texture, value)) {
		on_setting_changed(true);
	}
}

void LaserLightning2D::set_material(const Ref<Material> &value) {
	const Ref<Material> old = material;
	if (assign_if_changed2d(material, value)) {
		on_setting_changed(true);
	}
}

// ---- Presets -----------------------------------------------------------------------

void LaserLightning2D::apply_color_preset(ColorPreset preset) {
	if ((int)preset < 0 || (int)preset > LAST_COLOR) {
		reject_property2d<LaserLightning2D>("color_preset", "must be one of its options (" COLOR_MENU ")");
		return;
	}
	if (preset == COLOR_CUSTOM || get_matching_color_preset() == preset) {
		return;
	}
	settings.color = COLORS[preset].color;
	settings.core_color = COLORS[preset].core;
	on_setting_changed(false);
}

void LaserLightning2D::apply_shape_preset(ShapePreset preset) {
	if ((int)preset < 0 || (int)preset > LAST_SHAPE) {
		reject_property2d<LaserLightning2D>("shape_preset", "must be one of its options (" SHAPE_MENU ")");
		return;
	}
	if (preset == SHAPE_CUSTOM || get_matching_shape_preset() == preset) {
		return;
	}
	copy_shape(shape_settings(preset), settings);
	on_setting_changed(false);
}

LaserLightning2D::ColorPreset LaserLightning2D::get_matching_color_preset() const {
	for (int id = 1; id <= LAST_COLOR; ++id) {
		if (settings.color == COLORS[id].color && settings.core_color == COLORS[id].core) {
			return (ColorPreset)id;
		}
	}
	return COLOR_CUSTOM;
}

LaserLightning2D::ShapePreset LaserLightning2D::get_matching_shape_preset() const {
	for (int id = 1; id <= LAST_SHAPE; ++id) {
		if (same_shape(settings, shape_settings(id))) {
			return (ShapePreset)id;
		}
	}
	return SHAPE_CUSTOM;
}

LaserLightning2D::ColorPreset LaserLightning2D::read_color_menu() const {
	shown_color = (int)get_matching_color_preset();
	return (ColorPreset)shown_color;
}

LaserLightning2D::ShapePreset LaserLightning2D::read_shape_menu() const {
	shown_shape = (int)get_matching_shape_preset();
	return (ShapePreset)shown_shape;
}

Ref<LaserLightning2D> LaserLightning2D::create(ColorPreset color, ShapePreset shape) {
	Ref<LaserLightning2D> lightning;
	lightning.instantiate();
	lightning->apply_color_preset(color);
	lightning->apply_shape_preset(shape);
	return lightning;
}

// ---- What the arcs are drawn with ----------------------------------------------------

Ref<ImageTexture> LaserLightning2D::create_texture(TextureStyle style) {
	if ((int)style < 0 || style > TEXTURE_FRAYED) {
		UtilityFunctions::push_error("LaserLightning2D.create_texture: style must be one of the TextureStyle values, nothing created.");
		return Ref<ImageTexture>();
	}
	return ImageTexture::create_from_image(make_lightning_image2d(style));
}

Ref<Texture2D> LaserLightning2D::texture_in_use() {
	if (custom_texture.is_valid()) {
		return custom_texture;
	}
	if (made_style != settings.texture_style) {
		made_style = settings.texture_style;
		made_texture = create_texture((TextureStyle)made_style);
	}
	return made_texture;
}

Ref<Material> LaserLightning2D::material_in_use() {
	if (material.is_valid()) {
		return material;
	}
	if (made_blend != settings.blend) {
		made_blend = settings.blend;
		made_material.instantiate();
		made_material->set_blend_mode(settings.blend == BLEND_ADD ? CanvasItemMaterial::BLEND_MODE_ADD : CanvasItemMaterial::BLEND_MODE_MIX);
	}
	return made_material;
}

// ---- Binding -------------------------------------------------------------------------

void LaserLightning2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	if ((name == "texture_style" && custom_texture.is_valid()) || (name == "blend" && material.is_valid())) {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // the user's own takes its place
	}
}

void LaserLightning2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("apply_color_preset", "preset"), &LaserLightning2D::apply_color_preset);
	ClassDB::bind_method(D_METHOD("apply_shape_preset", "preset"), &LaserLightning2D::apply_shape_preset);
	ClassDB::bind_method(D_METHOD("get_matching_color_preset"), &LaserLightning2D::get_matching_color_preset);
	ClassDB::bind_method(D_METHOD("get_matching_shape_preset"), &LaserLightning2D::get_matching_shape_preset);
	ClassDB::bind_static_method("LaserLightning2D", D_METHOD("create", "color", "shape"), &LaserLightning2D::create, DEFVAL(COLOR_BLUE), DEFVAL(SHAPE_STORM));
	ClassDB::bind_static_method("LaserLightning2D", D_METHOD("create_texture", "style"), &LaserLightning2D::create_texture);
	// Editor only (never saved): picking one writes the settings below.
	ClassDB::bind_method(D_METHOD("get_color_preset"), &LaserLightning2D::read_color_menu);
	ClassDB::bind_method(D_METHOD("get_shape_preset"), &LaserLightning2D::read_shape_menu);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_preset", PROPERTY_HINT_ENUM, COLOR_MENU, PROPERTY_USAGE_EDITOR), "apply_color_preset", "get_color_preset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape_preset", PROPERTY_HINT_ENUM, SHAPE_MENU, PROPERTY_USAGE_EDITOR), "apply_shape_preset", "get_shape_preset");

#include "core/property_table_binds2d.inc"

	BIND_ENUM_CONSTANT(BLEND_ADD);
	BIND_ENUM_CONSTANT(BLEND_MIX);
	BIND_ENUM_CONSTANT(TEXTURE_GLOW);
	BIND_ENUM_CONSTANT(TEXTURE_SHARP);
	BIND_ENUM_CONSTANT(TEXTURE_PLASMA);
	BIND_ENUM_CONSTANT(TEXTURE_FILAMENTS);
	BIND_ENUM_CONSTANT(TEXTURE_PULSES);
	BIND_ENUM_CONSTANT(TEXTURE_FRAYED);
	BIND_ENUM_CONSTANT(COLOR_CUSTOM);
	BIND_ENUM_CONSTANT(COLOR_BLUE);
	BIND_ENUM_CONSTANT(COLOR_RED);
	BIND_ENUM_CONSTANT(COLOR_GREEN);
	BIND_ENUM_CONSTANT(COLOR_PURPLE);
	BIND_ENUM_CONSTANT(COLOR_GOLD);
	BIND_ENUM_CONSTANT(COLOR_CYAN);
	BIND_ENUM_CONSTANT(COLOR_ORANGE);
	BIND_ENUM_CONSTANT(COLOR_PINK);
	BIND_ENUM_CONSTANT(COLOR_WHITE);
	BIND_ENUM_CONSTANT(SHAPE_CUSTOM);
	BIND_ENUM_CONSTANT(SHAPE_STORM);
	BIND_ENUM_CONSTANT(SHAPE_TESLA);
	BIND_ENUM_CONSTANT(SHAPE_PLASMA);
	BIND_ENUM_CONSTANT(SHAPE_WHIP);
	BIND_ENUM_CONSTANT(SHAPE_STATIC);
	BIND_ENUM_CONSTANT(SHAPE_ZAP);
}

} // namespace BlastBullets2D
