// BulletSpawner2D (split from bullet_spawner2d.cpp, same class): the Escorts
// group. This spawner's bullets get escorts fired by another spawner, whose
// pattern is where they stand around a bullet; shoot_escorts() is that other
// spawner's side: one volley for all the bullets that get escorts.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/live_object2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "escort/bullet_escort2d.hpp"
#include "patterns/pattern_inputs2d.hpp"

#include <algorithm>
#include <unordered_set>

using namespace godot;

namespace BlastBullets2D {

// The leaders of the shot that shoot_escorts fires.
struct BulletSpawner2D::EscortShot2D {
	uint64_t leaders_id = 0;
	int leaders_life = 0;
	Ref<BulletEscort2D> escort;
	std::vector<int> leaders; // the bullets that get escorts
	std::vector<Transform2D> poses; // where they are, turned along their flight
	size_t next = 0; // the first one still without
	std::vector<int> leader_of; // per bullet of this shot
};

void BulletSpawner2D::set_escorts_enabled(bool value) {
	if (escorts_enabled == value) {
		return;
	}
	escorts_enabled = value;
	escorts_problem_reported = false;
	on_config_changed();
	notify_property_list_changed();
}

void BulletSpawner2D::set_escorts(const Ref<BulletEscort2D> &value) {
	if (escorts == value) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	Ref<BulletEscort2D> old = escorts;
	escorts = value;
	run_user_code2d([&]() { old.unref(); }); // the last Ref of a script resource
	if (!user_code_freed2d(this, self_id)) {
		on_config_changed();
	}
}

void BulletSpawner2D::set_escorts_spawner_path(const NodePath &value) {
	if (escorts_spawner_path == value) {
		return;
	}
	escorts_spawner_path = value;
	escorts_problem_reported = false;
	on_config_changed();
}

BulletSpawner2D *BulletSpawner2D::get_escorts_spawner() const {
	if (escorts_spawner_path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	BulletSpawner2D *spawner = Object::cast_to<BulletSpawner2D>(get_node_or_null(escorts_spawner_path));
	return spawner != nullptr && !spawner->is_queued_for_deletion() ? spawner : nullptr;
}

bool BulletSpawner2D::fires_back_here(const PatternSpawner2D *start) const {
	// Whom a shot of `start` makes fire: its emitter template, its escorts'
	// spawner, and theirs. A loop that does not pass through this spawner is
	// its members' own business (they refuse themselves).
	std::unordered_set<const PatternSpawner2D *> visited;
	std::vector<const PatternSpawner2D *> open{ start };
	while (!open.empty()) {
		const PatternSpawner2D *step = open.back();
		open.pop_back();
		if (step == this) {
			return true;
		}
		const BulletSpawner2D *next = Object::cast_to<BulletSpawner2D>(step);
		if (next == nullptr || !visited.insert(step).second) {
			continue;
		}
		if (next->emitter_enabled) {
			open.push_back(next->get_emitter_template());
		}
		if (next->escorts_enabled) {
			open.push_back(next->get_escorts_spawner());
		}
	}
	return false;
}

const char *BulletSpawner2D::escorts_problem() const {
	const BulletSpawner2D *spawner = get_escorts_spawner();
	if (escorts_spawner_path.is_empty()) {
		return "escorts_enabled is on but escorts_spawner_path is empty: the bullets fly without escorts. Point it at a BulletSpawner2D with its shooting off.";
	}
	if (spawner == nullptr) {
		return "escorts_spawner_path does not point at a BulletSpawner2D: the bullets fly without escorts.";
	}
	if (fires_back_here(spawner)) {
		return "escorts_spawner_path leads back to this spawner (its escorts would get escorts without end): the bullets fly without escorts.";
	}
	return nullptr;
}

void BulletSpawner2D::on_shot_fired() {
	if (!escorts_enabled) {
		return;
	}
	const char *problem = escorts_problem();
	if (problem != nullptr) {
		if (!escorts_problem_reported && !escorts_spawner_path.is_empty()) { // (empty: warn_half_configured_once)
			escorts_problem_reported = true; // once per configuration
			UtilityFunctions::push_warning(String(get_class()) + " (" + String(get_name()) + "): " + problem);
		}
		return;
	}
	escorts_problem_reported = false;
	BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(last_shot_volley_id)));
	if (volley == nullptr || !volley->is_active || volley->get_life_id() != last_shot_life) {
		return; // a volley_fired handler took it out
	}
	BulletSpawner2D *spawner = get_escorts_spawner();
	const uint64_t spawner_id = spawner->get_instance_id();
	const Ref<BulletEscort2D> settings = escorts;
	const bool was_auto = spawner->auto_fire_in_progress;
	spawner->auto_fire_in_progress = true; // a broken setup reports once, not per shot
	spawner->shot_overshoot_sec = shot_overshoot_sec;
	spawner->shot_timed = shot_timed;
	spawner->fire_escorts_for(*volley, settings);
	if (!user_code_freed2d(spawner, spawner_id)) {
		spawner->auto_fire_in_progress = was_auto;
		spawner->clear_shot_timing();
	}
}

