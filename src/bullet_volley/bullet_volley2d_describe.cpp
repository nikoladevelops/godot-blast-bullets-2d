// What the collision debugger asks a volley: hitboxes, the lines it draws and
// everything about one bullet in words. Only reads, and only while somebody
// debugs: nothing here runs in a game.
#include "bullet_volley/bullet_volley2d_internal.hpp"

#include "bullet_spawner/bullet_spawner2d.hpp"
#include "debugger/bullet_marks2d.hpp"
#include "debugger/hitbox_outline2d.hpp"
#include "debugger/node_words2d.hpp"
#include "formation/bullet_formation2d.hpp"

#include <godot_cpp/classes/project_settings.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

String decimals(double value, int digits) { return String::num(value, digits); }

// "2 Enemies, 5": the physics layers of a mask, with the names the project gave them.
String layers_in_words(uint32_t mask) {
	if (mask == 0) {
		return "nothing";
	}
	if (mask == UINT32_MAX) {
		return "every layer";
	}
	String out;
	const ProjectSettings *project = ProjectSettings::get_singleton();
	for (int layer = 1; layer <= 32; ++layer) {
		if ((mask & (1u << (layer - 1))) == 0) {
			continue;
		}
		const String name = String(project->get_setting("layer_names/2d_physics/layer_" + String::num_int64(layer), ""));
		out += (out.is_empty() ? "" : ", ") + String::num_int64(layer) + (name.is_empty() ? String() : " " + name);
	}
	return out;
}

String shape_in_words(const Hitbox2D &box) {
	const real_t across = box.size.x * box.pose.columns[0].length();
	const real_t along = box.size.y * box.pose.columns[1].length();
	if (box.type == PhysicsServer2D::SHAPE_CIRCLE) {
		return "circle, radius " + decimals(across * 0.5, 1) + " px";
	}
	return String(box.type == PhysicsServer2D::SHAPE_CAPSULE ? "capsule, " : "rectangle, ") + decimals(across, 1) + " x " + decimals(along, 1) + " px";
}

// "1 of 3", or "4" where nothing ends it.
String count_in_words(int count, int limit) {
	return String::num_int64(count) + (limit > 0 ? " of " + String::num_int64(limit) : String(", without a limit"));
}

} // namespace

Hitbox2D BulletVolley2D::get_hitbox(int bullet_index) const {
	Hitbox2D box;
	box.type = cached_effective_shape_type;
	switch (box.type) {
		case PhysicsServer2D::SHAPE_CIRCLE:
			box.size = Vector2(cached_circle_radius, cached_circle_radius) * (real_t)2.0;
			break;
		case PhysicsServer2D::SHAPE_CAPSULE:
			box.size = Vector2(cached_capsule_radius * (real_t)2.0, cached_capsule_height);
			break;
		default:
			box.size = cached_rect_size;
			break;
	}
	if (bullet_index >= 0 && bullet_index < (int)all_cached_shape_transforms.size()) {
		box.pose = all_cached_shape_transforms[(size_t)bullet_index];
	}
	return box;
}

void BulletVolley2D::append_motion_lines(double sec, MeshBuffer2D<Vector2> &r_lines) const {
	for (int i : all_bullets_enabled_set.get_active_indexes()) {
		const Vector2 from = all_cached_shape_transforms[(size_t)i].get_origin();
		const Vector2 to = from + all_cached_velocity[(size_t)i] * (real_t)sec;
		if (from.is_finite() && to.is_finite()) {
			r_lines.add_all({ from, to });
		}
	}
}

void BulletVolley2D::append_target_lines(MeshBuffer2D<Vector2> &r_lines) const {
	for (int i : all_bullets_enabled_set.get_active_indexes()) {
		const HomingTargetDeque *targets = nullptr;
		if (!orbit_live_deque_for_bullet(i, targets)) {
			continue;
		}
		const Vector2 from = all_cached_shape_transforms[(size_t)i].get_origin();
		const Vector2 to = targets->get_cached_front_target_global_position();
		if (from.is_finite() && to.is_finite()) {
			r_lines.add_all({ from, to });
		}
	}
}

void BulletVolley2D::mark_touch(const Hitbox2D &where, int bullet_index, BulletMarkKind2D kind, const char *what, const Object *with) const {
	const Node *node = Object::cast_to<Node>(with);
	const String name = node != nullptr ? node_in_words2d(*node) : (with != nullptr ? with->get_class() : String());
	bullet_factory->debugger_mark(get_instance_id(), bullet_index, where, kind, String(what) + name);
}

void BulletVolley2D::clash_mark(int bullet_index, const Vector2 &place, const char *what) const {
	Hitbox2D where = get_hitbox(bullet_index);
	where.pose.columns[2] += place - all_cached_instance_origin[(size_t)bullet_index]; // it may have flown on since
	mark_touch(where, bullet_index, BulletMarkKind2D::HIT, what, nullptr);
}

