#include "look/laser_body_look2d.hpp"

#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

namespace {

using Look = LaserBodyLook2D;

struct PresetRow {
	const char *name;
	const char *constant;
	LaserBodySettings2D settings;
};

// Edge, middle and core, then what a preset changes about Neon.
template <typename F>
LaserBodySettings2D made(const Color &edge, const Color &color, const Color &core, F &&change) {
	LaserBodySettings2D s;
	s.edge_color = edge;
	s.color = color;
	s.core_color = core;
	change(s);
	return s;
}

void set_pattern(LaserBodySettings2D &s, Look::Pattern pattern, double strength, double length, double speed) {
	s.pattern = pattern;
	s.pattern_strength = strength;
	s.pattern_length = length;
	s.pattern_speed = speed;
}

// Clouds and liquids cover what is behind them.
void cover(LaserBodySettings2D &s, double brightness) {
	s.blend = Look::BLEND_MIX;
	s.brightness = brightness;
	s.muzzle_flare = 0.0;
	s.tip_flare = 0.0;
}

// By id. Custom is never applied.
const std::vector<PresetRow> &presets() {
	static const std::vector<PresetRow> rows = {
		{ "Custom", "PRESET_CUSTOM", LaserBodySettings2D() },
		{ "Neon", "PRESET_NEON", LaserBodySettings2D() },
		{ "Flame Jet", "PRESET_FLAME_JET", made(Color(0.75f, 0.06f, 0.0f), Color(1.0f, 0.42f, 0.05f), Color(1.0f, 0.93f, 0.6f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_FLAMES, 0.85, 3.0, 9.0);
			 s.brightness = 1.15;
			 s.width_scale = 3.4;
			 s.core_size = 0.05;
			 s.softness = 1.1;
			 s.wobble = 0.5;
			 s.muzzle_width = 0.3;
			 s.tip_width = 1.35;
			 s.muzzle_flare = 0.5;
			 s.tip_flare = 1.1;
		 }) },
		{ "Freeze Ray", "PRESET_FREEZE_RAY", made(Color(0.08f, 0.35f, 0.9f), Color(0.45f, 0.85f, 1.0f), Color(1.0f, 1.0f, 1.0f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_CRYSTAL, 0.8, 5.0, 2.0);
			 s.width_scale = 2.6;
			 s.core_size = 0.18;
			 s.softness = 1.2;
			 s.muzzle_flare = 1.4;
			 s.tip_flare = 1.7;
		 }) },
		{ "Frost Breath", "PRESET_FROST_BREATH", made(Color(0.35f, 0.65f, 1.0f, 0.7f), Color(0.7f, 0.92f, 1.0f, 0.85f), Color(1.0f, 1.0f, 1.0f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_CLOUD, 0.9, 3.0, 5.0);
			 s.width_scale = 3.8;
			 s.core_size = 0.0;
			 s.softness = 0.9;
			 s.wobble = 0.5;
			 s.muzzle_width = 0.25;
			 s.tip_width = 1.5;
		 }) },
		{ "Poison Spray", "PRESET_POISON_SPRAY", made(Color(0.12f, 0.4f, 0.03f, 0.75f), Color(0.42f, 0.85f, 0.12f, 0.9f), Color(0.85f, 1.0f, 0.45f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_CLOUD, 0.85, 2.6, 4.0);
			 s.width_scale = 3.6;
			 s.core_size = 0.0;
			 s.softness = 0.9;
			 s.wobble = 0.6;
			 s.muzzle_width = 0.3;
			 s.tip_width = 1.4;
		 }) },
		{ "Acid", "PRESET_ACID", made(Color(0.15f, 0.55f, 0.02f), Color(0.6f, 1.0f, 0.1f), Color(0.97f, 1.0f, 0.7f), [](LaserBodySettings2D &s) {
			 cover(s, 1.15);
			 set_pattern(s, Look::PATTERN_BUBBLES, 0.8, 4.0, 5.0);
			 s.width_scale = 2.0;
			 s.core_size = 0.45;
			 s.softness = 0.7;
			 s.wobble = 0.35;
			 s.tip_flare = 1.4;
		 }) },
		{ "Water Jet", "PRESET_WATER_JET", made(Color(0.02f, 0.2f, 0.65f, 0.85f), Color(0.15f, 0.55f, 0.95f, 0.95f), Color(0.92f, 1.0f, 1.0f), [](LaserBodySettings2D &s) {
			 cover(s, 1.05);
			 set_pattern(s, Look::PATTERN_LIQUID, 0.85, 4.0, 11.0);
			 s.width_scale = 1.9;
			 s.core_size = 0.55;
			 s.softness = 0.6;
			 s.wobble = 0.3;
			 s.muzzle_width = 0.75;
			 s.tip_width = 1.15;
			 s.tip_flare = 1.5;
		 }) },
		{ "Plasma", "PRESET_PLASMA", made(Color(0.35f, 0.0f, 0.85f), Color(0.85f, 0.2f, 1.0f), Color(1.0f, 0.92f, 1.0f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_PLASMA, 0.85, 4.0, 5.0);
			 s.brightness = 1.15;
			 s.width_scale = 3.2;
			 s.wobble = 0.35;
			 s.pulse_rate = 5.0;
			 s.pulse_strength = 0.15;
		 }) },
		{ "Arcane", "PRESET_ARCANE", made(Color(0.2f, 0.05f, 0.8f), Color(0.55f, 0.35f, 1.0f), Color(1.0f, 0.95f, 1.0f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_HELIX, 0.75, 6.0, 7.0);
			 s.brightness = 1.15;
			 s.width_scale = 3.4;
			 s.core_size = 0.05;
			 s.softness = 2.2;
		 }) },
		{ "Holy", "PRESET_HOLY", made(Color(0.95f, 0.45f, 0.05f), Color(1.0f, 0.78f, 0.3f), Color(1.0f, 1.0f, 0.92f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_LIQUID, 0.55, 10.0, 4.0);
			 s.brightness = 1.1;
			 s.width_scale = 3.4;
			 s.core_size = 0.05;
			 s.muzzle_flare = 1.8;
			 s.tip_flare = 1.8;
			 s.pulse_rate = 1.5;
			 s.pulse_strength = 0.12;
		 }) },
		{ "Shadow", "PRESET_SHADOW", made(Color(0.1f, 0.0f, 0.2f, 0.8f), Color(0.16f, 0.02f, 0.3f, 0.95f), Color(0.62f, 0.25f, 0.95f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_FLAMES, 0.8, 3.5, 5.0);
			 s.width_scale = 3.0;
			 s.core_size = 0.1;
			 s.softness = 0.9;
			 s.wobble = 0.5;
			 s.tip_flare = 1.2;
		 }) },
		{ "Void", "PRESET_VOID", made(Color(0.55f, 0.15f, 1.0f, 0.9f), Color(0.12f, 0.0f, 0.25f), Color(0.0f, 0.0f, 0.02f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_PLASMA, 0.35, 5.0, 3.0);
			 s.width_scale = 2.6;
			 s.core_size = 0.5;
			 s.softness = 0.8;
			 s.wobble = 0.35;
			 s.muzzle_flare = 1.3;
			 s.tip_flare = 1.5;
		 }) },
		{ "Blood", "PRESET_BLOOD", made(Color(0.3f, 0.0f, 0.01f, 0.9f), Color(0.72f, 0.02f, 0.04f), Color(1.0f, 0.45f, 0.4f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_LIQUID, 0.8, 5.0, 6.0);
			 s.width_scale = 1.9;
			 s.core_size = 0.45;
			 s.softness = 0.7;
			 s.wobble = 0.5;
			 s.tip_flare = 1.3;
		 }) },
		{ "Nature", "PRESET_NATURE", made(Color(0.05f, 0.4f, 0.08f), Color(0.3f, 0.9f, 0.25f), Color(0.95f, 1.0f, 0.7f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_HELIX, 0.65, 8.0, 3.0);
			 s.width_scale = 3.0;
			 s.core_size = 0.08;
			 s.softness = 1.8;
			 s.wobble = 0.25;
		 }) },
		{ "Smoke", "PRESET_SMOKE", made(Color(0.12f, 0.12f, 0.13f, 0.6f), Color(0.34f, 0.34f, 0.36f, 0.8f), Color(0.72f, 0.72f, 0.74f, 0.9f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_CLOUD, 0.95, 2.4, 2.5);
			 s.width_scale = 3.8;
			 s.core_size = 0.0;
			 s.softness = 0.85;
			 s.wobble = 0.7;
			 s.muzzle_width = 0.35;
			 s.tip_width = 1.7;
		 }) },
		{ "Steam", "PRESET_STEAM", made(Color(0.75f, 0.8f, 0.85f, 0.35f), Color(0.9f, 0.94f, 0.97f, 0.6f), Color(1.0f, 1.0f, 1.0f, 0.85f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_CLOUD, 0.9, 3.4, 10.0);
			 s.width_scale = 3.4;
			 s.core_size = 0.0;
			 s.softness = 1.0;
			 s.wobble = 0.5;
			 s.muzzle_width = 0.2;
			 s.tip_width = 1.7;
		 }) },
		{ "Sand", "PRESET_SAND", made(Color(0.5f, 0.32f, 0.12f, 0.75f), Color(0.86f, 0.66f, 0.33f, 0.9f), Color(1.0f, 0.93f, 0.7f), [](LaserBodySettings2D &s) {
			 cover(s, 1.0);
			 set_pattern(s, Look::PATTERN_CLOUD, 0.95, 1.4, 9.0);
			 s.width_scale = 3.2;
			 s.core_size = 0.05;
			 s.softness = 0.9;
			 s.wobble = 0.4;
			 s.muzzle_width = 0.4;
			 s.tip_width = 1.4;
		 }) },
		{ "Magma", "PRESET_MAGMA", made(Color(0.22f, 0.03f, 0.0f), Color(1.0f, 0.25f, 0.02f), Color(1.0f, 0.9f, 0.4f), [](LaserBodySettings2D &s) {
			 cover(s, 1.4);
			 set_pattern(s, Look::PATTERN_PLASMA, 0.8, 3.5, 2.5);
			 s.width_scale = 2.2;
			 s.core_size = 0.45;
			 s.softness = 0.6;
			 s.wobble = 0.5;
			 s.tip_flare = 1.4;
		 }) },
		{ "Sun", "PRESET_SUN", made(Color(1.0f, 0.3f, 0.0f), Color(1.0f, 0.72f, 0.1f), Color(1.0f, 1.0f, 0.85f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_FLAMES, 0.6, 4.0, 5.0);
			 s.brightness = 1.2;
			 s.width_scale = 3.6;
			 s.core_size = 0.1;
			 s.wobble = 0.3;
			 s.muzzle_flare = 1.6;
			 s.tip_flare = 1.6;
		 }) },
		{ "Sound Wave", "PRESET_SOUND_WAVE", made(Color(0.1f, 0.5f, 0.9f, 0.8f), Color(0.55f, 0.85f, 1.0f, 0.9f), Color(1.0f, 1.0f, 1.0f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_RINGS, 0.95, 0.8, 10.0);
			 s.width_scale = 3.0;
			 s.core_size = 0.55;
			 s.softness = 0.6;
			 s.muzzle_width = 0.35;
			 s.tip_width = 1.4;
			 s.muzzle_flare = 0.0;
			 s.tip_flare = 0.0;
		 }) },
		{ "Data Stream", "PRESET_DATA_STREAM", made(Color(0.0f, 0.4f, 0.2f), Color(0.1f, 1.0f, 0.5f), Color(0.9f, 1.0f, 0.95f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_DASHES, 0.9, 2.5, 8.0);
			 s.width_scale = 2.2;
			 s.core_size = 0.7;
			 s.softness = 0.6;
			 s.round_ends = false;
			 s.muzzle_flare = 0.0;
			 s.tip_flare = 1.4;
		 }) },
		{ "Rainbow", "PRESET_RAINBOW", made(Color(1.0f, 0.1f, 0.2f), Color(1.0f, 0.25f, 0.25f), Color(1.0f, 0.95f, 0.95f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_LIQUID, 0.3, 6.0, 5.0);
			 s.brightness = 1.3;
			 s.width_scale = 3.0;
			 s.core_size = 0.25;
			 s.hue_along_degrees = 14.0;
			 s.hue_cycle_degrees = -180.0;
		 }) },
		{ "Soul Fire", "PRESET_SOUL_FIRE", made(Color(0.0f, 0.3f, 0.35f), Color(0.1f, 0.9f, 0.75f), Color(0.9f, 1.0f, 0.95f), [](LaserBodySettings2D &s) {
			 set_pattern(s, Look::PATTERN_FLAMES, 0.85, 3.4, 7.0);
			 s.brightness = 1.15;
			 s.width_scale = 3.2;
			 s.core_size = 0.05;
			 s.softness = 1.1;
			 s.wobble = 0.5;
			 s.muzzle_width = 0.35;
			 s.tip_width = 1.25;
			 s.muzzle_flare = 0.6;
			 s.tip_flare = 1.0;
		 }) },
	};
	return rows;
}

