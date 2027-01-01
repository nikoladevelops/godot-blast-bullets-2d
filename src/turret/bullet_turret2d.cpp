#include "turret/bullet_turret2d.hpp"

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/ask_space2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/property_table2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "turret/turret_math2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

#define TARGET_CLASS BulletTurret2D
#include "targets/target_search2d.inc"
#undef TARGET_CLASS

namespace BlastBullets2D {
BulletFactory2D *BulletTurret2D::sight_factory() const {
	const PatternSpawner2D *gun = first_gun();
	return gun ? gun->get_bullet_factory() : nullptr;
}
double BulletTurret2D::target_random() { return UtilityFunctions::randf(); }

BulletTurret2D::~BulletTurret2D() {
	destroying = true;
	teardown();
}

void BulletTurret2D::teardown() {
	gun_ids.clear();
	preview.item.free_item();
}

void BulletTurret2D::leave_tree() {
	--searchers_in_tree;
	if (searchers_in_tree <= 0) {
		std::vector<RollCall>().swap(roll_calls); // it holds StringNames: none may outlive the scene
	}
	drop();
}

void BulletTurret2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
			++searchers_in_tree;
			if (!rest_known) {
				rest_here();
			}
			search_left = 0.0;
			refresh_loop();
			refresh_preview();
			break;
		case NOTIFICATION_EXIT_TREE:
			leave_tree();
			break;
		case NOTIFICATION_PROCESS:
			if (callbacks.idle_on) {
				if (steps_in_physics()) {
					refresh_loop();
				} else {
					run_frame(get_process_delta_time());
				}
			}
			break;
		case NOTIFICATION_PHYSICS_PROCESS:
			if (callbacks.physics_on) {
				if (steps_in_physics()) {
					run_frame(get_physics_process_delta_time());
				} else {
					refresh_loop();
				}
			}
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			refresh_preview();
			break;
		case NOTIFICATION_TRANSFORM_CHANGED:
			refresh_preview(false);
			break;
		case NOTIFICATION_EXIT_CANVAS:
			preview.item.free_item(); // the next canvas gets its own
			break;
		case NOTIFICATION_PREDELETE:
			if (!refuse_free_in_user_code2d(this, emit_guard, destroying)) {
				teardown();
			}
			break;
	}
}

// ---- Settings ----------------------------------------------------------------------

void BulletTurret2D::on_setting_changed(bool gates) {
	search_left = 0.0; // the next frame looks around with the new settings
	refresh_preview();
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
	if (is_inside_tree()) {
		refresh_loop();
		if (!settings.enabled) {
			const Mark was = target;
			const bool was_on = on_target;
			drop();
			report(was.id, was.found, was_on);
		}
	}
}

#define PROPERTY_CLASS BulletTurret2D
#define PROPERTY_TABLE "turret/turret_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void BulletTurret2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool from_group = settings.target_source == SOURCE_NODE_GROUP;
	const bool by_value = settings.pick == PICK_HIGHEST_VALUE || settings.pick == PICK_LOWEST_VALUE;
	const bool shown = name == "target_group" || name == "filter_group" || name == "pick" || name == "keep_target" ? from_group
			: name == "pick_property"																			   ? from_group && by_value
			: name == "target_path"																				   ? settings.target_source == SOURCE_NODE_PATH
			: name == "lead_speed"																				   ? settings.lead_target
			: name == "fire_angle_degrees"																		   ? settings.guns_need_target
																												   : true;
	if (!shown) {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // hidden, still saved
	}
}

PackedStringArray BulletTurret2D::_get_configuration_warnings() const {
	PackedStringArray warnings;
	warn_of_sub_thread2d(*this, warnings);
	if (settings.target_source == SOURCE_NODE_GROUP) {
		if (settings.target_group.is_empty()) {
			warnings.push_back("target_group is empty: the turret finds nobody. Name the group its targets are in.");
		}
		if ((settings.pick == PICK_HIGHEST_VALUE || settings.pick == PICK_LOWEST_VALUE) && settings.pick_property.is_empty()) {
			warnings.push_back("pick_property is empty: name the property of the targets to compare (\"health\"). Until then the first one is taken.");
		}
	} else if (settings.target_source == SOURCE_NODE_PATH && settings.target_path.is_empty()) {
		warnings.push_back("target_path is empty: the turret finds nobody.");
	}
	if (settings.max_range > 0.0 && settings.min_range >= settings.max_range) {
		warnings.push_back("min_range is not smaller than max_range: no target is ever in range.");
	}
	return warnings;
}

