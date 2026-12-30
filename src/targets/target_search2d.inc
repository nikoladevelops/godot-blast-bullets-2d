#include "core/periodic_wait2d.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace BlastBullets2D {
// Shared by turrets and actors. Each owns its search scratch and frame cache.
std::vector<TARGET_CLASS::RollCall> TARGET_CLASS::roll_calls;
uint64_t TARGET_CLASS::roll_call_frame = 0;
int TARGET_CLASS::searchers_in_tree = 0;

void TARGET_CLASS::set_target_group(const StringName &value) {
	if (assign_if_changed2d(settings.target_group, value)) {
		on_setting_changed(false);
	}
}

void TARGET_CLASS::set_filter_group(const StringName &value) {
	if (assign_if_changed2d(settings.filter_group, value)) {
		on_setting_changed(false);
	}
}

void TARGET_CLASS::set_target_path(const NodePath &value) {
	if (assign_if_changed2d(settings.target_path, value)) {
		on_setting_changed(false);
	}
}

void TARGET_CLASS::set_pick_property(const String &value) {
	if (assign_if_changed2d(settings.pick_property, value)) {
		on_setting_changed(false);
	}
}

void TARGET_CLASS::set_wall_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		reject_property2d<TARGET_CLASS>("wall_mask", "must be between 0 and 4294967295 (0 = it sees through everything)");
	} else if (assign_if_changed2d(settings.wall_mask, (uint32_t)value)) {
		on_setting_changed(false);
	}
}

Node2D *TARGET_CLASS::get_target() const {
	return target.found && target.id != 0 ? Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(target.id))) : nullptr;
}

bool TARGET_CLASS::track_target(double delta) {
	// Zero marks an unarmed clock (entry or a settings change).
	const bool first = search_left == 0.0;
	search_left -= delta;
	const bool still_there = target.found && find(target) && in_range(target.at);
	const bool restart = first || settings.target_source == SOURCE_MOUSE || (target.found && !still_there);
	if (restart || search_left <= PERIODIC_EPSILON2D) {
		search_left = restart ? settings.search_interval_sec : next_periodic_wait2d(search_left, settings.search_interval_sec);
		if (!still_there) {
			drop();
		}
		if (!search()) {
			return false;
		}
	}
	return true;
}
// ---- Finding a target --------------------------------------------------------------

bool TARGET_CLASS::find(Mark &r_mark) const {
	if (r_mark.id == 0) {
		return r_mark.found;
	}
	Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(r_mark.id)));
	if (!target_node_present2d(node, get_world_2d().ptr(), r_mark.at)) {
		return false;
	}
	// Who left the group (a creep that burns out) is a target no more.
	return settings.target_source != SOURCE_NODE_GROUP || r_mark.id == focused.id || node->is_in_group(settings.target_group);
}

bool TARGET_CLASS::in_range(const Vector2 &at) const {
	const Vector2 way = at - get_global_position();
	const double distance = std::hypot((double)way.x, (double)way.y);
	if (distance < settings.min_range || (settings.max_range > 0.0 && distance > settings.max_range)) {
		return false;
	}
	double angle = 0.0;
	return settings.arc_degrees >= 360.0 || !local_angle_to(at, angle) || Math::abs(wrap_angle_pi2d(angle - rest_angle)) <= Math::deg_to_rad(settings.arc_degrees * 0.5) + 1.0e-6;
}

bool TARGET_CLASS::is_own(Node2D &node) {
	return &node == this || is_ancestor_of(&node) || node.is_ancestor_of(this);
}