Dictionary BulletVolley2D::debug_describe_bullet(int bullet_index) const {
	Dictionary facts;
	if (!validate_bullet_index(bullet_index, "debug_describe_bullet") || bullet_index >= (int)all_cached_shape_transforms.size()) {
		return facts;
	}
	const size_t i = (size_t)bullet_index;
	const bool flies = has_bullet_flying(bullet_index);
	const String state = flies ? (shape_sleeps(bullet_index) ? "flying, nothing to hit nearby" : "flying") : (is_pooled_in_pool ? "waiting in the pool" : "frozen");
	facts["Bullet"] = String::num_int64(bullet_index) + " of " + String::num_int64(amount_bullets) + ", " + state;

	const Hitbox2D box = get_hitbox(bullet_index);
	const Vector2 place = all_cached_instance_transforms[i].get_origin();
	facts["place"] = "(" + decimals(place.x, 1) + ", " + decimals(place.y, 1) + ")";
	facts["hitbox"] = shape_in_words(box);
	if (is_pooled_in_pool) {
		return facts; // a volley in the pool has forgotten the rest
	}

	const BulletSpawner2D *spawner = get_owner_spawner();
	facts["fired by"] = spawner != nullptr ? node_in_words2d(*spawner) : String(owner_spawner_id != 0 ? "a spawner that is gone" : "the factory");
	const Vector2 velocity = all_cached_velocity[i];
	facts["speed"] = decimals(velocity.length(), 0) + " px/s towards " + decimals(Math::rad_to_deg(velocity.angle()), 0) + " degrees";
	if (bullet_factory != nullptr && factory_alive()) {
		const double factor = bullet_factory->volley_time_factor(*this);
		if (factor != 1.0) {
			facts["time runs"] = "x" + decimals(factor, 2);
		}
	}
	const double left = get_bullet_life_time_left(bullet_index);
	const bool endless = is_life_time_infinite && (own_life_span.empty() || own_life_span[i] < 0.0);
	facts["age"] = decimals(life_age, 2) + " s" + (endless ? String(", no end") : ", " + decimals(left, 2) + " s left");
	facts["hits"] = count_in_words(i < bullets_current_collision_count.size() ? bullets_current_collision_count[i] : 0, bullet_max_collision_count);
	if (bounce_enabled()) {
		facts["bounces"] = count_in_words(i < all_bounce_count.size() ? all_bounce_count[i] : 0, bounce_max_count);
	}
	facts["hits layers"] = layers_in_words((uint32_t)get_collision_mask());
	if (monitorable) {
		facts["on layers"] = layers_in_words((uint32_t)get_collision_layer());
	}

	const HomingTargetDeque *targets = nullptr;
	if (orbit_live_deque_for_bullet(bullet_index, targets)) {
		const HomingTarget &front = targets->front();
		const Vector2 at = targets->get_cached_front_target_global_position();
		String who = front.type == HomingType::MousePositionTarget ? "the mouse" : "a place";
		if (front.type == HomingType::Node2DTarget) {
			const Node *node = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(front.node2d_target_data.cached_valid_instance_id)));
			who = node != nullptr ? node_in_words2d(*node) : String("a target that is gone");
		}
		const bool orbits = i < all_orbiting_status.size() && all_orbiting_status[i] != 0;
		facts[orbits ? "circles" : "homes on"] = who + ", " + decimals(at.distance_to(place), 0) + " px away";
	}
	const int phase = bullet_get_formation_phase(bullet_index);
	if (phase != FORMATION_PHASE_NONE) {
		static const char *const PHASES[] = { "", "flying in", "in its place", "launched", "on its way back" };
		facts["formation"] = String("slot ") + String::num_int64(bullet_get_formation_slot(bullet_index)) + ", " + PHASES[phase];
	}
	const int escorting = bullet_get_escort_phase(bullet_index);
	if (escorting != ESCORT_PHASE_NONE) {
		static const char *const PHASES[] = { "", "in its place", "on its way to its place", "hunting", "staying where its leader ended" };
		facts["escorts"] = "bullet " + String::num_int64(bullet_get_leader(bullet_index)) + ", " + PHASES[escorting];
	}
	if (const Resource *data = bullet_get_custom_data(bullet_index).ptr()) {
		facts["custom data"] = data->get_path().is_empty() ? data->get_class() : data->get_path().get_file();
	}

	// What else is switched on for its volley.
	String features;
	const auto name_feature = [&features](bool on, const char *name) {
		if (on) {
			features += (features.is_empty() ? "" : ", ") + String(name);
		}
	};
	name_feature(worn != nullptr, "look");
	name_feature(gravity_active, "gravity");
	name_feature(is_wobble_feature_enabled, "wobble");
	name_feature(flock_config != nullptr, "flock");
	name_feature(is_graze_armed(), "graze");
	name_feature(is_clashing(), "clash");
	name_feature(split_config != nullptr, "split");
	name_feature(emitter_config != nullptr, "emitter");
	name_feature(is_sound_armed(), "sound");
	name_feature(continuous_collision, "continuous collision");
	if (!features.is_empty()) {
		facts["also"] = features;
	}
	return facts;
}

} // namespace BlastBullets2D