// ---- Script API --------------------------------------------------------------------

Variant BulletTurret2D::get_target_or_place() const {
	Mark now = target; // since its last frame the node may have died or left
	if (!is_inside_tree() || !find(now)) {
		return Variant();
	}
	return now.id == 0 ? Variant(now.at) : Variant(get_target());
}

void BulletTurret2D::focus(const Variant &p_target) {
	Mark mark;
	if (p_target.get_type() == Variant::VECTOR2) {
		mark.at = p_target;
		mark.found = true;
		if (!mark.at.is_finite()) {
			UtilityFunctions::push_error("BulletTurret2D.focus: target must be finite, nothing changed.");
			return;
		}
	} else {
		Node2D *node = nullptr;
		if (!live_argument2d<Node2D>(p_target, "BulletTurret2D.focus", "target", "Node2D, a Vector2", node)) {
			return;
		}
		if (node != nullptr) {
			mark.id = (uint64_t)node->get_instance_id();
			mark.found = true;
		}
	}
	focused = mark;
	search_left = 0.0;
}

Variant BulletTurret2D::get_focus() const {
	if (!focused.found) {
		return Variant();
	}
	return focused.id == 0 ? Variant(focused.at) : Variant(ObjectDB::get_instance(ObjectID(focused.id)));
}

void BulletTurret2D::rest_here() {
	rest_angle = Math::is_finite(get_rotation()) ? (double)get_rotation() : 0.0;
	rest_known = true;
	refresh_preview();
}

TypedArray<Node2D> BulletTurret2D::get_guns() const {
	TypedArray<Node2D> guns;
	for (const uint64_t id : gun_ids) {
		if (Object *gun = ObjectDB::get_instance(ObjectID(id))) {
			guns.push_back(gun);
		}
	}
	return guns;
}

// ---- Its guns ----------------------------------------------------------------------

BulletTurret2D *BulletTurret2D::above(const Node &node) {
	if (searchers_in_tree <= 0) {
		return nullptr;
	}
	for (Node *parent = node.get_parent(); parent != nullptr; parent = parent->get_parent()) {
		if (BulletTurret2D *turret = Object::cast_to<BulletTurret2D>(parent)) {
			return turret;
		}
	}
	return nullptr;
}

void BulletTurret2D::add_gun(uint64_t gun_id) {
	if (std::find(gun_ids.begin(), gun_ids.end(), gun_id) == gun_ids.end()) {
		gun_ids.push_back(gun_id);
	}
}

void BulletTurret2D::remove_gun(uint64_t gun_id) {
	gun_ids.erase(std::remove(gun_ids.begin(), gun_ids.end(), gun_id), gun_ids.end());
}

PatternSpawner2D *BulletTurret2D::first_gun() const {
	return gun_ids.empty() ? nullptr : Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(gun_ids.front())));
}

// ---- Every frame -------------------------------------------------------------------

// Like its guns, which come right after it in the same frame. Walls it may have
// to ask about in the physics step: it turns there, its guns still come after it.
bool BulletTurret2D::steps_in_physics() const {
	if (settings.wall_mask != 0 && physics_has_own_thread2d()) {
		return true;
	}
	const PatternSpawner2D *gun = first_gun();
	return gun != nullptr ? gun->steps_in_physics() : get_tree()->is_physics_interpolation_enabled();
}

void BulletTurret2D::refresh_loop() {
	const bool runs = settings.enabled && !Engine::get_singleton()->is_editor_hint();
	const bool physics = runs && steps_in_physics();
	callbacks.apply(*this, runs && !physics, physics);
}