bool TARGET_CLASS::sees(const Mark &mark) {
	if (settings.wall_mask == 0) {
		return true;
	}
	PhysicsDirectSpaceState2D *space = PhysicsServer2D::get_singleton()->space_get_direct_state(get_world_2d()->get_space());
	const Vector2 from = get_global_position();
	if (space == nullptr || from == mark.at) {
		return true;
	}
	if (ray_query.is_null()) {
		ray_query.instantiate();
		ray_query->set_hit_from_inside(false); // it may stand on a body of its own
	}
	ray_query->set_collision_mask(settings.wall_mask);
	BulletFactory2D *factory = sight_factory();
	Dictionary hit;
	if (factory != nullptr) {
		hit = factory->bullet_crowd().intersect_ray(space, ray_query, from, mark.at);
	} else {
		ray_query->set_from(from);
		ray_query->set_to(mark.at);
		hit = space->intersect_ray(ray_query);
	}
	if (hit.is_empty()) {
		return true;
	}
	// The target may stand on the wall layers itself: it, its body or its parts.
	const uint64_t wall_id = (uint64_t)(int64_t)hit["collider_id"];
	Node *wall = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(wall_id)));
	Node *node = mark.id != 0 ? Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(mark.id))) : nullptr;
	return wall != nullptr && node != nullptr && (wall == node || wall->is_ancestor_of(node) || node->is_ancestor_of(wall));
}

const std::vector<TARGET_CLASS::Candidate> &TARGET_CLASS::call_roll(const World2D *world) const {
	const Engine *engine = Engine::get_singleton();
	const uint64_t frame = ((uint64_t)engine->get_process_frames() << 32) ^ (uint64_t)engine->get_physics_frames();
	if (frame != roll_call_frame) {
		roll_calls.clear();
		roll_call_frame = frame;
	}
	for (const RollCall &call : roll_calls) {
		if (call.world == world && call.group == settings.target_group && call.filter == settings.filter_group) {
			return call.members;
		}
	}
	roll_calls.emplace_back();
	RollCall &call = roll_calls.back();
	call.group = settings.target_group;
	call.filter = settings.filter_group;
	call.world = world;
	const TypedArray<Node> members = get_tree()->get_nodes_in_group(settings.target_group);
	call.members.reserve((size_t)members.size());
	for (int64_t i = 0; i < members.size(); ++i) {
		Node2D *node = Object::cast_to<Node2D>(members[i]);
		Candidate candidate;
		if (target_node_usable2d(node, world, candidate.at) && (settings.filter_group.is_empty() || node->is_in_group(settings.filter_group))) {
			candidate.id = (uint64_t)node->get_instance_id();
			call.members.push_back(candidate);
		}
	}
	return call.members;
}

bool TARGET_CLASS::search() {
	if (focused.found) {
		Mark mark = focused;
		if (mark.id != 0 && ObjectDB::get_instance(ObjectID(mark.id)) == nullptr) {
			focused = Mark(); // gone for good
		} else if (find(mark) && in_range(mark.at) && sees(mark)) {
			take(mark);
			return true;
		}
	}
	Mark mark;
	mark.found = true;
	switch (settings.target_source) {
		case SOURCE_MOUSE:
			mark.at = get_global_mouse_position();
			break;
		case SOURCE_NODE_PATH: {
			if (settings.target_path.is_empty()) {
				if (warn_missing_target) {
					WarnOnce2D::warn((uint64_t)get_instance_id(), 40, 0, 0, "BulletTurret2D: target_path is empty, the turret finds nobody.");
				}
				drop();
				return true;
			}
			Node2D *node = Object::cast_to<Node2D>(get_node_or_null(settings.target_path));
			mark.id = node != nullptr && !is_own(*node) ? (uint64_t)node->get_instance_id() : 0;
			mark.found = mark.id != 0 && find(mark);
			break;
		}
		default: {
			if (settings.target_group.is_empty()) {
				if (warn_missing_target) {
					WarnOnce2D::warn((uint64_t)get_instance_id(), 41, 0, 0, "BulletTurret2D: target_group is empty, the turret finds nobody.");
				}
				drop();
				return true;
			}
			if (target.found && target.id != 0 && settings.keep_target && target.id != focused.id && sees(target)) {
				return true;
			}
			in_reach.clear();
			const double now = angle_now();
			for (Candidate candidate : call_roll(get_world_2d().ptr())) {
				if (!in_range(candidate.at)) {
					continue;
				}
				const Vector2 way = candidate.at - get_global_position();
				double angle = now;
				switch (settings.pick) {
					case PICK_LEAST_TURN:
						local_angle_to(candidate.at, angle);
						candidate.score = Math::abs(wrap_angle_pi2d(angle - now));
						break;
					case PICK_RANDOM:
						candidate.score = target_random();
						break;
					case PICK_FARTHEST:
						candidate.score = -std::hypot((double)way.x, (double)way.y);
						break;
					default:
						candidate.score = std::hypot((double)way.x, (double)way.y);
						break;
				}
				in_reach.push_back(candidate);
			}
			if ((settings.pick == PICK_HIGHEST_VALUE || settings.pick == PICK_LOWEST_VALUE) && !read_values(in_reach)) {
				return false;
			}
			std::stable_sort(in_reach.begin(), in_reach.end(), [](const Candidate &a, const Candidate &b) { return a.score < b.score; });
			mark.found = false;
			for (const Candidate &candidate : in_reach) {
				Mark next;
				next.found = true;
				next.id = candidate.id;
				Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(candidate.id)));
				if (node != nullptr && !is_own(*node) && find(next) && sees(next)) {
					mark = next;
					break;
				}
			}
			break;
		}
	}
	if (mark.found && in_range(mark.at) && (settings.target_source == SOURCE_NODE_GROUP || sees(mark))) {
		take(mark);
	} else {
		drop();
	}
	return true;
}

