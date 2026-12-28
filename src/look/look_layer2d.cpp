#include "look/look_layer2d.hpp"

#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"

#include <godot_cpp/core/math.hpp>

#include <cmath>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr LookPictureInfo2D PICTURES[] = {
#define LOOK_PICTURE(constant, id, name, source, tile) { name, LookPictureInfo2D::source, tile },
#include "look/look_pictures2d.inc"
#undef LOOK_PICTURE
};
static_assert(std::size(PICTURES) == (size_t)LookLayer2D::LAST_PICTURE + 1, "look/look_pictures2d.inc: ids without gaps, in order");

// The shader's clock of a bullet starts again after this long
// (look/look_shader2d.cpp): what repeats must fit into it a whole number of
// times, or it would jump there. A slow rate never rounds to a standstill.
double whole_rate(double per_second) {
	const double turns = per_second * LOOK_CLOCK_SEC2D;
	const double whole = std::round(turns);
	return (whole == 0.0 && turns != 0.0 ? (turns > 0.0 ? 1.0 : -1.0) : whole) / LOOK_CLOCK_SEC2D;
}

float whole_turns(double degrees_per_second) {
	return (float)(whole_rate(degrees_per_second / 360.0) * Math::TAU);
}

float radians(double degrees) {
	return (float)Math::deg_to_rad(degrees);
}

} // namespace

const LookPictureInfo2D &look_picture_info2d(int picture) {
	return PICTURES[picture];
}

String look_picture_hint2d() {
	String hint;
	for (size_t i = 0; i < std::size(PICTURES); ++i) {
		hint += vformat("%s%s:%d", i == 0 ? "" : ",", PICTURES[i].name, (int64_t)i);
	}
	return hint;
}

// ---- What every layer has ------------------------------------------------------------

LookLayer2D::~LookLayer2D() {}

void LookLayer2D::on_setting_changed(bool gates) {
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void LookLayer2D::on_part_changed() {
	emit_changed();
}

// `old_value` is the caller's copy: it drops after this, when everything is
// written (a script's own resource may run code then).
void LookLayer2D::swap_watched(Ref<Resource> old_value, const Ref<Resource> &new_value) {
	const Callable watch = callable_mp_safe(this, &LookLayer2D::on_part_changed);
	const StringName changed("changed");
	if (old_value.is_valid() && old_value->is_connected(changed, watch)) {
		old_value->disconnect(changed, watch);
	}
	if (new_value.is_valid() && !new_value->is_connected(changed, watch)) {
		new_value->connect(changed, watch);
	}
}

void LookLayer2D::set_enabled(bool value) {
	if (assign_if_changed2d(enabled, value)) {
		on_setting_changed(false);
	}
}

void LookLayer2D::set_gradient(const Ref<Gradient> &value) {
	const Ref<Gradient> old = gradient;
	if (assign_if_changed2d(gradient, value)) {
		swap_watched(old, value);
		on_setting_changed(false);
	}
}

void LookLayer2D::set_brightness(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error(get_class() + ": brightness must be a finite number >= 0, keeping the old value.");
	} else if (assign_if_changed2d(brightness, value)) {
		on_setting_changed(false);
	}
}

void LookLayer2D::set_glow(double value) {
	if (!Math::is_finite(value) || value < 0.0 || value > 1.0) {
		UtilityFunctions::push_error(get_class() + ": glow must be between 0 (covers what is behind) and 1 (adds light), keeping the old value.");
	} else if (assign_if_changed2d(glow, value)) {
		on_setting_changed(false);
	}
}

void LookLayer2D::set_keep_colors(bool value) {
	if (assign_if_changed2d(keep_colors, value)) {
		on_setting_changed(false);
	}
}

void LookLayer2D::set_hue_random_degrees(double value) {
	if (!Math::is_finite(value) || value < 0.0 || value > 360.0) {
		UtilityFunctions::push_error(get_class() + ": hue_random_degrees must be between 0 and 360, keeping the old value.");
	} else if (assign_if_changed2d(hue_random_degrees, value)) {
		on_setting_changed(false);
	}
}

void LookLayer2D::set_shader(const Ref<ShaderInclude> &value) {
	const Ref<ShaderInclude> old = shader;
	if (assign_if_changed2d(shader, value)) {
		swap_watched(old, value);
		on_setting_changed(false);
	}
}