bool same(const LaserBodySettings2D &a, const LaserBodySettings2D &b) {
#define ROW_GROUP(title)
#define ROW_ENUM(name, Enum, last_id, hint, gates) &&a.name == b.name
#define ROW_BOOL(name, gates) &&a.name == b.name
#define ROW_REAL(name, hint, ok, text) &&a.name == b.name
#define ROW_COLOR(name) &&a.name == b.name
#define ROW_OWN(info, name)
	return true
#include "look/laser_body_look_properties2d.inc"
			;
#include "core/property_table_undef2d.inc"
}

String preset_menu() {
	String menu;
	for (const PresetRow &row : presets()) {
		menu += (menu.is_empty() ? "" : ",") + String(row.name);
	}
	return menu;
}

// Everything the shader is told about time starts over here (laser_body_shader2d.cpp).
constexpr double SHADER_TURN = 64.0;
constexpr int RAMP = 64;
constexpr float MIDDLE = 0.6f; // how hot `color` is; the core color at 1

} // namespace

void LaserBodyLook2D::on_setting_changed(bool gates) {
	material_is_old = true;
	const bool menu_moved = shown_preset >= 0 && shown_preset != (int)get_matching_preset();
	if (menu_moved) {
		shown_preset = -1; // the inspector reads it again
	}
	if (menu_moved || gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void LaserBodyLook2D::on_gradient_changed() {
	on_setting_changed(false);
}

#define PROPERTY_CLASS LaserBodyLook2D
#define PROPERTY_TABLE "look/laser_body_look_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void LaserBodyLook2D::set_gradient(const Ref<Gradient> &value) {
	const Ref<Gradient> old = gradient; // dropped last: a script's own may run code
	if (!assign_if_changed2d(gradient, value)) {
		return;
	}
	const Callable on_changed = callable_mp_safe(this, &LaserBodyLook2D::on_gradient_changed);
	if (old.is_valid() && old->is_connected("changed", on_changed)) {
		old->disconnect("changed", on_changed);
	}
	if (value.is_valid()) {
		value->connect("changed", on_changed);
	}
	on_setting_changed(true);
}

// ---- Presets -----------------------------------------------------------------------

void LaserBodyLook2D::apply_preset(Preset preset) {
	if (preset < PRESET_CUSTOM || preset >= PRESET_COUNT) {
		UtilityFunctions::push_error("LaserBodyLook2D.apply_preset: unknown preset, keeping the old look.");
		return;
	}
	if (preset == PRESET_CUSTOM || get_matching_preset() == preset) {
		return;
	}
	settings = presets()[preset].settings;
	if (gradient.is_valid()) {
		set_gradient(Ref<Gradient>()); // reports the change
	} else {
		on_setting_changed(true);
	}
}

LaserBodyLook2D::Preset LaserBodyLook2D::get_matching_preset() const {
	for (int id = 1; id < PRESET_COUNT && gradient.is_null(); ++id) {
		if (same(settings, presets()[id].settings)) {
			return (Preset)id;
		}
	}
	return PRESET_CUSTOM;
}

LaserBodyLook2D::Preset LaserBodyLook2D::read_menu() const {
	shown_preset = (int)get_matching_preset();
	return (Preset)shown_preset;
}

void LaserBodyLook2D::recolor(const Color &p_color) {
	if (!color_is_finite2d(p_color)) {
		UtilityFunctions::push_error("LaserBodyLook2D.recolor: color must be finite, keeping the old colors.");
		return;
	}
	const Color middle(p_color.r, p_color.g, p_color.b, settings.color.a);
	const Color edge(p_color.r * 0.45f, p_color.g * 0.45f, p_color.b * 0.45f, settings.edge_color.a);
	Color core = middle.lerp(Color(1.0f, 1.0f, 1.0f), 0.8f);
	core.a = settings.core_color.a;
	if (settings.edge_color == edge && settings.color == middle && settings.core_color == core) {
		return;
	}
	settings.edge_color = edge;
	settings.color = middle;
	settings.core_color = core;
	on_setting_changed(false);
}

Ref<LaserBodyLook2D> LaserBodyLook2D::create_preset(Preset preset, const Color &color) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		UtilityFunctions::push_error(vformat("LaserBodyLook2D.create_preset: preset must be between 1 and %d, nothing created.", PRESET_COUNT - 1));
		return Ref<LaserBodyLook2D>();
	}
	Ref<LaserBodyLook2D> look;
	look.instantiate();
	look->apply_preset(preset);
	if (color.a != 0.0f) {
		look->recolor(color);
	}
	return look;
}