// Reads pick_property of everybody in reach (a script's getter: user code).
bool TARGET_CLASS::read_values(std::vector<Candidate> &r_list) {
	if (settings.pick_property.is_empty()) {
		WarnOnce2D::warn((uint64_t)get_instance_id(), 42, 0, 0, String(get_class_static()) + ": pick_property is empty, the first target in range is taken.");
		for (Candidate &candidate : r_list) {
			candidate.score = 0.0;
		}
		return true;
	}
	const uint64_t self_id = (uint64_t)get_instance_id();
	const NodePath property(settings.pick_property);
	const double sign = settings.pick == PICK_HIGHEST_VALUE ? -1.0 : 1.0;
	std::vector<Candidate> list;
	list.swap(r_list); // a getter may change the settings, or search itself
	for (Candidate &candidate : list) {
		Object *node = ObjectDB::get_instance(ObjectID(candidate.id));
		if (node == nullptr) {
			continue;
		}
		double number = 0.0;
		bool is_number = false;
		// Drop even a nonnumeric Resource returned by a getter inside the guard.
		guarded_user_call2d(this, emit_guard, [&]() {
			const Variant value = node->get_indexed(property);
			is_number = value.get_type() == Variant::FLOAT || value.get_type() == Variant::INT || value.get_type() == Variant::BOOL;
			if (is_number) {
				number = (double)value;
			}
		});
		if (user_code_freed2d(this, self_id) || !is_inside_tree()) {
			return false;
		}
		if (!is_number || !Math::is_finite(number)) {
			WarnOnce2D::warn(self_id, 43, 0, 0, String(get_class_static()) + String(": pick_property \"") + settings.pick_property + "\" is not a finite number on every target, those are taken last.");
			candidate.score = std::numeric_limits<double>::max();
		} else {
			candidate.score = sign * number;
		}
	}
	list.swap(r_list);
	return true;
}

void TARGET_CLASS::take(const Mark &mark) {
	const bool same = target.found && target.id == mark.id;
	target = mark;
	if (!same || mark.id == 0) {
		forget_velocity();
	}
	aim = mark;
}

void TARGET_CLASS::drop() {
	target = Mark();
	aim.found = false;
	aim.id = 0;
	on_target = false;
	forget_velocity();
}

double TARGET_CLASS::angle_now() const {
	const double angle = get_rotation();
	return Math::is_finite(angle) ? angle : 0.0;
}

// The rotation that points its x axis at a place, whatever its parents are
// turned, scaled or mirrored by. False: it stands on the place.
bool TARGET_CLASS::local_angle_to(const Vector2 &at, double &r_angle) const {
	const Transform2D local = get_transform();
	if (local.determinant() == (real_t)0.0) {
		return false;
	}
	const Transform2D parent = get_global_transform() * local.affine_inverse();
	if (parent.determinant() == (real_t)0.0) {
		return false;
	}
	const Vector2 way = parent.affine_inverse().basis_xform(at - get_global_position());
	if (!way.is_finite() || way == Vector2()) {
		return false;
	}
	r_angle = (double)way.angle() + (get_scale().x < (real_t)0.0 ? Math::PI : 0.0);
	return true;
}

} // namespace BlastBullets2D
