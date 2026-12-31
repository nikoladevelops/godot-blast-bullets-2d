#include "actor/bullet_actor2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/property_table2d.hpp"
#include <godot_cpp/classes/path2d.hpp>

namespace BlastBullets2D {
#define PROPERTY_CLASS ActorState2D
#define PROPERTY_FIELD(name) cfg.name
#define PROPERTY_TABLE "actor/state_properties2d.inc"
#include "core/property_table_accessors2d.inc"
void ActorState2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_path_to_curve"), &ActorState2D::get_path_to_curve);
	ClassDB::bind_method(D_METHOD("set_path", "value"), &ActorState2D::set_path);
	ADD_GROUP("Movement", "");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Path2D"), "set_path", "get_path_to_curve");
#include "core/property_table_binds2d.inc"
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &ActorState2D::get_setup_warnings);
	BIND_ENUM_CONSTANT(MOVE_STAY);
	BIND_ENUM_CONSTANT(MOVE_PATH);
	BIND_ENUM_CONSTANT(MOVE_PATROL);
	BIND_ENUM_CONSTANT(MOVE_WANDER);
	BIND_ENUM_CONSTANT(MOVE_CHASE);
	BIND_ENUM_CONSTANT(MOVE_KEEP_DISTANCE);
	BIND_ENUM_CONSTANT(MOVE_ORBIT);
	BIND_ENUM_CONSTANT(MOVE_DASH);
	BIND_ENUM_CONSTANT(MOVE_NAVIGATE);
	BIND_ENUM_CONSTANT(MOVE_RETURN);
	BIND_ENUM_CONSTANT(PATH_LOOP);
	BIND_ENUM_CONSTANT(PATH_PING_PONG);
	BIND_ENUM_CONSTANT(PATH_ONCE);
	BIND_ENUM_CONSTANT(NEXT_IN_ORDER);
	BIND_ENUM_CONSTANT(NEXT_RANDOM);
	BIND_ENUM_CONSTANT(NEXT_NAMED);
}

void ActorState2D::_notification(int what) {
	if (!stay_on_main_thread2d(*this, what)) {
		return;
	}
	if (what == NOTIFICATION_PREDELETE) {
		refuse_free_in_user_code2d(this, guard, false);
	}
}

void ActorState2D::on_setting_changed(bool gates) {
	GuardedScope2D scope(this, guard);
	if (auto *actor = Object::cast_to<BulletActor2D>(get_parent())) {
		actor->note_state_changed();
	}
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
}

void ActorState2D::set_points(const PackedVector2Array &value) {
	for (int64_t i = 0; i < value.size(); ++i) {
		if (!value[i].is_finite()) {
			reject_property2d<ActorState2D>("points", "must contain finite positions");
			return;
		}
	}
	if (assign_if_changed2d(cfg.points, value)) {
		on_setting_changed(false);
	}
}

void ActorState2D::set_navigation_layers(int64_t v) {
	if (v < 0 || v > UINT32_MAX) {
		reject_property2d<ActorState2D>("navigation_layers", "must be between 0 and 4294967295");
	} else {
		cfg.navigation_layers = (uint32_t)v;
	}
}

void ActorState2D::set_path(const NodePath &value) {
	if (assign_if_changed2d(cfg.path, value)) {
		on_setting_changed(false);
	}
}

void ActorState2D::set_next_state(const StringName &value) {
	if (assign_if_changed2d(cfg.next_state, value)) {
		on_setting_changed(false);
	}
}

void ActorState2D::_validate_property(PropertyInfo &property) const {
	const String n = property.name;
	const int m = cfg.move;
	bool show = true;
	if (n == "navigation_layers" || n == "repath_sec" || n == "arrive_distance") {
		show = m == MOVE_NAVIGATE;
	} else if (n == "path" || n == "path_mode") {
		show = m == MOVE_PATH;
	} else if (n == "points") {
		show = m == MOVE_PATROL;
	} else if (n == "radius") {
		show = m == MOVE_ORBIT || m == MOVE_WANDER;
	} else if (n == "pause_sec") {
		show = m == MOVE_WANDER;
	} else if (n == "min_distance" || n == "max_distance") {
		show = m == MOVE_KEEP_DISTANCE;
	} else if (n == "clockwise") {
		show = m == MOVE_KEEP_DISTANCE || m == MOVE_ORBIT;
	} else if (n == "distance" || n == "windup_sec" || n == "guns_wait_for_windup") {
		show = m == MOVE_DASH;
	} else if (n == "teleport") {
		show = m == MOVE_RETURN;
	} else if (n == "next_state") {
		show = cfg.next == NEXT_NAMED;
	} else if (n == "speed_scale") {
		show = m != MOVE_STAY;
	}
	if (!show) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

PackedStringArray ActorState2D::_get_configuration_warnings() const {
	PackedStringArray out;
	warn_of_sub_thread2d(*this, out);
	auto *actor = Object::cast_to<BulletActor2D>(get_parent());
	if (!actor) {
		out.push_back("Add this state directly below a BulletActor2D.");
	}
	if (cfg.move == MOVE_PATH && (cfg.path.is_empty() || (is_inside_tree() && !Object::cast_to<Path2D>(get_node_or_null(cfg.path))))) {
		out.push_back("Choose a Path2D in path for this movement.");
	}
	static const char *const NAMES[] = { "Stay", "Path", "Patrol", "Wander", "Chase", "Keep Distance", "Orbit", "Dash", "Return", "Navigate" };
	const bool needs_target = cfg.move == MOVE_CHASE || cfg.move == MOVE_KEEP_DISTANCE || cfg.move == MOVE_ORBIT || cfg.move == MOVE_DASH || cfg.move == MOVE_NAVIGATE;
	if (cfg.move == MOVE_PATROL && cfg.points.is_empty()) {
		out.push_back("Add points for this movement.");
	}
	if (needs_target && actor && ((actor->get_target_source() == BulletActor2D::SOURCE_NODE_GROUP && actor->get_target_group().is_empty()) || (actor->get_target_source() == BulletActor2D::SOURCE_NODE_PATH && actor->get_target_path().is_empty()))) {
		out.push_back(String("Choose a target group or path on the actor before using ") + NAMES[cfg.move] + ".");
	}
	if (cfg.next == NEXT_NAMED && actor) {
		bool found = false;
		for (int i = 0; i < actor->get_child_count(); ++i) {
			Node *node = actor->get_child(i);
			if (Object::cast_to<ActorState2D>(node) && node->get_name() == cfg.next_state) {
				found = true;
			}
		}
		if (!found) {
			out.push_back("Set next_state to the name of a state below the actor.");
		}
	}
	if (actor && (!actor->has_clip(cfg.animation) || !actor->has_clip(cfg.transition_animation))) {
		out.push_back("Choose animation and transition_animation names from the actor's SpriteFrames. Missing clips use the character animation.");
	}
	return out;
}
} // namespace BlastBullets2D
