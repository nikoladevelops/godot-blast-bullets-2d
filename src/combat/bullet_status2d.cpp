#include "combat/bullet_status2d.hpp"

#include "combat/bullet_explosion2d.hpp"
#include "combat/status_presets2d.hpp"
#include "combat/status_shader2d.hpp"
#include "core/fingerprint2d.hpp"
#include "core/property_table2d.hpp"
#include "data/bullet_split_data2d.hpp"
#include "look/look_presets2d.hpp"

#include <algorithm>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

BulletStatus2D::BulletStatus2D() {}
BulletStatus2D::~BulletStatus2D() {}

String status_surface_hint2d() {
	String hint;
#define STATUS_SURFACE(constant, id, name) hint += vformat("%s%s:%d", hint.is_empty() ? "" : ",", name, id);
#include "combat/status_surfaces2d.inc"
#undef STATUS_SURFACE
	return hint;
}

void BulletStatus2D::on_setting_changed(bool gates) {
	++serial;
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void BulletStatus2D::set_status_name(const StringName &value) {
	if (assign_if_changed2d(settings.status_name, value)) {
		on_setting_changed(false);
	}
}

void BulletStatus2D::set_ends_statuses(const PackedStringArray &value) {
	if (assign_if_changed2d(settings.ends_statuses, value)) {
		on_setting_changed(false);
	}
}

void BulletStatus2D::set_surface_shader(const Ref<ShaderInclude> &value) {
	const Ref<ShaderInclude> old = settings.surface_shader; // the last holder lets go at the end
	if (assign_if_changed2d(settings.surface_shader, value)) {
		on_setting_changed(false);
	}
}

void BulletStatus2D::set_bursts(const TypedArray<LookBurst2D> &value) {
	const TypedArray<LookBurst2D> old = settings.bursts;
	settings.bursts = value;
	on_setting_changed(false);
}

Ref<BulletExplosion2D> BulletStatus2D::get_end_explosion() const {
	return settings.end_explosion;
}

void BulletStatus2D::set_end_explosion(const Ref<BulletExplosion2D> &value) {
	const Ref<BulletExplosion2D> old = settings.end_explosion;
	if (assign_if_changed2d(settings.end_explosion, value)) {
		on_setting_changed(false);
	}
}

Ref<BulletExplosion2D> BulletStatus2D::get_death_explosion() const {
	return settings.death_explosion;
}

void BulletStatus2D::set_death_explosion(const Ref<BulletExplosion2D> &value) {
	const Ref<BulletExplosion2D> old = settings.death_explosion;
	if (assign_if_changed2d(settings.death_explosion, value)) {
		on_setting_changed(false);
	}
}

Ref<BulletSplitData2D> BulletStatus2D::get_bullet_split() const {
	return settings.bullet_split;
}

void BulletStatus2D::set_bullet_split(const Ref<BulletSplitData2D> &value) {
	const Ref<BulletSplitData2D> old = settings.bullet_split;
	if (assign_if_changed2d(settings.bullet_split, value)) {
		on_setting_changed(false);
	}
}

uint64_t BulletStatus2D::fingerprint(const Settings &of) {
	Fingerprint2D print;
#define PROPERTY_TABLE "combat/status_properties2d.inc"
#define PROPERTY_FIELD(name) of.name
#include "core/property_table_fingerprint2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
	print.add(String(of.status_name));
	for (int64_t i = 0; i < of.ends_statuses.size(); ++i) {
		print.add(of.ends_statuses[i]);
	}
	print.add(of.surface_shader.is_valid() ? of.surface_shader->get_instance_id() : 0);
	print.add(LookPresets2D::fingerprint(TypedArray<LookLayer2D>(), of.bursts, false));
	print.add(of.end_explosion.is_valid() ? BulletExplosion2D::fingerprint(of.end_explosion->read()) : 0);
	print.add(of.death_explosion.is_valid() ? BulletExplosion2D::fingerprint(of.death_explosion->read()) : 0);
	print.add(of.bullet_split.is_valid() ? of.bullet_split->get_instance_id() : 0);
	return print.value;
}

#define PROPERTY_CLASS BulletStatus2D
#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "combat/status_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void BulletStatus2D::apply_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		if (preset != PRESET_CUSTOM) {
			UtilityFunctions::push_error("BulletStatus2D.apply_preset: unknown preset, keeping the old status.");
		}
		return;
	}
	const Settings old = settings; // the last holder of a part lets go at the end
	settings = StatusPresets2D::make(preset);
	on_setting_changed(true);
}

