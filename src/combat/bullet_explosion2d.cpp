#include "combat/bullet_explosion2d.hpp"

#include "combat/explosion_presets2d.hpp"
#include "core/fingerprint2d.hpp"
#include "core/property_table2d.hpp"
#include "look/look_presets2d.hpp"

#include <algorithm>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

void BulletExplosion2D::on_setting_changed(bool gates) {
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void BulletExplosion2D::set_bursts(const TypedArray<LookBurst2D> &value) {
	const TypedArray<LookBurst2D> old = settings.bursts; // the last holder lets go at the end
	settings.bursts = value;
	on_setting_changed(false);
}

void BulletExplosion2D::set_collision_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		reject_property2d<BulletExplosion2D>("collision_mask", "must be between 0 and 4294967295 (0 = whatever the one that exploded hits)");
	} else if (assign_if_changed2d(settings.collision_mask, (uint32_t)value)) {
		on_setting_changed(false);
	}
}

void BulletExplosion2D::set_statuses(const TypedArray<BulletStatus2D> &value) {
	const TypedArray<BulletStatus2D> old = settings.statuses;
	settings.statuses = value;
	on_setting_changed(false);
}

void BulletExplosion2D::set_custom_data(const Ref<Resource> &value) {
	const Ref<Resource> old = settings.custom_data;
	if (assign_if_changed2d(settings.custom_data, value)) {
		on_setting_changed(false);
	}
}

void BulletExplosion2D::set_bullet_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		reject_property2d<BulletExplosion2D>("bullet_mask", "must be between 0 and 4294967295 (0 = every bullet)");
	} else if (assign_if_changed2d(settings.bullet_mask, (uint32_t)value)) {
		on_setting_changed(false);
	}
}

void BulletExplosion2D::set_fragments(const Ref<BulletVolleyData2D> &value) {
	const Ref<BulletVolleyData2D> old = settings.fragments;
	if (assign_if_changed2d(settings.fragments, value)) {
		on_setting_changed(true);
	}
}

void BulletExplosion2D::set_sound(const Ref<BulletSoundData2D> &value) {
	const Ref<BulletSoundData2D> old = settings.sound;
	if (assign_if_changed2d(settings.sound, value)) {
		on_setting_changed(false);
	}
}

#define PROPERTY_CLASS BulletExplosion2D
#define PROPERTY_TABLE "combat/explosion_properties2d.inc"

uint64_t BulletExplosion2D::fingerprint(const Settings &of) {
	Fingerprint2D print;
#define PROPERTY_FIELD(name) of.name
#include "core/property_table_fingerprint2d.inc"
#undef PROPERTY_FIELD
	print.add(LookPresets2D::fingerprint(TypedArray<LookLayer2D>(), of.bursts, false));
	print.add(of.collision_mask);
	print.add(of.bullet_mask);
	// Not deeper: a status may explode, and give itself to others that way.
	print.add((int)of.statuses.size());
	for (int64_t i = 0; i < of.statuses.size(); ++i) {
		const BulletStatus2D *status = Object::cast_to<BulletStatus2D>((Object *)of.statuses[i]);
		print.add(status != nullptr ? String(status->get_status_name()) : String());
		print.add(status != nullptr ? status->get_duration_sec() : 0.0);
	}
	print.add(of.fragments.is_valid());
	print.add(of.sound.is_valid());
	return print.value;
}

#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"

void BulletExplosion2D::apply_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		if (preset != PRESET_CUSTOM) {
			UtilityFunctions::push_error("BulletExplosion2D.apply_preset: unknown preset, keeping the old explosion.");
		}
		return;
	}
	const Settings old = settings; // the last holder of a part lets go at the end
	settings = ExplosionPresets2D::make(preset);
	// Whom it hits, what it sounds like and what it carries are the game's.
	settings.collision_mask = old.collision_mask;
	settings.bullet_mask = old.bullet_mask;
	settings.sound = old.sound;
	settings.custom_data = old.custom_data;
	on_setting_changed(true);
}

BulletExplosion2D::Preset BulletExplosion2D::get_matching_preset() const {
	static uint64_t known[PRESET_COUNT] = {};
	if (known[PRESET_COUNT - 1] == 0) {
		for (int p = PRESET_CUSTOM + 1; p < PRESET_COUNT; ++p) {
			known[p] = fingerprint(ExplosionPresets2D::make(p));
		}
	}
	Settings bare = settings;
	bare.collision_mask = 0;
	bare.bullet_mask = 0;
	bare.sound.unref();
	const uint64_t *found = std::find(std::begin(known) + 1, std::end(known), fingerprint(bare));
	return found == std::end(known) ? PRESET_CUSTOM : (Preset)(found - std::begin(known));
}

Ref<BulletExplosion2D> BulletExplosion2D::create_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		UtilityFunctions::push_error(vformat("BulletExplosion2D.create_preset: preset must be between 1 and %d, nothing created.", PRESET_COUNT - 1));
		return Ref<BulletExplosion2D>();
	}
	Ref<BulletExplosion2D> made;
	made.instantiate();
	made->apply_preset(preset);
	return made;
}

PackedStringArray BulletExplosion2D::get_preset_names() {
	PackedStringArray names;
	for (int p = 0; p < PRESET_COUNT; ++p) {
		names.push_back(ExplosionPresets2D::name_of(p));
	}
	return names;
}

void BulletExplosion2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool hidden = (name == "color" && !settings.recolor) ||
			(name == "bullet_mask" && settings.bullet_response == BULLETS_NOTHING) ||
			(name == "push_speed" && settings.bullet_response != BULLETS_PUSH_AWAY) ||
			(name == "fragment_count" && settings.fragments.is_null());
	if (hidden) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void BulletExplosion2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("apply_preset", "preset"), &BulletExplosion2D::apply_preset);
	ClassDB::bind_method(D_METHOD("get_matching_preset"), &BulletExplosion2D::get_matching_preset);
	ClassDB::bind_static_method("BulletExplosion2D", D_METHOD("create_preset", "preset"), &BulletExplosion2D::create_preset);
	ClassDB::bind_static_method("BulletExplosion2D", D_METHOD("get_preset_names"), &BulletExplosion2D::get_preset_names);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, ExplosionPresets2D::menu_hint(), PROPERTY_USAGE_EDITOR), "apply_preset", "get_matching_preset");
#include "core/property_table_binds2d.inc"

	for (int p = 0; p < PRESET_COUNT; ++p) {
		ClassDB::bind_integer_constant("BulletExplosion2D", "Preset", ExplosionPresets2D::constant_of(p), p);
	}
	BIND_ENUM_CONSTANT(BULLETS_NOTHING);
	BIND_ENUM_CONSTANT(BULLETS_CLEAR);
	BIND_ENUM_CONSTANT(BULLETS_PUSH_AWAY);
	BIND_ENUM_CONSTANT(BULLETS_GET_STATUSES);
}
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
