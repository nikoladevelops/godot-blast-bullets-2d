// LaserSpawner2D: what a shot fires as lasers (one LaserVolley2D per shot,
// riding this spawner while follow_spawner is on), graze and sound arming,
// the Laser Targeting group (Track / Lock On), the orphan policy, warnings,
// explain and the inspector. Everything about where and when to fire is the
// base's (PatternSpawner2D).

#include "bullet_spawner/laser_spawner2d.hpp"
#include "core/periodic_wait2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/user_code_scope2d.hpp"

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/spawn_report2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "laser/laser_volley2d.hpp"
#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

// ---- Settings -----------------------------------------------------------------------------

void LaserSpawner2D::connect_laser_data(bool connect) {
	if (laser_data.is_null()) {
		return;
	}
	const Callable on_changed = callable_mp_safe(this, &LaserSpawner2D::_on_laser_data_changed);
	const StringName changed("changed");
	const bool connected = laser_data->is_connected(changed, on_changed);
	if (connect && !connected) {
		laser_data->connect(changed, on_changed);
	} else if (!connect && connected) {
		laser_data->disconnect(changed, on_changed);
	}
}

void LaserSpawner2D::_on_laser_data_changed() {
	queue_warm_up();
	on_config_changed();
	rebuild_preview(); // the preview beams are the laser's length
	refresh_process_state(); // Track / Lock On may need the retarget loop now
}

void LaserSpawner2D::set_laser_data(const Ref<LaserData2D> &value) {
	if (laser_data == value) {
		return;
	}
	// Dropping the old member Ref below can destroy a script resource: its
	// NOTIFICATION_PREDELETE is user code that may free this spawner (proven
	// under ASan). The id is captured first; nothing after the drop may read
	// `this` while the check fails.
	const uint64_t self_id = get_instance_id();
	connect_laser_data(false);
	laser_data = value;
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	connect_laser_data(true);
	queue_warm_up();
	on_config_changed();
	rebuild_preview();
	refresh_process_state();
}

void LaserSpawner2D::set_orphaned_lasers(OrphanedLasers value) {
	if (value < ORPHANED_LASERS_FADE_OUT || value > ORPHANED_LASERS_REMOVE) {
		UtilityFunctions::push_error("LaserSpawner2D: orphaned_lasers must be 0 (Fade Out), 1 (Keep Firing), 2 (Hand To Factory) or 3 (Remove), keeping the old value.");
		return;
	}
	orphaned_lasers = value;
}

void LaserSpawner2D::set_max_live_lasers(int value) {
	if (value < 0) {
		UtilityFunctions::push_error("LaserSpawner2D: max_live_lasers must be >= 0 (0 = no limit), keeping the old value.");
		return;
	}
	max_live_lasers = value;
}

void LaserSpawner2D::set_laser_target_source(LaserTargetSource value) {
	if (value < LASER_TARGET_NONE || value > LASER_TARGET_TURRET) {
		UtilityFunctions::push_error("LaserSpawner2D: laser_target_source must be 0 (None), 1 (Node Group), 2 (Node Path), 3 (Mouse), 4 (Global Position), 5 (Node Name), 6 (Node Children) or 7 (Turret), keeping the old value.");
		return;
	}
	if (laser_target_source == value) {
		return; // same value: not a configuration change
	}
	laser_target_source = value;
	notify_property_list_changed();
	on_config_changed();
	refresh_process_state(); // the Mouse source reads the cursor every frame
}