void BulletTurret2D::run_frame(double delta) {
	const PatternSpawner2D *gun = first_gun();
	delta = Math::min(delta, 0.5) * (gun != nullptr ? gun->get_process_time_scale() : 1.0);
	if (!(delta > 0.0) || !Math::is_finite(delta)) {
		return; // the bullet world stands still, and it with it
	}
	const Mark was = target;
	const bool was_on = on_target;
	if (!track_target(delta))
		return;
	follow_target();
	on_target = false;
	if (target.found) {
		aim.at = settings.lead_target ? lead() : target.at;
		const bool can_lead = !settings.lead_target || target.id == 0 || target_velocity_known;
		on_target = turn(delta) <= Math::deg_to_rad(settings.fire_angle_degrees) + 1.0e-4 && can_lead;
	} else if (settings.return_to_rest) {
		turn(delta);
	}
	report(was.id, was.found, was_on);
}

void BulletTurret2D::forget_velocity() {
	target_seen_tick = 0;
	target_velocity = Vector2();
	target_velocity_known = false;
}

// ---- Turning -----------------------------------------------------------------------

// How fast the target goes, measured from step to step: works for whatever
// moves it. Averaged over a few steps, so that a target moved by the idle
// frames does not make the barrel shake.
void BulletTurret2D::follow_target() {
	if (!target.found || target.id == 0 || !settings.lead_target) {
		return;
	}
	const uint64_t tick = Engine::get_singleton()->get_physics_frames() + 1;
	if (target_seen_tick == 0) {
		target_seen_tick = tick;
		target_seen_at = target.at;
		return;
	}
	const double steps = (double)(tick - target_seen_tick);
	if (!(steps >= 1.0)) {
		return;
	}
	const Vector2 velocity = (target.at - target_seen_at) * (real_t)(Engine::get_singleton()->get_physics_ticks_per_second() / steps);
	target_velocity = target_velocity_known ? target_velocity + (velocity - target_velocity) * (real_t)(1.0 - std::pow(0.6, steps)) : velocity;
	target_velocity_known = true;
	target_seen_tick = tick;
	target_seen_at = target.at;
}

Vector2 BulletTurret2D::lead() const {
	const PatternSpawner2D *gun = first_gun();
	const double speed = settings.lead_speed > 0.0 ? settings.lead_speed : (gun != nullptr ? gun->get_projectile_speed() : 0.0);
	const double barrel = gun != nullptr ? (double)gun->get_global_position().distance_to(get_global_position()) : 0.0;
	if (!(speed > 0.0) || !Math::is_finite(speed) || !target_velocity.is_finite()) {
		return target.at;
	}
	const double meet = seconds_to_meet2d(target.at - get_global_position(), target_velocity, speed, barrel);
	const Vector2 at = target.at + target_velocity * (real_t)Math::max(meet, 0.0);
	return at.is_finite() ? at : target.at;
}

// Toward its target, or its rest direction without one. Returns the remaining angle in radians.
double BulletTurret2D::turn(double delta) {
	double wanted = rest_angle;
	if (target.found && !local_angle_to(aim.at, wanted)) {
		return 0.0; // on top of it
	}
	const double now = wrap_angle_pi2d(angle_now() - rest_angle);
	wanted = wrap_angle_pi2d(wanted - rest_angle);
	const double step = settings.turn_speed_degrees > 0.0 ? Math::deg_to_rad(settings.turn_speed_degrees) * delta : Math::TAU;
	const double next = turn_in_arc2d(now, wanted, step, Math::deg_to_rad(settings.arc_degrees * 0.5));
	if (next != now) {
		set_rotation((real_t)wrap_angle_pi2d(rest_angle + next));
	}
	return Math::abs(wrap_angle_pi2d(wanted - next));
}

// ---- Signals -----------------------------------------------------------------------

void BulletTurret2D::report(uint64_t target_was, bool had_target, bool was_on) {
	const bool changed = had_target != target.found || target_was != target.id;
	const uint64_t self_id = (uint64_t)get_instance_id();
	if (changed) {
		emit_guarded2d(this, emit_guard, "target_changed", Variant(get_target()));
		if (user_code_freed2d(this, self_id)) {
			return;
		}
	}
	if (on_target && (!was_on || changed)) {
		emit_guarded2d(this, emit_guard, "locked_on", Variant(get_target()));
	}
}