bool BulletSpawner2D::shoot_escorts(const Variant &p_leaders, const Ref<BulletEscort2D> &escort) {
	BulletVolley2D *leaders = live_object2d<BulletVolley2D>(p_leaders);
	if (leaders == nullptr || leaders->is_pooled_in_pool || !leaders->is_active) {
		UtilityFunctions::push_error("BulletSpawner2D::shoot_escorts: leaders must be a BulletVolley2D with flying bullets, nothing fired.");
		return false;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory != nullptr && leaders->bullet_factory != factory) {
		UtilityFunctions::push_error("BulletSpawner2D::shoot_escorts: leaders belongs to another BulletFactory2D than this spawner, nothing fired.");
		return false;
	}
	return fire_escorts_for(*leaders, escort);
}

bool BulletSpawner2D::fire_escorts_for(BulletVolley2D &leaders, const Ref<BulletEscort2D> &escort) {
	EscortShot2D shot;
	shot.leaders_id = leaders.get_instance_id();
	shot.leaders_life = leaders.get_life_id();
	shot.escort = escort;
	if (shot.escort.is_null()) {
		shot.escort.instantiate();
	}
	const bool turned = shot.escort->get_turn_with_leader();
	shot.leaders = leaders.all_bullets_enabled_set.get_active_indexes();
	std::sort(shot.leaders.begin(), shot.leaders.end());
	for (const int leader : shot.leaders) {
		const Vector2 ahead = turned ? leaders.bullet_flight_heading(leader, Vector2(1, 0)) : Vector2(1, 0);
		shot.poses.emplace_back(ahead, Vector2(-ahead.y, ahead.x), leaders.all_cached_instance_origin[(size_t)leader]);
	}
	const uint64_t self_id = get_instance_id();
	EscortShot2D *const outer = escort_shot; // a handler of the running shot called: refused below
	bool fired = false;
	while (shot.next < shot.poses.size()) { // one volley, unless it outgrows the bullet limit
		const size_t begun = shot.next;
		escort_shot = &shot;
		const bool ok = shoot_from(shot.poses[begun]);
		if (user_code_freed2d(this, self_id)) {
			return ok || fired;
		}
		escort_shot = outer;
		fired = fired || ok;
		if (!ok || shot.next == begun) {
			break;
		}
	}
	return fired;
}

void BulletSpawner2D::collect_shot(std::vector<Transform2D> &r_transforms) {
	if (escort_shot == nullptr) {
		PatternSpawner2D::collect_shot(r_transforms);
		return;
	}
	// The pattern as it stands around a bullet flying right, turned as a whole:
	// so also those turn that never follow their spawner (a line, rain).
	EscortShot2D &shot = *escort_shot;
	const size_t limit = (size_t)pattern_max_bullets();
	const bool offset_turns = spawn_position_offset_space == SPAWN_OFFSET_LOCAL;
	std::vector<Transform2D> around;
	std::vector<real_t> speed_shares;
	r_transforms.clear();
	shot.leader_of.clear();
	for (; shot.next < shot.poses.size(); ++shot.next) {
		const Transform2D &pose = shot.poses[shot.next];
		const Vector2 middle = pose.get_origin();
		shot_pose = Transform2D(0.0, middle);
		collect_spawn_transforms_native(false, around);
		if (shot_owner_dying() || around.empty() || (!r_transforms.empty() && r_transforms.size() + around.size() > limit)) {
			break; // the rest gets a volley of its own
		}
		const Transform2D turn(pose.columns[0], pose.columns[1], Vector2());
		const Vector2 to = middle + (offset_turns ? turn.xform(spawn_position_offset) : spawn_position_offset);
		for (Transform2D &slot : around) {
			slot.columns[2] -= middle;
			slot = turn * slot;
			slot.columns[2] += to;
		}
		r_transforms.insert(r_transforms.end(), around.begin(), around.end());
		speed_shares.insert(speed_shares.end(), shape_burst_shares.begin(), shape_burst_shares.end());
		shot.leader_of.insert(shot.leader_of.end(), around.size(), shot.leaders[shot.next]);
	}
	shape_burst_shares = std::move(speed_shares);
}

void BulletSpawner2D::apply_volley_escort(BulletVolley2D *volley) {
	if (escort_shot == nullptr) {
		return;
	}
	BulletVolley2D *leaders = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(escort_shot->leaders_id)));
	if (leaders == nullptr || !leaders->is_active || leaders->get_life_id() != escort_shot->leaders_life) {
		return; // a pre_shoot handler took them out: ordinary bullets
	}
	escort_shot->leader_of.resize((size_t)volley->get_amount_bullets(), -1);
	volley->escort_attach(*leaders, escort_shot->escort, escort_shot->leader_of, nullptr, true);
}

} // namespace BlastBullets2D