PackedStringArray LaserBodyLook2D::get_preset_names() {
	PackedStringArray names;
	for (const PresetRow &row : presets()) {
		names.push_back(row.name);
	}
	return names;
}

// ---- What the beams are drawn with ----------------------------------------------------

Ref<ShaderMaterial> LaserBodyLook2D::material_in_use() {
	if (material.is_null()) {
		library = LookLibrary2D::get();
		material.instantiate();
		material->set_shader_parameter("bb_noise", library->noise());
		material_is_old = true;
	}
	if (material_is_old) {
		paint_material();
	}
	return material;
}

void LaserBodyLook2D::paint_material() {
	material_is_old = false;
	shown_sec = -1.0; // the pulse and the drift follow the settings
	const LaserBodySettings2D &s = settings;
	material->set_shader(library->laser_body_shader(s.pattern, s.blend == BLEND_ADD, s.hue_along_degrees != 0.0 || s.hue_cycle_degrees != 0.0));
	Ref<Image> ramp = Image::create_empty(RAMP, 1, false, Image::FORMAT_RGBA8);
	for (int i = 0; i < RAMP; ++i) {
		const float heat = (float)i / (float)(RAMP - 1);
		Color c = heat < MIDDLE ? s.edge_color.lerp(s.color, heat / MIDDLE) : s.color.lerp(s.core_color, (heat - MIDDLE) / (1.0f - MIDDLE));
		if (gradient.is_valid()) {
			const Color own = gradient->sample(heat);
			c = color_is_finite2d(own) ? own : c;
		}
		ramp->set_pixel(i, 0, c);
	}
	material->set_shader_parameter("bb_ramp", ImageTexture::create_from_image(ramp));
	const auto number = [](double v) { return (float)Math::clamp(v, -1.0e6, 1.0e6); };
	material->set_shader_parameter("bb_shape", Vector4(number(std::min(s.core_size, 0.995)), number(s.softness), number(s.wobble), number(s.brightness)));
	material->set_shader_parameter("bb_flow", Vector4(number(s.pattern_strength), number(1.0 / s.pattern_length), number(Math::deg_to_rad(s.hue_along_degrees)), 0.0f));
}