BulletStatus2D::Preset BulletStatus2D::get_matching_preset() const {
	static uint64_t known[PRESET_COUNT] = {};
	if (known[PRESET_COUNT - 1] == 0) {
		for (int p = PRESET_CUSTOM + 1; p < PRESET_COUNT; ++p) {
			known[p] = fingerprint(StatusPresets2D::make(p));
		}
	}
	const uint64_t *found = std::find(std::begin(known) + 1, std::end(known), fingerprint(settings));
	return found == std::end(known) ? PRESET_CUSTOM : (Preset)(found - std::begin(known));
}

Ref<BulletStatus2D> BulletStatus2D::create_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		UtilityFunctions::push_error(vformat("BulletStatus2D.create_preset: preset must be between 1 and %d, nothing created.", PRESET_COUNT - 1));
		return Ref<BulletStatus2D>();
	}
	Ref<BulletStatus2D> made;
	made.instantiate();
	made->apply_preset(preset);
	return made;
}

PackedStringArray BulletStatus2D::get_preset_names() {
	PackedStringArray names;
	for (int p = 0; p < PRESET_COUNT; ++p) {
		names.push_back(StatusPresets2D::name_of(p));
	}
	return names;
}

void BulletStatus2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool painted = settings.surface != SURFACE_NONE;
	const bool hidden = (name == "max_stacks" && settings.stacking != STACKING_ADD_STACK) ||
			(name == "surface_shader" && settings.surface != SURFACE_OWN_SHADER) ||
			(name == "bullet_split" && settings.bullet_end != BULLET_END_SPLIT) ||
			(!painted && (name == "surface_color" || name == "surface_second_color" || name == "surface_strength" || name == "surface_cover" || name == "surface_glow" || name == "surface_size" || name == "surface_speed" || name == "bullet_shell_scale"));
	if (hidden) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void BulletStatus2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("apply_preset", "preset"), &BulletStatus2D::apply_preset);
	ClassDB::bind_method(D_METHOD("get_matching_preset"), &BulletStatus2D::get_matching_preset);
	ClassDB::bind_static_method("BulletStatus2D", D_METHOD("create_preset", "preset"), &BulletStatus2D::create_preset);
	ClassDB::bind_static_method("BulletStatus2D", D_METHOD("debug_get_shader_include"), &status_include_code2d);
	ClassDB::bind_static_method("BulletStatus2D", D_METHOD("get_preset_names"), &BulletStatus2D::get_preset_names);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, StatusPresets2D::menu_hint(), PROPERTY_USAGE_EDITOR), "apply_preset", "get_matching_preset");
#include "core/property_table_binds2d.inc"

	for (int p = 0; p < PRESET_COUNT; ++p) {
		ClassDB::bind_integer_constant("BulletStatus2D", "Preset", StatusPresets2D::constant_of(p), p);
	}
#define STATUS_SURFACE(constant, id, name) BIND_ENUM_CONSTANT(SURFACE_##constant);
#include "combat/status_surfaces2d.inc"
#undef STATUS_SURFACE
	BIND_ENUM_CONSTANT(STACKING_START_AGAIN);
	BIND_ENUM_CONSTANT(STACKING_ADD_TIME);
	BIND_ENUM_CONSTANT(STACKING_ADD_STACK);
	BIND_ENUM_CONSTANT(BULLET_END_FLY_ON);
	BIND_ENUM_CONSTANT(BULLET_END_DESTROY);
	BIND_ENUM_CONSTANT(BULLET_END_SPLIT);
}
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