void LookLayer2D::_validate_property(PropertyInfo &property) const {
	if (property.name == StringName("shader") && !draws_own_shader()) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void LookLayer2D::plan(LookLayerPlan2D &r_plan) const {
	r_plan.gradient = gradient;
	r_plan.shader = draws_own_shader() ? shader : Ref<ShaderInclude>();
	r_plan.keep_colors = keep_colors;
	r_plan.v[LOOK_ROW_LIGHT][0] = (float)brightness;
	r_plan.v[LOOK_ROW_LIGHT][1] = (float)glow;
	r_plan.v[LOOK_ROW_LIGHT][2] = radians(hue_random_degrees);
}

void LookLayer2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_enabled"), &LookLayer2D::get_enabled);
	ClassDB::bind_method(D_METHOD("set_enabled", "value"), &LookLayer2D::set_enabled);
	ClassDB::bind_method(D_METHOD("get_gradient"), &LookLayer2D::get_gradient);
	ClassDB::bind_method(D_METHOD("set_gradient", "value"), &LookLayer2D::set_gradient);
	ClassDB::bind_method(D_METHOD("get_brightness"), &LookLayer2D::get_brightness);
	ClassDB::bind_method(D_METHOD("set_brightness", "value"), &LookLayer2D::set_brightness);
	ClassDB::bind_method(D_METHOD("get_glow"), &LookLayer2D::get_glow);
	ClassDB::bind_method(D_METHOD("set_glow", "value"), &LookLayer2D::set_glow);
	ClassDB::bind_method(D_METHOD("get_hue_random_degrees"), &LookLayer2D::get_hue_random_degrees);
	ClassDB::bind_method(D_METHOD("set_hue_random_degrees", "value"), &LookLayer2D::set_hue_random_degrees);
	ClassDB::bind_method(D_METHOD("get_keep_colors"), &LookLayer2D::get_keep_colors);
	ClassDB::bind_method(D_METHOD("set_keep_colors", "value"), &LookLayer2D::set_keep_colors);
	ClassDB::bind_method(D_METHOD("get_shader"), &LookLayer2D::get_shader);
	ClassDB::bind_method(D_METHOD("set_shader", "value"), &LookLayer2D::set_shader);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "gradient", PROPERTY_HINT_RESOURCE_TYPE, "Gradient"), "set_gradient", "get_gradient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brightness", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_brightness", "get_brightness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "glow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_glow", "get_glow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hue_random_degrees", PROPERTY_HINT_RANGE, "0,360,1,suffix:deg"), "set_hue_random_degrees", "get_hue_random_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_colors"), "set_keep_colors", "get_keep_colors");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shader", PROPERTY_HINT_RESOURCE_TYPE, "ShaderInclude"), "set_shader", "get_shader");

#define LOOK_PICTURE(constant, id, name, source, tile) BIND_ENUM_CONSTANT(PICTURE_##constant);
#include "look/look_pictures2d.inc"
#undef LOOK_PICTURE
	BIND_ENUM_CONSTANT(FACING_RANDOM);
	BIND_ENUM_CONSTANT(FACING_FLIGHT);
	BIND_ENUM_CONSTANT(FACING_OUTWARD);
	BIND_ENUM_CONSTANT(FACING_MOTION);
	BIND_ENUM_CONSTANT(FACING_UPRIGHT);
}

#define PROPERTY_FIELD(name) name
#define LOOK_FACING_HINT "Random:0,Flight:1,Outward:2,Motion:3,Upright:4"
// A texture property and its gate: shown while the picture is the layer's own.
#define LOOK_TEXTURE_SETTER(Class)                                           \
	void Class::set_texture(const Ref<Texture2D> &value) {                   \
		const Ref<Texture2D> old = texture;                                  \
		if (assign_if_changed2d(texture, value)) {                           \
			swap_watched(old, value);                                        \
			on_setting_changed(false);                                       \
		}                                                                    \
	}                                                                        \
	void Class::_validate_property(PropertyInfo &property) const {           \
		const String name = property.name;                                   \
		if (picture != PICTURE_OWN_TEXTURE && name.begins_with("texture")) { \
			property.usage &= ~PROPERTY_USAGE_EDITOR;                        \
		}                                                                    \
	}
#define LOOK_VECTOR_SETTER(Class, name)                                 \
	void Class::set_##name(const Vector2 &value) {                      \
		if (!value.is_finite()) {                                       \
			reject_property2d<Class>(#name, "must be a finite vector"); \
		} else if (assign_if_changed2d(name, value)) {                  \
			on_setting_changed(false);                                  \
		}                                                               \
	}

// ---- LookBody2D ----------------------------------------------------------------------

#define PROPERTY_CLASS LookBody2D
#define PROPERTY_TABLE "look/look_body_properties2d.inc"
#include "core/property_table_accessors2d.inc"
LOOK_TEXTURE_SETTER(LookBody2D)
LOOK_VECTOR_SETTER(LookBody2D, offset)

void LookBody2D::set_mesh(const Ref<Mesh> &value) {
	const Ref<Mesh> old = mesh;
	if (assign_if_changed2d(mesh, value)) {
		swap_watched(old, value);
		on_setting_changed(false);
	}
}

void LookBody2D::plan(LookLayerPlan2D &r_plan) const {
	LookLayer2D::plan(r_plan);
	r_plan.kind = LookLayerPlan2D::BODY;
	r_plan.picture = picture;
	r_plan.quads = 1;
	r_plan.texture = texture;
	r_plan.mesh = mesh;
	r_plan.v[LOOK_ROW_LIGHT][3] = (float)whole_rate(animation_speed);
	float *own = r_plan.v[LOOK_ROW_SIZE];
	own[0] = (float)size;
	own[1] = (float)stretch;
	own[2] = radians(rotation_degrees);
	own[3] = whole_turns(spin_degrees);
	float *rest = r_plan.v[LOOK_ROW_OWN];
	rest[0] = (float)offset.x;
	rest[1] = (float)offset.y;
	rest[2] = (float)pulse;
	rest[3] = (float)(whole_rate(pulse_speed) * Math::TAU);
	r_plan.v[LOOK_ROW_LIFE][0] = upright ? 1.0f : 0.0f;
}