void LaserBodyLook2D::show_at(double sec) {
	if (material.is_null() || sec == shown_sec) {
		return;
	}
	shown_sec = sec;
	const auto turned = [](double v, double turn) {
		const double r = Math::fposmod(v, turn);
		return Math::is_finite(r) ? (float)r : 0.0f;
	};
	const LaserBodySettings2D &s = settings;
	const double beat = turned(sec * s.pulse_rate, 1.0) * Math::TAU;
	const float pulse = s.pulse_rate > 0.0 ? (float)(1.0 - s.pulse_strength * (0.5 - 0.5 * std::cos(beat))) : 1.0f;
	material->set_shader_parameter("bb_moment", Vector4(turned(sec * s.pattern_speed / s.pattern_length, SHADER_TURN), turned(sec, SHADER_TURN), pulse, turned(Math::deg_to_rad(s.hue_cycle_degrees) * sec, Math::TAU)));
}

// ---- Binding -------------------------------------------------------------------------

void LaserBodyLook2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool covered = gradient.is_valid() && (name == "edge_color" || name == "color" || name == "core_color");
	const bool still = settings.pattern == PATTERN_PLAIN && name == "pattern_strength";
	if (covered || still) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void LaserBodyLook2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("apply_preset", "preset"), &LaserBodyLook2D::apply_preset);
	ClassDB::bind_method(D_METHOD("get_matching_preset"), &LaserBodyLook2D::get_matching_preset);
	ClassDB::bind_method(D_METHOD("get_preset"), &LaserBodyLook2D::read_menu);
	ClassDB::bind_method(D_METHOD("recolor", "color"), &LaserBodyLook2D::recolor);
	ClassDB::bind_static_method("LaserBodyLook2D", D_METHOD("create_preset", "preset", "color"), &LaserBodyLook2D::create_preset, DEFVAL(Color(0.0f, 0.0f, 0.0f, 0.0f)));
	ClassDB::bind_static_method("LaserBodyLook2D", D_METHOD("get_preset_names"), &LaserBodyLook2D::get_preset_names);
	// Editor only (never saved): picking one writes the settings below.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, preset_menu(), PROPERTY_USAGE_EDITOR), "apply_preset", "get_preset");

#include "core/property_table_binds2d.inc"

	BIND_ENUM_CONSTANT(BLEND_ADD);
	BIND_ENUM_CONSTANT(BLEND_MIX);
	BIND_ENUM_CONSTANT(PATTERN_PLAIN);
	BIND_ENUM_CONSTANT(PATTERN_FLAMES);
	BIND_ENUM_CONSTANT(PATTERN_PLASMA);
	BIND_ENUM_CONSTANT(PATTERN_LIQUID);
	BIND_ENUM_CONSTANT(PATTERN_CRYSTAL);
	BIND_ENUM_CONSTANT(PATTERN_RINGS);
	BIND_ENUM_CONSTANT(PATTERN_HELIX);
	BIND_ENUM_CONSTANT(PATTERN_BUBBLES);
	BIND_ENUM_CONSTANT(PATTERN_DASHES);
	BIND_ENUM_CONSTANT(PATTERN_CLOUD);
	for (int p = 0; p < PRESET_COUNT; ++p) {
		ClassDB::bind_integer_constant("LaserBodyLook2D", "Preset", presets()[p].constant, p);
	}
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