void LaserSpawner2D::set_laser_target_group(const StringName &value) {
	if (laser_target_group == value) {
		return; // same value: not a configuration change
	}
	laser_target_group = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_filter_group(const StringName &value) {
	if (laser_target_filter_group == value) {
		return; // same value: not a configuration change
	}
	laser_target_filter_group = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_path(const NodePath &value) {
	if (!node_path_type_ok<Node2D>(this, value, "laser_target_path", "Node2D")) {
		return;
	}
	if (laser_target_path == value) {
		return; // same value: not a configuration change
	}
	laser_target_path = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_position(const Vector2 &value) {
	if (!value.is_finite()) {
		UtilityFunctions::push_error("LaserSpawner2D: laser_target_position must be finite, keeping the old value.");
		return;
	}
	laser_target_position = value;
}

void LaserSpawner2D::set_laser_retarget_interval_sec(double value) {
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("LaserSpawner2D: laser_retarget_interval_sec must be finite and >= 0 (0 = only when fired), keeping the old value.");
		return;
	}
	const double old = laser_retarget_interval_sec;
	laser_retarget_interval_sec = value;
	// A new period starts its countdown; the same one (a script writing its
	// config every frame) never restarts it, a shorter one cuts a longer wait.
	if (!(old > 0.0) || retarget_time_left > value) {
		retarget_time_left = value;
	}
	refresh_process_state();
}

void LaserSpawner2D::set_laser_target_node_name(const String &value) {
	if (laser_target_node_name == value) {
		return; // same value: not a configuration change
	}
	laser_target_node_name = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_name_match_mode(HomingNodeNameMatch value) {
	if (value < HOMING_NAME_MATCH_EXACT || value > HOMING_NAME_MATCH_ENDS_WITH) {
		UtilityFunctions::push_error("LaserSpawner2D: invalid laser_target_name_match_mode, keeping the old value.");
		return;
	}
	if (laser_target_name_match_mode == value) {
		return; // same value: not a configuration change
	}
	laser_target_name_match_mode = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_name_case_sensitive(bool value) {
	if (laser_target_name_case_sensitive == value) {
		return; // same value: not a configuration change
	}
	laser_target_name_case_sensitive = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_children_parent_path(const NodePath &value) {
	if (laser_target_children_parent_path == value) {
		return; // same value: not a configuration change
	}
	laser_target_children_parent_path = value;
	on_config_changed();
}

void LaserSpawner2D::set_laser_target_children_recursive(bool value) {
	if (laser_target_children_recursive == value) {
		return; // same value: not a configuration change
	}
	laser_target_children_recursive = value;
	on_config_changed();
}

bool LaserSpawner2D::apply_payload_override(const Variant &value) {
	const Ref<LaserData2D> data = value;
	if (data.is_null()) {
		return false;
	}
	set_laser_data(data);
	return true;
}

// ---- Live lasers ----------------------------------------------------------------------------

void LaserSpawner2D::collect_owned(std::vector<LaserVolley2D *> &r_out, bool firing_only) const {
	r_out.clear();
	// Every factory it may own lasers in (it fired into one, was pointed at
	// another, or adopted a laser of a third): the ones in the tree plus its
	// own, like the orphan policy at PREDELETE. No user code runs here.
	std::vector<BulletFactory2D *> factories = BulletFactory2D::factories_in_tree;
	BulletFactory2D *own = get_bullet_factory();
	if (own != nullptr && std::find(factories.begin(), factories.end(), own) == factories.end()) {
		factories.push_back(own);
	}
	std::vector<LaserVolley2D *> found;
	for (BulletFactory2D *factory : factories) {
		if (factory == nullptr || factory->get_is_tearing_down()) {
			continue;
		}
		factory->collect_lasers_owned_by(get_instance_id(), found, firing_only);
		r_out.insert(r_out.end(), found.begin(), found.end());
	}
}

void LaserSpawner2D::on_teleported_owned(const Vector2 &jump, bool carry) {
	// Beams riding this spawner jump with it; with carry, every laser it
	// fired moves too. No user code runs (geometry only).
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned, false); // a fading beam still draws: carry it along
	for (LaserVolley2D *laser : owned) {
		laser->shift_with_owner(jump, carry);
	}
}

void LaserSpawner2D::on_interpolation_reset() {
	if (!is_inside_tree()) {
		return;
	}
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned, false);
	for (LaserVolley2D *laser : owned) {
		laser->note_owner_jump();
	}
}

Array LaserSpawner2D::get_live_lasers() const {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	Array out;
	for (LaserVolley2D *laser : owned) {
		out.push_back(laser);
	}
	return out;
}

bool LaserSpawner2D::adopt_live_laser(const Variant &laser) {
	LaserVolley2D *l = nullptr;
	if (!live_argument2d<LaserVolley2D>(laser, "adopt_live_laser", "laser", "LaserVolley2D", l)) {
		return false;
	}
	if (l == nullptr) {
		UtilityFunctions::push_error("LaserSpawner2D::adopt_live_laser: instance is null.");
		return false;
	}
	if (!l->is_laser_active() || l->is_pooled()) {
		UtilityFunctions::push_error("LaserSpawner2D::adopt_live_laser: instance is not firing (finished, pooled or never fired).");
		return false;
	}
	if (l->is_queued_for_deletion()) {
		UtilityFunctions::push_error("LaserSpawner2D::adopt_live_laser: instance is queued for deletion.");
		return false;
	}
	l->owner_spawner_id = get_instance_id();
	return true;
}

int LaserSpawner2D::get_live_laser_count() const {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	return (int)owned.size();
}

int LaserSpawner2D::end_live_lasers(bool fade) {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	for (LaserVolley2D *laser : owned) {
		laser->end_laser(fade); // no user code
	}
	return (int)owned.size();
}

bool LaserSpawner2D::aims_at_targets() const {
	return laser_data.is_valid() && laser_data->aim != LaserData2D::LASER_AIM_PATTERN && laser_target_source != LASER_TARGET_NONE;
}

Array LaserSpawner2D::resolve_laser_targets() const {
	Array out;
	if (!is_inside_tree()) {
		return out;
	}
	switch (laser_target_source) {
		case LASER_TARGET_NODE_GROUP: {
			if (laser_target_group.is_empty()) {
				break;
			}
			const World2D *world = target_world();
			const TypedArray<Node> members = get_tree()->get_nodes_in_group(laser_target_group);
			for (int i = 0; i < members.size(); ++i) {
				Node2D *node = Object::cast_to<Node2D>(members[i]);
				Vector2 at;
				// THE target filter (homing, graze): never this spawner's own subtree.
				if (node == nullptr || node == this || is_ancestor_of(node) || !target_node_usable2d(node, world, at)) {
					continue;
				}
				if (!laser_target_filter_group.is_empty() && !node->is_in_group(laser_target_filter_group)) {
					continue;
				}
				out.push_back(node);
			}
		} break;
		case LASER_TARGET_NODE_PATH: {
			Node2D *node = laser_target_path.is_empty() ? nullptr : Object::cast_to<Node2D>(get_node_or_null(laser_target_path));
			Vector2 at;
			if (node != nullptr && node != this && target_node_usable2d(node, target_world(), at) && (laser_target_filter_group.is_empty() || node->is_in_group(laser_target_filter_group))) {
				out.push_back(node);
			}
		} break;
		case LASER_TARGET_MOUSE: {
			BulletFactory2D *factory = get_bullet_factory();
			if (factory != nullptr && factory->is_inside_tree()) {
				out.push_back(factory->get_global_mouse_position());
			}
		} break;
		case LASER_TARGET_GLOBAL_POSITION:
			out.push_back(laser_target_position);
			break;
		case LASER_TARGET_TURRET: {
			const Variant target = get_turret_target();
			if (target.get_type() != Variant::NIL) {
				out.push_back(target);
			}
		} break;
		case LASER_TARGET_NODE_NAME:
		case LASER_TARGET_NODE_CHILDREN: {
			// The scans of homing and graze: never into this spawner or a
			// bullet factory, THE target filter on every node found.
			const World2D *world = target_world();
			Array stack;
			auto skip = [this](Node *node) { return node == this || Object::cast_to<BulletFactory2D>(node) != nullptr; };
			auto visit = [&](Node2D *node) {
				Vector2 at;
				if (node != this && !is_ancestor_of(node) && target_node_usable2d(node, world, at)) {
					out.push_back(node);
				}
			};
			if (laser_target_source == LASER_TARGET_NODE_NAME) {
				if (laser_target_node_name.is_empty()) {
					break;
				}
				// Same root as the homing name scan: current_scene may be null.
				Node *root = get_tree()->get_current_scene();
				if (root == nullptr) {
					root = get_tree()->get_root();
				}
				scan_node2ds_by_name(root, laser_target_node_name, (int)laser_target_name_match_mode, laser_target_name_case_sensitive, laser_target_filter_group, stack, skip, visit);
				break;
			}
			Node *parent = laser_target_children_parent_path.is_empty() ? nullptr : get_node_or_null(laser_target_children_parent_path);
			if (parent == nullptr || parent == this || is_ancestor_of(parent) || node_in_bullet_factory2d(parent)) {
				break; // inside this spawner or a factory: nothing a scan may find
			}
			scan_node2d_children(parent, laser_target_children_recursive, laser_target_filter_group, stack, skip, visit);
		} break;
		default:
			break;
	}
	return out;
}

void LaserSpawner2D::assign_targets(LaserVolley2D *laser, const Array &targets) const {
	// Each beam: the candidate nearest to its muzzle (ties: the first found).
	for (int i = 0; i < laser->get_beam_count(); ++i) {
		const Vector2 muzzle = laser->get_beam_start(i);
		Variant best;
		real_t best_d = Math::INF;
		for (int k = 0; k < targets.size(); ++k) {
			const Variant t = targets[k];
			Vector2 at;
			if (t.get_type() == Variant::VECTOR2) {
				at = t;
			} else if (const Node2D *n = live_object2d<Node2D>(t)) {
				// By id, never through godot-cpp's Variant object operator: the
				// array may be carried across a resource PREDELETE (apply_to_
				// live_lasers) that freed a target.
				at = n->get_global_position();
			} else {
				continue;
			}
			const real_t d = muzzle.distance_squared_to(at);
			// The first usable candidate always beats none: past ~1.8e19 px a
			// squared distance overflows to INF, which never compares below.
			if (best.get_type() == Variant::NIL || d < best_d) {
				best_d = d;
				best = t;
			}
		}
		laser->set_beam_target(i, best);
	}
}

// A laser aims at targets by the data it was fired with: swapping the
// spawner's laser_data never changes how the lasers in flight aim.
static bool laser_aims_at_targets2d(const LaserVolley2D *laser) {
	const Ref<LaserData2D> data = laser->get_laser_data();
	return data.is_valid() && data->aim != LaserData2D::LASER_AIM_PATTERN;
}

Array LaserSpawner2D::live_laser_targets() const {
	// None finds nothing: every beam is left without a target, exactly like a
	// source that finds nobody (Track and Lock On fall back to the pattern).
	return laser_target_source == LASER_TARGET_NONE ? Array() : resolve_laser_targets();
}

int LaserSpawner2D::retarget_live_lasers() {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	Array targets;
	bool resolved = false;
	int done = 0;
	for (LaserVolley2D *laser : owned) {
		if (!laser_aims_at_targets2d(laser) || laser->is_tracking()) {
			continue; // a tracking laser picks its own targets
		}
		if (!resolved) {
			targets = live_laser_targets(); // no user code: the loop's pointers stay valid
			resolved = true;
		}
		assign_targets(laser, targets);
		++done;
	}
	return done;
}

int LaserSpawner2D::set_live_lasers_target(const Variant &target) {
	Array targets;
	if (target.get_type() == Variant::VECTOR2) {
		const Vector2 p = target;
		if (!Math::is_finite(p.x) || !Math::is_finite(p.y)) {
			UtilityFunctions::push_error("LaserSpawner2D::set_live_lasers_target: a Vector2 target must be finite, nothing changed.");
			return 0;
		}
		targets.push_back(p);
	} else if (Node2D *node = live_object2d<Node2D>(target)) {
		targets.push_back(node);
	} else {
		UtilityFunctions::push_error("LaserSpawner2D::set_live_lasers_target: target must be a live Node2D or a Vector2, nothing changed.");
		return 0;
	}
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	int done = 0;
	for (LaserVolley2D *laser : owned) {
		if (!laser_aims_at_targets2d(laser) || laser->is_tracking()) {
			continue;
		}
		assign_targets(laser, targets); // no user code
		++done;
	}
	return done;
}

int LaserSpawner2D::clear_live_lasers_targets() {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	int done = 0;
	for (LaserVolley2D *laser : owned) {
		if (!laser_aims_at_targets2d(laser) || laser->is_tracking()) {
			continue;
		}
		assign_targets(laser, Array());
		++done;
	}
	return done;
}

int LaserSpawner2D::apply_to_live_lasers(BitField<LiveVolleyGroup> groups) {
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	if (owned.empty()) {
		return 0;
	}
	const bool graze_group = groups.has_flag(LIVE_GRAZE);
	const bool sound_group = groups.has_flag(LIVE_SOUND);
	Array zones;
	bool graze_on = false;
	if (graze_group && graze_enabled && !graze_zones.is_empty()) {
		zones = spawner_graze_zones(graze_on);
		if (graze_on) {
		}
	}
	Array entries;
	bool sound_on = false;
	if (sound_group && sound_enabled && !sound_effects.is_empty()) {
		entries = spawner_sound_entries(sound_on);
	}
	const std::shared_ptr<GrazeDetector2D> listeners = sound_on ? sound_detector_ref() : nullptr;
	const bool retarget = groups.has_flag(LIVE_HOMING);
	const Array targets = retarget ? live_laser_targets() : Array();
	// Arming drops old user Resources (zones, sound entries): a script
	// resource's PREDELETE may free this spawner or another laser in the
	// snapshot. Walk (pointer, id) pairs and re-validate both after each
	// callback, like the bullet spawner's live legs (proven under ASan).
	const uint64_t self_id = get_instance_id();
	const std::shared_ptr<GrazeDetector2D> graze_listener = graze_group ? graze_detector_shared() : nullptr;
	const float volume_db = (float)sound_volume_db;
	std::vector<std::pair<LaserVolley2D *, uint64_t>> snapshot;
	snapshot.reserve(owned.size());
	for (LaserVolley2D *laser : owned) {
		snapshot.push_back({ laser, (uint64_t)laser->get_instance_id() });
	}
	int changed = 0;
	for (const std::pair<LaserVolley2D *, uint64_t> &entry : snapshot) {
		if (ObjectDB::get_instance(ObjectID(entry.second)) != (Object *)entry.first) {
			continue; // freed by an earlier resource callback
		}
		LaserVolley2D *laser = entry.first;
		if (!laser->is_laser_active() || laser->is_pooled() || laser->is_queued_for_deletion() || laser->owner_spawner_id != self_id) {
			continue;
		}
		bool touched = false;
		if (graze_group) {
			if (graze_on) {
				if (!laser->graze_armed_alike(zones, graze_listener)) {
					laser->graze_arm(zones, graze_listener);
					touched = true;
					if (user_code_freed2d(this, self_id)) {
						return changed; // a zone PREDELETE freed this spawner
					}
					if (laser->is_queued_for_deletion()) {
						continue; // refused free: it dies at frame end
					}
				}
			} else if (laser->is_graze_armed()) {
				laser->graze_clear();
				touched = true;
				if (user_code_freed2d(this, self_id)) {
					return changed;
				}
				if (laser->is_queued_for_deletion()) {
					continue;
				}
			}
		}
		if (sound_group) {
			if (sound_on) {
				if (!laser->sound_armed_alike(entries, listeners, volume_db)) {
					laser->sound_arm(entries, listeners, volume_db);
					touched = true;
					if (user_code_freed2d(this, self_id)) {
						return changed; // a sound PREDELETE freed this spawner
					}
					if (laser->is_queued_for_deletion()) {
						continue;
					}
				}
			} else if (laser->is_sound_armed()) {
				laser->sound_arm(Array(), nullptr, 0.0f);
				touched = true;
				if (user_code_freed2d(this, self_id)) {
					return changed;
				}
				if (laser->is_queued_for_deletion()) {
					continue;
				}
			}
		}
		if (groups.has_flag(LIVE_CLASH)) {
			const std::shared_ptr<ClashConfig2D> config = clash_config_for_shot();
			if (config != nullptr && laser->clash_config != config) {
				guarded_user_call2d(laser, laser->emit_guard, [&]() { laser->clash_config = config; });
				touched = true;
				if (user_code_freed2d(this, self_id)) {
					return changed; // a clash resource PREDELETE freed this spawner
				}
				if (laser->is_queued_for_deletion()) {
					continue;
				}
			}
		}
		if (retarget && laser_aims_at_targets2d(laser) && !laser->is_tracking()) { // a track() owns its targets
			assign_targets(laser, targets);
			touched = true;
		}
		changed += touched ? 1 : 0;
	}
	return changed;
}

// ---- Hooks ------------------------------------------------------------------------------------

double LaserSpawner2D::get_projectile_speed() const {
	if (laser_data.is_null() || laser_data->type == LaserData2D::LASER_BEAM) {
		return 0.0;
	}
	const BulletFactory2D *factory = get_bullet_factory();
	const double factory_time = factory != nullptr ? factory->get_time_scale() * factory->mask_time_factor(effective_shot_mask()) : 1.0;
	return tuning.speed(**laser_data) * get_fired_time_factor() * factory_time;
}

ShotRefusal2D LaserSpawner2D::shot_preflight(BulletFactory2D *factory) {
	sum_modifiers_for_shot();
	if (laser_data.is_null()) {
		return ShotRefusal2D::refuse("LaserSpawner2D::shoot_once: no laser_data assigned.", StringName("no_laser_data"), true);
	}
	// Soft cap: pause firing (not erroring) while it holds.
	if (max_live_lasers > 0 && get_live_laser_count() >= max_live_lasers) {
		return ShotRefusal2D::refuse(String(), StringName("over_budget"), true);
	}
	return ShotRefusal2D();
}

ShotResult2D LaserSpawner2D::fire_shot(std::vector<Transform2D> &transforms) {
	ShotResult2D result;
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		result.refusal = ShotRefusal2D::refuse("LaserSpawner2D::shoot_once: no BulletFactory2D assigned (bullet_factory_path).", StringName("no_factory"), true);
		return result;
	}
	// The muzzle offset moves every muzzle (like the bullets' spawn offset).
	// A following laser keeps it apart from its spawner-local slots: the spin
	// never turns it (bullets and the preview add it after the spin).
	const Vector2 offset = spawn_position_offset != Vector2(0, 0) ? resolve_spawn_offset_global() : Vector2();
	if (offset != Vector2(0, 0)) {
		for (Transform2D &t : transforms) {
			t.columns[2] += offset;
		}
	}
	// The muzzles ride this spawner's frame; a shoot_from shot (an emitter
	// bullet's) stays where it was fired.
	const uint64_t self_id = get_instance_id();
	const uint64_t anchor = shot_pose_active ? 0 : self_id;
	const Transform2D frame = get_shot_frame();
	// A refusal of the request comes back here (the factory's own words) and
	// goes through shoot_once's auto-fire error latch: once per misconfiguration.
	LaserVolley2D *laser = nullptr;
	String refusal_message;
	{
		SpawnReportCapture2D capture;
		laser = factory->spawn_laser_span(laser_data, transforms.data(), (int)transforms.size(), self_id, anchor, frame, "LaserSpawner2D::shoot_once", offset, false, shot_inherited_velocity(), tuning, gun_mask());
		refusal_message = capture.message;
	}
	if (laser == nullptr) {
		result.refusal = ShotRefusal2D::refuse(refusal_message, StringName("factory_refused"), !shot_owner_dying());
		return result;
	}
	if (shot_owner_dying()) {
		// User code inside the spawn (the laser's visibility_changed, a
		// node_added handler) freed this spawner: the free waits for the
		// latch. Like the bullet twin, the dying spawner configures nothing
		// and reports nothing; its PREDELETE applies orphaned_lasers to the
		// laser like to every other.
		result.refusal = ShotRefusal2D::refuse(String(), StringName("dropped"), false);
		return result;
	}
	// It moves from when the shot was due (exact spacing of timed shots).
	laser->first_tick_lead = shot_first_tick_lead(*factory);
	laser->first_tick_lead_factor = factory->laser_time_factor(*laser);
	laser->first_tick_due_frame = factory->first_tick_due_frame();
	// Graze, sound and targets before the first signal (no user code).
	if (graze_enabled && !graze_zones.is_empty()) {
		bool any = false;
		const Array zones = spawner_graze_zones(any);
		if (any) {
			laser->graze_arm(zones, graze_detector_shared());
		}
	}
	if (sound_enabled && !sound_effects.is_empty()) {
		bool any = false;
		const Array entries = spawner_sound_entries(any);
		if (any) {
			laser->sound_arm(entries, sound_detector_ref(), (float)sound_volume_db);
		}
	}
	// Clash: the beams become a clash body for bullets (no user code: a fresh
	// laser holds no config to drop).
	laser->clash_config = clash_config_for_shot();
	warn_aim_mismatch_once();
	if (aims_at_targets()) {
		assign_targets(laser, resolve_laser_targets());
	}
	if (auto_fire_in_progress && fires_burning_shots()) {
		laser->set_active_time_left(0.0); // until put_out
		burning_id = laser->get_instance_id();
		burning_life = laser->get_life_id();
	}
	const int shot_number = cadence.count_shot();
	count_actor_shot();
	const int beams = laser->get_beam_count();
	const uint32_t cadence_before = cadence.serial;
	emit_on2d(this, "laser_fired", laser, shot_number);
	result.cadence_replaced = cadence_before != cadence.serial;
	result.amount = beams;
	return result;
}

bool LaserSpawner2D::fires_burning_shots() const {
	return keep_burning && laser_data.is_valid() && laser_data->type == LaserData2D::LASER_BEAM;
}

LaserVolley2D *LaserSpawner2D::burning_laser() const {
	LaserVolley2D *laser = burning_id != 0 ? Object::cast_to<LaserVolley2D>(ObjectDB::get_instance(ObjectID(burning_id))) : nullptr;
	const bool lit = laser != nullptr && laser->get_life_id() == burning_life && laser->is_laser_active() && laser->get_phase() < LaserVolley2D::PHASE_FADING;
	return lit && laser->owner_spawner_id == get_instance_id() && !laser->is_queued_for_deletion() ? laser : nullptr;
}

void LaserSpawner2D::put_out() {
	if (LaserVolley2D *laser = burning_laser()) {
		laser->end_laser(true); // no user code
	}
	burning_id = 0;
}

bool LaserSpawner2D::needs_process_owned() const {
	if (burning_id != 0) {
		return true;
	}
	// The Mouse and the Turret are read every frame; every other source (a Global Position
	// too: a script may move it) is re-picked on the retarget interval.
	if (laser_target_source == LASER_TARGET_NONE || !(reads_target_every_frame() || laser_retarget_interval_sec > 0.0)) {
		return false;
	}
	if (aims_at_targets()) {
		return true;
	}
	// The lasers in flight keep the aim they were fired with: a Track /
	// Lock On one keeps the loop awake after laser_data turned to the pattern.
	std::vector<LaserVolley2D *> owned;
	collect_owned(owned);
	for (const LaserVolley2D *laser : owned) {
		if (laser_aims_at_targets2d(laser)) {
			return true;
		}
	}
	return false;
}

bool LaserSpawner2D::process_owned(double delta) {
	if (burning_id != 0) {
		const LaserVolley2D *laser = burning_laser();
		if (laser == nullptr || !fires_burning_shots() || !cadence.shooting_enabled || held_by_turret() || laser->get_laser_data() != laser_data) {
			put_out();
		}
	}
	// retarget_live_lasers picks the aiming lasers by their own data (and
	// resolves nothing while none aims).
	if (laser_target_source == LASER_TARGET_NONE) {
		return true;
	}
	if (reads_target_every_frame()) {
		retarget_live_lasers(); // no user code
		return true;
	}
	if (laser_retarget_interval_sec > 0.0) {
		retarget_time_left -= delta;
		if (retarget_time_left <= PERIODIC_EPSILON2D) {
			retarget_time_left = next_periodic_wait2d(retarget_time_left, laser_retarget_interval_sec);
			retarget_live_lasers();
		}
	}
	return true;
}

void LaserSpawner2D::restart_owned_clocks() {
	retarget_time_left = laser_retarget_interval_sec;
}

void LaserSpawner2D::on_predelete_owned(BulletFactory2D *factory) {
	put_out(); // whatever becomes of its lasers: this one had no end of its own
	if (factory == nullptr) {
		return;
	}
	std::vector<LaserVolley2D *> owned;
	factory->collect_lasers_owned_by(get_instance_id(), owned, false); // a fading beam's finish still routes
	for (LaserVolley2D *laser : owned) {
		switch (orphaned_lasers) {
			case ORPHANED_LASERS_FADE_OUT:
				laser->end_laser(true);
				break;
			case ORPHANED_LASERS_HAND_TO_FACTORY:
				// Factory-owned from now on (like a handed-over volley): its
				// signals reach the factory and it is listed as the factory's.
				laser->owner_spawner_id = 0;
				break;
			case ORPHANED_LASERS_REMOVE:
				laser->end_laser(false);
				break;
			default:
				break; // Keep Firing: silent orphans
		}
	}
}

real_t LaserSpawner2D::preview_beam_length() const {
	return laser_data.is_valid() ? (real_t)tuning.length(**laser_data) : (real_t)-1.0;
}

real_t LaserSpawner2D::preview_beam_width() const {
	return laser_data.is_valid() ? (real_t)tuning.width(**laser_data) : (real_t)-1.0;
}

void LaserSpawner2D::append_payload_warnings(PackedStringArray &r_warnings) const {
	if (laser_data.is_null()) {
		r_warnings.push_back("laser_data is empty: the spawner fires nothing. Assign a LaserData2D.");
	}
	if (keep_burning && laser_data.is_valid() && laser_data->type != LaserData2D::LASER_BEAM) {
		r_warnings.push_back("keep_burning works with a Beam only: laser_data's type fires shot by shot.");
	}
	modifiers.append_warnings(r_warnings);
}

void LaserSpawner2D::append_setup_warnings(PackedStringArray &r_warnings) const {
	if (laser_data.is_null()) {
		return;
	}
	const String mismatch = aim_mismatch_warning();
	if (!mismatch.is_empty() && laser_target_source == LASER_TARGET_NONE) {
		r_warnings.push_back(mismatch);
	}
	if (laser_target_source == LASER_TARGET_NODE_GROUP && laser_target_group.is_empty()) {
		r_warnings.push_back("laser_target_source is Node Group but laser_target_group is empty: the lasers have no target.");
	}
	if (laser_target_source == LASER_TARGET_NODE_PATH && laser_target_path.is_empty()) {
		r_warnings.push_back("laser_target_source is Node Path but laser_target_path is empty: the lasers have no target.");
	}
	if (laser_target_source == LASER_TARGET_NODE_NAME && laser_target_node_name.is_empty()) {
		r_warnings.push_back("laser_target_source is Node Name but laser_target_node_name is empty: the lasers have no target.");
	}
	if (laser_target_source == LASER_TARGET_NODE_CHILDREN && laser_target_children_parent_path.is_empty()) {
		r_warnings.push_back("laser_target_source is Node Children but laser_target_children_parent_path is empty: the lasers have no target.");
	}
	if (laser_target_source == LASER_TARGET_TURRET && is_inside_tree() && !actor_id && BulletTurret2D::above(*this) == nullptr) {
		r_warnings.push_back("laser_target_source is Turret but the spawner is not under a BulletTurret2D: the lasers have no target.");
	}
	if (!mismatch.is_empty() && laser_target_source != LASER_TARGET_NONE) {
		r_warnings.push_back(mismatch);
	}
}

String LaserSpawner2D::aim_mismatch_warning() const {
	if (laser_data.is_null()) {
		return String();
	}
	const bool aims = laser_data->aim != LaserData2D::LASER_AIM_PATTERN;
	if (aims && laser_target_source == LASER_TARGET_NONE) {
		return "laser_data aims with Track or Lock On but laser_target_source is None: the beams keep their pattern direction.";
	}
	if (!aims && laser_target_source != LASER_TARGET_NONE && laser_data->get_instance_id() != weapon_data_id) {
		return "laser_target_source is set but laser_data aims along the pattern: set its aim to Track or Lock On to use the targets.";
	}
	return String();
}

void LaserSpawner2D::warn_aim_mismatch_once() {
	// The editor shows it as a setup warning; a game started without the
	// editor open hears it once at the first shot of each mismatch.
	const String warning = aim_mismatch_warning();
	if (warning.is_empty()) {
		warned_aim_key = 0;
		return;
	}
	const uint64_t key = ((uint64_t)laser_data->get_instance_id() * 31u + (uint64_t)laser_data->aim) * 31u + (uint64_t)laser_target_source + 1u;
	if (key == warned_aim_key) {
		return;
	}
	warned_aim_key = key;
	UtilityFunctions::push_warning("LaserSpawner2D: " + warning);
}

PackedStringArray LaserSpawner2D::debug_explain_features() const {
	PackedStringArray out;
	if (laser_data.is_null()) {
		out.push_back("Lasers: no laser_data, nothing fires.");
	} else {
		static const char *const types[] = { "beam", "bolt", "curvy laser" };
		const LaserData2D *d = laser_data.ptr();
		String line = String("Lasers: every shot fires a ") + types[Math::clamp((int)d->type, 0, 2)] + " per pattern slot, " + String::num(tuning.length(*d), 0) + " px long";
		line += d->active_sec > 0.0 ? String(", active ") + String::num(tuning.active_sec(*d), 2) + " s" : String(", active until ended");
		if (tuning.charge_sec(*d) > 0.0) {
			line += String(" after a ") + String::num(tuning.charge_sec(*d), 2) + " s warning";
		}
		line += ".";
		if (tuning.wall_mask(*d) != 0) {
			line += tuning.reflections(*d) > 0 ? String(" Walls reflect it ") + String::num_int64(tuning.reflections(*d)) + " time(s)." : String(" Walls stop it.");
		}
		if (d->pierce_limit > 0) {
			line += String(" It hits ") + String::num_int64(tuning.pierce_limit(*d)) + " target(s) at most.";
		}
		out.push_back(line);
		if (d->aim == LaserData2D::LASER_AIM_PATTERN) {
			out.push_back(laser_target_source == LASER_TARGET_NONE ? String("Laser Targeting: the beams point along the pattern.") : String("Laser Targeting: the beams point along the pattern; laser_target_source is ignored until laser_data's aim is Track or Lock On."));
		} else if (laser_target_source == LASER_TARGET_NONE) {
			out.push_back("Laser Targeting: Track or Lock On without a target source: the beams point along the pattern.");
		} else {
			static const char *const sources[] = { "", "the nearest member of the target group", "the node at laser_target_path", "the mouse", "laser_target_position", "the nearest node named like laser_target_node_name", "the nearest child of laser_target_children_parent_path", "the target of its BulletTurret2D" };
			// How the source is read: the mouse every frame, a position as it is
			// set, node sources at the shot and on the retarget interval.
			String read = ".";
			if (reads_target_every_frame()) {
				read = ", read every frame.";
			} else if (laser_target_source != LASER_TARGET_GLOBAL_POSITION && laser_retarget_interval_sec > 0.0) {
				read = String(", re-picked every ") + String::num(laser_retarget_interval_sec, 2) + " s.";
			}
			out.push_back(String("Laser Targeting: each beam ") + (d->aim == LaserData2D::LASER_AIM_LOCK_ON ? "ends on " : "turns toward ") + sources[(int)laser_target_source] + read);
		}
	}
	out.push_back(graze_enabled ? String("Graze: on, the beams graze by their distance to the targets.") : String("Graze: off."));
	out.push_back(sound_enabled ? String("Sound: on.") : String("Sound: off."));
	for (const String &warning : get_setup_warnings()) {
		out.push_back("Warning: " + warning);
	}
	return out;
}

void LaserSpawner2D::_validate_property(PropertyInfo &p_property) const {
	const String name = p_property.name;
	if ((!name.begins_with("laser_target_") && name != "laser_retarget_interval_sec") || name == "laser_target_source") {
		return;
	}
	bool show = laser_target_source != LASER_TARGET_NONE;
	const bool node_source = laser_target_source == LASER_TARGET_NODE_GROUP || laser_target_source == LASER_TARGET_NODE_PATH || laser_target_source == LASER_TARGET_NODE_NAME || laser_target_source == LASER_TARGET_NODE_CHILDREN;
	if (name == "laser_retarget_interval_sec") {
		// Nodes move and come and go: re-picking them is worth it; the point
		// sources are read live (the mouse) or never change (a position).
		show = node_source;
	} else if (name == "laser_target_group") {
		show = laser_target_source == LASER_TARGET_NODE_GROUP;
	} else if (name == "laser_target_filter_group") {
		show = node_source;
	} else if (name == "laser_target_node_name" || name == "laser_target_name_match_mode" || name == "laser_target_name_case_sensitive") {
		show = laser_target_source == LASER_TARGET_NODE_NAME;
	} else if (name == "laser_target_children_parent_path" || name == "laser_target_children_recursive") {
		show = laser_target_source == LASER_TARGET_NODE_CHILDREN;
	} else if (name == "laser_target_path") {
		show = laser_target_source == LASER_TARGET_NODE_PATH;
	} else if (name == "laser_target_position") {
		show = laser_target_source == LASER_TARGET_GLOBAL_POSITION;
	}
	if (!show) {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

#define LASER_SPAWNER_BIND(NAME, VARIANT, HINT, HINT_STRING)                            \
	ClassDB::bind_method(D_METHOD("get_" #NAME), &LaserSpawner2D::get_##NAME);          \
	ClassDB::bind_method(D_METHOD("set_" #NAME, "value"), &LaserSpawner2D::set_##NAME); \
	ADD_PROPERTY(PropertyInfo(Variant::VARIANT, #NAME, HINT, HINT_STRING), "set_" #NAME, "get_" #NAME);

void LaserSpawner2D::_bind_methods() {
	// Inspector layout: Setup, what a shot fires (Lasers), where and when,
	// how the beams aim (Laser Targeting), then the shared Graze / Sound and
	// the editor-facing groups. A laser draws no collision rings and reads
	// only each slot's position and angle (no scale randomization).
	const StringName cls = get_class_static();
	static const SpawnerPropertyFilter2D laser_skip = {
		"preview_draw_collision_rings", "preview_collision_ring_color", "preview_collision_ring_width",
		"bullet_scale_mode", "bullet_scale_min", "bullet_scale_max", "bullet_scale_min_xy", "bullet_scale_max_xy"
	};
	bind_spawner_group(cls, SPAWNER_GROUP_SETUP);
	ADD_GROUP("Lasers", "");
	// Editor only (never saved): choosing a weapon writes its settings.
	ClassDB::bind_method(D_METHOD("choose_weapon", "weapon"), &LaserSpawner2D::choose_weapon);
	ClassDB::bind_method(D_METHOD("get_weapon_preset"), &LaserSpawner2D::get_weapon_preset);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "weapon_preset", PROPERTY_HINT_ENUM, weapon_menu2d(laser_weapons2d()), PROPERTY_USAGE_EDITOR), "choose_weapon", "get_weapon_preset");
	ClassDB::bind_method(D_METHOD("apply_weapon_preset", "weapon", "color"), &LaserSpawner2D::apply_weapon_preset, DEFVAL(Color(0, 0, 0, 0)));
	ClassDB::bind_static_method("LaserSpawner2D", D_METHOD("get_weapon_preset_names"), &LaserSpawner2D::get_weapon_preset_names);
	ClassDB::bind_static_method("LaserSpawner2D", D_METHOD("get_weapon_preset_settings", "weapon", "color"), &LaserSpawner2D::get_weapon_preset_settings, DEFVAL(Color(0, 0, 0, 0)));
	LASER_SPAWNER_BIND(laser_data, OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "LaserData2D")
	LASER_SPAWNER_BIND(keep_burning, BOOL, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(modifiers, ARRAY, PROPERTY_HINT_ARRAY_TYPE, "LaserModifiers2D")
	LASER_SPAWNER_BIND(orphaned_lasers, INT, PROPERTY_HINT_ENUM, "Fade Out,Keep Firing,Hand To Factory,Remove")
	LASER_SPAWNER_BIND(max_live_lasers, INT, PROPERTY_HINT_RANGE, "0,64,1,or_greater")
	bind_spawner_group(cls, SPAWNER_GROUP_PATTERNS);
	bind_spawner_group(cls, SPAWNER_GROUP_SHOOTING);
	bind_spawner_group(cls, SPAWNER_GROUP_TIME);
	bind_spawner_group(cls, SPAWNER_GROUP_SPIN);
	bind_spawner_group(cls, SPAWNER_GROUP_RANDOMIZATION, laser_skip);
	ADD_GROUP("Laser Targeting", "");
	LASER_SPAWNER_BIND(laser_target_source, INT, PROPERTY_HINT_ENUM, "None,Node Group,Node Path,Mouse,Global Position,Node Name,Node Children,Turret")
	LASER_SPAWNER_BIND(laser_target_group, STRING_NAME, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_filter_group, STRING_NAME, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_path, NODE_PATH, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node2D")
	LASER_SPAWNER_BIND(laser_target_position, VECTOR2, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_node_name, STRING, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_name_match_mode, INT, PROPERTY_HINT_ENUM, "Exact,Contains,Starts With,Ends With")
	LASER_SPAWNER_BIND(laser_target_name_case_sensitive, BOOL, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_children_parent_path, NODE_PATH, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_target_children_recursive, BOOL, PROPERTY_HINT_NONE, "")
	LASER_SPAWNER_BIND(laser_retarget_interval_sec, FLOAT, PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s")
	bind_spawner_group(cls, SPAWNER_GROUP_CLASH);
	bind_spawner_group(cls, SPAWNER_GROUP_GRAZE);
	bind_spawner_group(cls, SPAWNER_GROUP_SOUND, SpawnerPropertyFilter2D(), "LaserSoundData2D");
	bind_spawner_group(cls, SPAWNER_GROUP_PREVIEW, laser_skip);
	bind_spawner_group(cls, SPAWNER_GROUP_MOVEMENT);
	bind_spawner_group(cls, SPAWNER_GROUP_PERFORMANCE);

	ClassDB::bind_method(D_METHOD("get_live_lasers"), &LaserSpawner2D::get_live_lasers);
	ClassDB::bind_method(D_METHOD("adopt_live_laser", "laser"), &LaserSpawner2D::adopt_live_laser);
	ClassDB::bind_method(D_METHOD("get_live_laser_count"), &LaserSpawner2D::get_live_laser_count);
	ClassDB::bind_method(D_METHOD("end_live_lasers", "fade"), &LaserSpawner2D::end_live_lasers, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("retarget_live_lasers"), &LaserSpawner2D::retarget_live_lasers);
	ClassDB::bind_method(D_METHOD("set_live_lasers_target", "target"), &LaserSpawner2D::set_live_lasers_target);
	ClassDB::bind_method(D_METHOD("clear_live_lasers_targets"), &LaserSpawner2D::clear_live_lasers_targets);
	ClassDB::bind_method(D_METHOD("apply_to_live_lasers", "groups"), &LaserSpawner2D::apply_to_live_lasers, DEFVAL(LIVE_ALL));
	ClassDB::bind_method(D_METHOD("resolve_laser_targets"), &LaserSpawner2D::resolve_laser_targets);
	ClassDB::bind_method(D_METHOD("debug_explain_features"), &LaserSpawner2D::debug_explain_features);

	// The laser signals, like the factory's (a spawner's lasers signal here,
	// never on the factory; grazes then bubble to the factory too).
	ADD_SIGNAL(MethodInfo("laser_fired",
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "shot_index")));
	ADD_SIGNAL(MethodInfo("laser_phase_changed",
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "phase")));
	ADD_SIGNAL(MethodInfo("laser_pierce_started",
			PropertyInfo(Variant::OBJECT, "target"),
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("laser_pierce_ended",
			PropertyInfo(Variant::OBJECT, "target"),
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index")));
	ADD_SIGNAL(MethodInfo("laser_hit",
			PropertyInfo(Variant::OBJECT, "target"),
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("laser_wall_hit",
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::VECTOR2, "position"),
			PropertyInfo(Variant::VECTOR2, "normal")));
	ADD_SIGNAL(MethodInfo("laser_finished",
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D")));
	// A bolt or curvy head left the despawn bounds (spent there).
	ADD_SIGNAL(MethodInfo("laser_despawned",
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("laser_grazed",
			PropertyInfo(Variant::OBJECT, "target"),
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::OBJECT, "zone", PROPERTY_HINT_RESOURCE_TYPE, "GrazeZone2D"),
			PropertyInfo(Variant::INT, "ring_index")));
	ADD_SIGNAL(MethodInfo("laser_graze_exited",
			PropertyInfo(Variant::OBJECT, "target"),
			PropertyInfo(Variant::OBJECT, "laser", PROPERTY_HINT_RESOURCE_TYPE, "LaserVolley2D"),
			PropertyInfo(Variant::INT, "beam_index"),
			PropertyInfo(Variant::OBJECT, "zone", PROPERTY_HINT_RESOURCE_TYPE, "GrazeZone2D"),
			PropertyInfo(Variant::INT, "deepest_ring_index")));

	BIND_ENUM_CONSTANT(WEAPON_NONE);
	BIND_ENUM_CONSTANT(WEAPON_LASER_RIFLE);
	BIND_ENUM_CONSTANT(WEAPON_LASER_BEAM);
	BIND_ENUM_CONSTANT(WEAPON_FLAME_JET);
	BIND_ENUM_CONSTANT(WEAPON_FREEZE_RAY);
	BIND_ENUM_CONSTANT(WEAPON_WATER_JET);
	BIND_ENUM_CONSTANT(WEAPON_ACID_STREAM);
	BIND_ENUM_CONSTANT(WEAPON_TESLA_COIL);
	BIND_ENUM_CONSTANT(WEAPON_RAIL_GUN);
	BIND_ENUM_CONSTANT(WEAPON_DEATH_RAY);
	BIND_ENUM_CONSTANT(WEAPON_PLASMA_SNAKE);
	BIND_ENUM_CONSTANT(WEAPON_PRISM);
	BIND_ENUM_CONSTANT(ORPHANED_LASERS_FADE_OUT);
	BIND_ENUM_CONSTANT(ORPHANED_LASERS_KEEP_FIRING);
	BIND_ENUM_CONSTANT(ORPHANED_LASERS_HAND_TO_FACTORY);
	BIND_ENUM_CONSTANT(ORPHANED_LASERS_REMOVE);
	BIND_ENUM_CONSTANT(LASER_TARGET_NONE);
	BIND_ENUM_CONSTANT(LASER_TARGET_NODE_GROUP);
	BIND_ENUM_CONSTANT(LASER_TARGET_NODE_PATH);
	BIND_ENUM_CONSTANT(LASER_TARGET_MOUSE);
	BIND_ENUM_CONSTANT(LASER_TARGET_GLOBAL_POSITION);
	BIND_ENUM_CONSTANT(LASER_TARGET_NODE_NAME);
	BIND_ENUM_CONSTANT(LASER_TARGET_NODE_CHILDREN);
	BIND_ENUM_CONSTANT(LASER_TARGET_TURRET);
}

#undef LASER_SPAWNER_BIND

// ---- Weapons -----------------------------------------------------------------------

const std::vector<WeaponPreset2D> &LaserSpawner2D::weapon_list() const {
	return laser_weapons2d();
}

void LaserSpawner2D::keep_own_wiring(Dictionary &r_settings) {
	const Ref<LaserData2D> laser = r_settings["laser_data"];
	if (laser_data.is_valid()) {
		laser->set_collision_mask(laser_data->get_collision_mask());
		laser->set_collide_with_bodies(laser_data->get_collide_with_bodies());
		laser->set_collide_with_areas(laser_data->get_collide_with_areas());
		laser->set_wall_mask(laser_data->get_wall_mask());
		laser->set_custom_data(laser_data->get_custom_data());
		laser->set_ignore_despawn_bounds(laser_data->get_ignore_despawn_bounds());
		laser->set_z_index(laser_data->get_z_index());
		laser->set_y_sort_offset(laser_data->get_y_sort_offset());
	}
	weapon_data_id = laser->get_instance_id();
	// Under a turret a weapon that looks for its target takes the turret's; one
	// that shoots straight needs none.
	const bool aims = laser->get_aim() != LaserData2D::LASER_AIM_PATTERN;
	const LaserTargetSource taken = aims ? LASER_TARGET_NONE : LASER_TARGET_TURRET;
	if (laser_target_source == taken && BulletTurret2D::above(*this) != nullptr) {
		r_settings["laser_target_source"] = aims ? LASER_TARGET_TURRET : LASER_TARGET_NONE;
	}
}

PackedStringArray LaserSpawner2D::get_weapon_preset_names() {
	return weapon_names2d(laser_weapons2d());
}

Dictionary LaserSpawner2D::get_weapon_preset_settings(Weapon weapon, const Color &color) {
	return weapon_settings2d(laser_weapons2d(), weapon, color, "LaserSpawner2D");
}

} // namespace BlastBullets2D