// ---- Preview -----------------------------------------------------------------------

NODE_PREVIEW_ACCESSORS2D(BulletTurret2D)

void BulletTurret2D::refresh_preview(bool changed) {
	if (destroying || !is_inside_tree()) {
		return;
	}
	if (Engine::get_singleton()->is_editor_hint()) {
		rest_angle = angle_now(); // it rests as it was put there
	}
	const Vector2 center = get_global_position();
	const Transform2D local = get_transform();
	const bool usable = local.determinant() != (real_t)0.0;
	const double toward = usable ? (double)(get_global_transform() * local.affine_inverse()).basis_xform(Vector2::from_angle((real_t)rest_angle)).angle() : 0.0;
	if (!changed && preview.item.valid() && center.is_equal_approx(preview_at) && Math::abs(wrap_angle_pi2d(toward - preview_angle)) < 1.0e-4) {
		return; // it only turned: range and arc stay
	}
	if (!preview.begin(*this)) {
		return;
	}
	preview_at = center;
	preview_angle = toward;
	preview_points = 0;
	const double half_arc = Math::deg_to_rad(settings.arc_degrees * 0.5);
	const bool all_around = settings.arc_degrees >= 360.0;
	auto outline = [&](const PackedVector2Array &points) {
		for (int64_t i = 0; i < points.size(); ++i) {
			if (!points[i].is_finite()) {
				return; // the renderer gets no broken point
			}
		}
		RenderingServer::get_singleton()->canvas_item_add_polyline(preview.item.item, points, PackedColorArray({ preview.color }), 2.0);
		preview_points += (int)points.size();
	};
	const double reach = settings.max_range > 0.0 ? settings.max_range : 0.0;
	for (const double radius : { reach, settings.min_range }) {
		if (!(radius > 0.0)) {
			continue;
		}
		PackedVector2Array points;
		const int steps = 64;
		for (int k = 0; k <= steps; ++k) {
			const double angle = all_around ? toward + Math::TAU * (k % steps) / steps : toward - half_arc + 2.0 * half_arc * k / steps;
			points.push_back(center + Vector2((real_t)(std::cos(angle) * radius), (real_t)(std::sin(angle) * radius)));
		}
		outline(points);
	}
	if (!all_around) {
		const double side = reach > 0.0 ? reach : 200.0;
		for (const double angle : { toward - half_arc, toward + half_arc }) {
			const Vector2 along((real_t)std::cos(angle), (real_t)std::sin(angle));
			outline(PackedVector2Array({ center + along * (real_t)settings.min_range, center + along * (real_t)side }));
		}
	}
}

Dictionary BulletTurret2D::debug_get_preview() const {
	Dictionary info;
	info["alive"] = preview.item.valid();
	info["visible"] = preview.item.shown;
	info["points"] = preview.item.valid() ? preview_points : 0;
	info["draws"] = preview.item.draws;
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletTurret2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	NODE_PREVIEW_BINDS2D(BulletTurret2D);

	ClassDB::bind_method(D_METHOD("get_target"), &BulletTurret2D::get_target);
	ClassDB::bind_method(D_METHOD("has_target"), &BulletTurret2D::has_target);
	ClassDB::bind_method(D_METHOD("get_aim_position"), &BulletTurret2D::get_aim_position);
	ClassDB::bind_method(D_METHOD("is_on_target"), &BulletTurret2D::is_on_target);
	ClassDB::bind_method(D_METHOD("focus", "target"), &BulletTurret2D::focus);
	ClassDB::bind_method(D_METHOD("get_focus"), &BulletTurret2D::get_focus);
	ClassDB::bind_method(D_METHOD("rest_here"), &BulletTurret2D::rest_here);
	ClassDB::bind_method(D_METHOD("get_guns"), &BulletTurret2D::get_guns);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletTurret2D::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_preview"), &BulletTurret2D::debug_get_preview);

	const PropertyInfo target(Variant::OBJECT, "target", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Node2D");
	ADD_SIGNAL(MethodInfo("target_changed", target));
	ADD_SIGNAL(MethodInfo("locked_on", target));

#include "targets/target_binds2d.inc"
}

} // namespace BlastBullets2D
