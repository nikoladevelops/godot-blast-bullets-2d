#include "escort/bullet_escort2d.hpp"

#include "core/property_table2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletEscort2D::on_setting_changed(bool gates) {
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void BulletEscort2D::set_hunt_group(const StringName &value) {
	if (assign_if_changed2d(settings.hunt_group, value)) {
		on_setting_changed(true);
	}
}

void BulletEscort2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool hidden = (name == "turn_speed_degrees" && !settings.turn_with_leader) || ((name == "hunt_style" || name == "hunt_range" || name == "hunt_search_sec") && !settings.hunts()) ||
			((name == "hunt_radius" || name == "hunt_for_sec" || name == "comes_back" || name == "leash_range" || name == "max_hunts") && !settings.circles());
	if (hidden) {
		property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

#define PROPERTY_CLASS BulletEscort2D
#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "escort/escort_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void BulletEscort2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	BIND_ENUM_CONSTANT(FACING_ALONG_MOTION);
	BIND_ENUM_CONSTANT(FACING_OUTWARD);
	BIND_ENUM_CONSTANT(FACING_INWARD);
	BIND_ENUM_CONSTANT(FACING_LIKE_LEADER);
	BIND_ENUM_CONSTANT(FACING_KEEP);
	BIND_ENUM_CONSTANT(LEADER_END_FLY_ON);
	BIND_ENUM_CONSTANT(LEADER_END_SCATTER);
	BIND_ENUM_CONSTANT(LEADER_END_STAY);
	BIND_ENUM_CONSTANT(LEADER_END_WITH_IT);
	BIND_ENUM_CONSTANT(HUNT_CIRCLE);
	BIND_ENUM_CONSTANT(HUNT_DIVE);
	BIND_ENUM_CONSTANT(PHASE_NONE);
	BIND_ENUM_CONSTANT(PHASE_RIDING);
	BIND_ENUM_CONSTANT(PHASE_JOINING);
	BIND_ENUM_CONSTANT(PHASE_HUNTING);
	BIND_ENUM_CONSTANT(PHASE_STAYING);
}
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