void LookBody2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

// ---- LookTail2D ----------------------------------------------------------------------

#define PROPERTY_CLASS LookTail2D
#define PROPERTY_TABLE "look/look_tail_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void LookTail2D::plan(LookLayerPlan2D &r_plan) const {
	LookLayer2D::plan(r_plan);
	r_plan.kind = LookLayerPlan2D::TAIL;
	r_plan.picture = shader.is_valid() ? PICTURE_OWN_SHADER : PICTURE_SOFT;
	r_plan.quads = pieces;
	r_plan.v[LOOK_ROW_LIGHT][3] = (float)whole_rate(flow_speed);
	float *own = r_plan.v[LOOK_ROW_SIZE];
	own[0] = (float)length;
	own[1] = (float)width;
	own[2] = (float)end_width;
	own[3] = (float)fraying;
	float *rest = r_plan.v[LOOK_ROW_OWN];
	rest[0] = (float)jaggedness;
	rest[1] = (float)wave;
	rest[2] = (float)(wave_count * Math::TAU);
	rest[3] = (float)(whole_rate(wave_speed) * Math::TAU);
	r_plan.v[LOOK_ROW_MORE][0] = radians(wave_phase_degrees);
}

void LookTail2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

// ---- LookParticles2D -----------------------------------------------------------------

#define PROPERTY_CLASS LookParticles2D
#define PROPERTY_TABLE "look/look_particles_properties2d.inc"
#include "core/property_table_accessors2d.inc"
LOOK_TEXTURE_SETTER(LookParticles2D)
LOOK_VECTOR_SETTER(LookParticles2D, pull)

void LookParticles2D::plan(LookLayerPlan2D &r_plan) const {
	LookLayer2D::plan(r_plan);
	r_plan.kind = LookLayerPlan2D::PARTICLES;
	r_plan.picture = picture;
	r_plan.quads = count;
	r_plan.texture = texture;
	r_plan.v[LOOK_ROW_LIGHT][3] = picture == PICTURE_OWN_SHADER ? 1.0f : 0.5f; // own code reads seconds
	float *own = r_plan.v[LOOK_ROW_SIZE];
	own[0] = (float)size;
	own[1] = (float)end_size;
	own[2] = (float)size_random;
	own[3] = (float)stretch;
	float *way = r_plan.v[LOOK_ROW_OWN];
	way[0] = (float)area;
	way[1] = (float)speed;
	way[2] = radians(direction_degrees);
	way[3] = radians(spread_degrees);
	float *more = r_plan.v[LOOK_ROW_MORE];
	more[0] = (float)pull.x;
	more[1] = (float)pull.y;
	more[2] = (float)drag;
	more[3] = (float)follow;
	float *turn = r_plan.v[LOOK_ROW_TURN];
	turn[0] = radians(swirl_degrees);
	turn[1] = radians(spin_degrees);
	turn[2] = (float)facing;
	turn[3] = (float)fade_in;
	float *life = r_plan.v[LOOK_ROW_LIFE];
	life[0] = (float)Math::max(1.0, std::round(LOOK_CLOCK_SEC2D / life_sec));
	life[1] = (float)texture_columns;
	life[2] = (float)texture_rows;
}

void LookParticles2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

// ---- LookSatellites2D ----------------------------------------------------------------

#define PROPERTY_CLASS LookSatellites2D
#define PROPERTY_TABLE "look/look_satellites_properties2d.inc"
#include "core/property_table_accessors2d.inc"
LOOK_TEXTURE_SETTER(LookSatellites2D)

void LookSatellites2D::plan(LookLayerPlan2D &r_plan) const {
	LookLayer2D::plan(r_plan);
	r_plan.kind = LookLayerPlan2D::SATELLITES;
	r_plan.picture = picture;
	r_plan.quads = count;
	r_plan.texture = texture;
	r_plan.v[LOOK_ROW_LIGHT][3] = (float)whole_rate(animation_speed);
	float *own = r_plan.v[LOOK_ROW_SIZE];
	own[0] = (float)size;
	own[1] = (float)size_random;
	own[2] = (float)stretch;
	own[3] = whole_turns(spin_degrees);
	float *way = r_plan.v[LOOK_ROW_OWN];
	way[0] = (float)radius;
	way[1] = (float)radius_random;
	way[2] = whole_turns(orbit_degrees);
	way[3] = (float)Math::cos(Math::deg_to_rad(tilt_degrees));
	float *more = r_plan.v[LOOK_ROW_MORE];
	more[0] = (float)breathing;
	more[1] = (float)(whole_rate(breathing_speed) * Math::TAU);
	r_plan.v[LOOK_ROW_TURN][2] = (float)facing;
}

void LookSatellites2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
