// BulletSpawner2D (split from bullet_spawner2d.cpp, same class):
// Homing + orbiting: target resolution, live-volley tracking/adoption,
// retargeting and the per-volley steering/orbit configuration.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "bullet_spawner/spawner_live_helpers2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/transform_math2d.hpp"

#include <limits>

using namespace godot;

namespace BlastBullets2D {

// Scopes one candidate-pool reuse window (one shot or one retarget pass):
// resolve_homing_targets collects the pool on the first call and only
// re-selects afterwards. Restores the previous state on every exit path.
struct HomingCandidatePass {
	bool &active;
	bool &filled;
	bool saved_active;
	bool saved_filled;
	HomingCandidatePass(bool &p_active, bool &p_filled) :
			active(p_active), filled(p_filled), saved_active(p_active), saved_filled(p_filled) {
		if (!saved_active) {
			active = true;
			filled = false;
		}
	}
	~HomingCandidatePass() {
		active = saved_active;
		filled = saved_active ? filled : saved_filled;
	}
	HomingCandidatePass(const HomingCandidatePass &) = delete;
	HomingCandidatePass &operator=(const HomingCandidatePass &) = delete;
};

double BulletSpawner2D::get_homing_delay_sec() const { return homing_delay_sec; }

void BulletSpawner2D::set_homing_delay_sec(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_delay_sec must be finite and >= 0, keeping the old value.");
		return;
	}
	homing_delay_sec = value;
}

double BulletSpawner2D::get_homing_duration_sec() const { return homing_duration_sec; }

void BulletSpawner2D::set_homing_duration_sec(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_duration_sec must be finite and >= 0 (0 = infinite), keeping the old value.");
		return;
	}
	homing_duration_sec = value;
}

double BulletSpawner2D::get_homing_lose_range_px() const { return homing_lose_range_px; }

void BulletSpawner2D::set_homing_lose_range_px(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_lose_range_px must be finite and >= 0 (0 = unlimited), keeping the old value.");
		return;
	}
	homing_lose_range_px = value;
}

double BulletSpawner2D::get_homing_fire_arc_deg() const { return homing_fire_arc_deg; }

void BulletSpawner2D::set_homing_fire_arc_deg(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_fire_arc_deg must be finite and >= 0 (0 = omnidirectional), keeping the old value.");
		return;
	}
	homing_fire_arc_deg = value;
}

int BulletSpawner2D::get_homing_random_seed() const {
	return homing_random_seed;
}

void BulletSpawner2D::set_homing_random_seed(int value) {
	if (value < 0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_random_seed must be >= 0 (0 = non-deterministic), keeping the old value.");
		return;
	}
	homing_random_seed = value;
	// A new seed restarts the picks (the same seed replays them); 0 is
	// non-deterministic again even after a seeded run.
	homing_rng = Ref<RandomNumberGenerator>();
}

double BulletSpawner2D::get_homing_retarget_phase() const {
	return homing_retarget_phase;
}

void BulletSpawner2D::set_homing_retarget_phase(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_retarget_phase must be finite and >= 0, keeping the old value.");
		return;
	}
	homing_retarget_phase = value;
	// A re-tuned phase takes effect on the pending countdown immediately:
	// the phase IS the pending countdown for an armed-but-waiting pass, and
	// 0 re-arms the automatic per-spawner stagger (it used to make the pass
	// due at once, for every spawner the script touched).
	arm_retarget_countdown();
}

// HOMING + ORBITING (EASY API)

bool BulletSpawner2D::get_homing_enabled() const {
	return homing_enabled;
}

void BulletSpawner2D::set_homing_enabled(bool value) {
	if (value == homing_enabled) {
		return; // no-op: not a configuration change, keep the error latch
	}
	on_config_changed();
	const bool was_active = homing_retarget_active();
	homing_enabled = value;
	notify_property_list_changed();
	update_homing_process_state(!was_active);
}

BulletSpawner2D::HomingMode BulletSpawner2D::get_homing_mode() const {
	return homing_mode;
}

void BulletSpawner2D::set_homing_mode(HomingMode value) {
	if (value != HOMING_SHARED && value != HOMING_PER_BULLET) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid homing_mode, keeping the old value.");
		return;
	}
	const bool to_shared = value == HOMING_SHARED && homing_mode == HOMING_PER_BULLET;
	homing_mode = value;
	notify_property_list_changed();
	if (to_shared) {
		// The per-bullet queues this spawner handed out would keep winning
		// over the shared one: Shared means one queue for the volley.
		// retarget_live_volleys() (or the next interval) fills it.
		const PackedInt64Array ids = volley_tracker.snapshot(get_instance_id());
		const uint64_t self_id = get_instance_id();
		for (int i = 0; i < ids.size(); ++i) {
			BulletVolley2D *volley = VolleyTracker2D::resolve_tracked(ids[i], self_id);
			if (volley != nullptr && !volley->is_homing_following()) {
				volley->all_bullets_clear_homing_targets();
			}
		}
	}
}

BulletSpawner2D::HomingTargetSource BulletSpawner2D::get_homing_target_source() const {
	return homing_target_source;
}

void BulletSpawner2D::set_homing_target_source(HomingTargetSource value) {
	if (value < HOMING_SOURCE_NODE_GROUP || value > HOMING_SOURCE_TURRET) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid homing_target_source, keeping the old value.");
		return;
	}
	if (value == homing_target_source) {
		return;
	}
	homing_target_source = value;
	clear_empty_homing_targets_warning();
	on_config_changed();
	notify_property_list_changed();
}

StringName BulletSpawner2D::get_homing_node_group() const {
	return homing_node_group;
}

void BulletSpawner2D::set_homing_node_group(const StringName &value) {
	if (value == homing_node_group) {
		return;
	}
	homing_node_group = value;
	clear_empty_homing_targets_warning();
	on_config_changed();
}

StringName BulletSpawner2D::get_homing_filter_group() const {
	return homing_filter_group;
}

void BulletSpawner2D::set_homing_filter_group(const StringName &value) {
	if (value == homing_filter_group) {
		return;
	}
	homing_filter_group = value;
	clear_empty_homing_targets_warning();
}

BulletSpawner2D::HomingTargetSelection BulletSpawner2D::get_homing_target_selection() const {
	return homing_target_selection;
}

void BulletSpawner2D::set_homing_target_selection(HomingTargetSelection value) {
	if (value < HOMING_SELECT_NEAREST || value > HOMING_SELECT_DISTRIBUTE) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid homing_target_selection, keeping the old value.");
		return;
	}
	homing_target_selection = value;
	notify_property_list_changed();
}

int BulletSpawner2D::get_homing_max_targets() const {
	return homing_max_targets;
}

void BulletSpawner2D::set_homing_max_targets(int value) {
	if (value < 1) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_max_targets must be >= 1, keeping the old value.");
		return;
	}
	if (value == homing_max_targets) {
		return;
	}
	homing_max_targets = value;
	// The DISTRIBUTE-degenerates warning depends on this value: re-arm it so
	// going 1 -> 2 -> 1 warns again.
	homing_distribute_degenerate_warned = false;
}

double BulletSpawner2D::get_homing_max_detection_range() const {
	return homing_max_detection_range;
}

void BulletSpawner2D::set_homing_max_detection_range(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_max_detection_range must be finite and >= 0 (0 is unlimited), keeping the old value.");
		return;
	}
	if (value == homing_max_detection_range) {
		return;
	}
	homing_max_detection_range = value;
	clear_empty_homing_targets_warning();
}

bool BulletSpawner2D::get_homing_warn_when_no_target() const {
	return homing_warn_when_no_target;
}

void BulletSpawner2D::set_homing_warn_when_no_target(bool value) {
	if (value == homing_warn_when_no_target) {
		return;
	}
	homing_warn_when_no_target = value;
	clear_empty_homing_targets_warning();
}

Vector2 BulletSpawner2D::get_homing_global_position() const {
	return homing_global_position;
}

void BulletSpawner2D::set_homing_global_position(const Vector2 &value) {
	if (!value.is_finite()) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_global_position must be finite (NaN/Inf would poison homing), keeping the old value.");
		return;
	}
	homing_global_position = value;
}

NodePath BulletSpawner2D::get_homing_target_path() const {
	return homing_target_path;
}

void BulletSpawner2D::set_homing_target_path(const NodePath &p_path) {
	if (!node_path_type_ok<Node2D>(this, p_path, "homing_target_path", "Node2D")) {
		return;
	}
	if (p_path == homing_target_path) {
		return;
	}
	homing_target_path = p_path;
	clear_empty_homing_targets_warning();
	on_config_changed();
}

String BulletSpawner2D::get_homing_node_name() const {
	return homing_node_name;
}

void BulletSpawner2D::set_homing_node_name(const String &value) {
	if (value == homing_node_name) {
		return;
	}
	homing_node_name = value;
	clear_empty_homing_targets_warning();
	on_config_changed();
}

BulletSpawner2D::HomingNodeNameMatch BulletSpawner2D::get_homing_node_name_match_mode() const {
	return homing_node_name_match_mode;
}

void BulletSpawner2D::set_homing_node_name_match_mode(HomingNodeNameMatch value) {
	if (value < HOMING_NAME_MATCH_EXACT || value > HOMING_NAME_MATCH_ENDS_WITH) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid homing_node_name_match_mode, keeping the old value.");
		return;
	}
	if (value == homing_node_name_match_mode) {
		return;
	}
	homing_node_name_match_mode = value;
	clear_empty_homing_targets_warning();
}

bool BulletSpawner2D::get_homing_node_name_case_sensitive() const {
	return homing_node_name_case_sensitive;
}

void BulletSpawner2D::set_homing_node_name_case_sensitive(bool value) {
	if (value == homing_node_name_case_sensitive) {
		return;
	}
	homing_node_name_case_sensitive = value;
	clear_empty_homing_targets_warning();
}

NodePath BulletSpawner2D::get_homing_children_parent_path() const {
	return homing_children_parent_path;
}

void BulletSpawner2D::set_homing_children_parent_path(const NodePath &p_path) {
	if (p_path == homing_children_parent_path) {
		return;
	}
	homing_children_parent_path = p_path;
	clear_empty_homing_targets_warning();
	on_config_changed();
}

bool BulletSpawner2D::get_homing_children_recursive() const {
	return homing_children_recursive;
}

void BulletSpawner2D::set_homing_children_recursive(bool value) {
	if (value == homing_children_recursive) {
		return;
	}
	homing_children_recursive = value;
	clear_empty_homing_targets_warning();
}

double BulletSpawner2D::get_homing_smoothing() const {
	return homing_smoothing;
}

void BulletSpawner2D::set_homing_smoothing(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_smoothing must be finite and >= 0 (0 snaps instantly), keeping the old value.");
		return;
	}
	if (homing_smoothing == value) {
		return;
	}
	homing_smoothing = value;
	refresh_editor_warnings(); // it decides the flocking warning
}

double BulletSpawner2D::get_homing_update_interval() const {
	return homing_update_interval;
}

void BulletSpawner2D::set_homing_update_interval(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_update_interval must be finite and >= 0 (0 refreshes every tick), keeping the old value.");
		return;
	}
	homing_update_interval = value;
}

double BulletSpawner2D::get_homing_distance_before_reached() const {
	return homing_distance_before_reached;
}

void BulletSpawner2D::set_homing_distance_before_reached(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_distance_before_reached must be finite and >= 0, keeping the old value.");
		return;
	}
	homing_distance_before_reached = value;
}

bool BulletSpawner2D::get_homing_reach_counts_bullet_size() const {
	return homing_reach_counts_bullet_size;
}

void BulletSpawner2D::set_homing_reach_counts_bullet_size(bool value) {
	homing_reach_counts_bullet_size = value;
}

bool BulletSpawner2D::get_homing_take_control_of_texture_rotation() const {
	return homing_take_control_of_texture_rotation;
}

void BulletSpawner2D::set_homing_take_control_of_texture_rotation(bool value) {
	homing_take_control_of_texture_rotation = value;
}

bool BulletSpawner2D::get_homing_auto_pop_after_target_reached() const {
	return homing_auto_pop_after_target_reached;
}

void BulletSpawner2D::set_homing_auto_pop_after_target_reached(bool value) {
	homing_auto_pop_after_target_reached = value;
}

bool BulletSpawner2D::get_homing_per_bullet_smoothing_enabled() const {
	return homing_per_bullet_smoothing_enabled;
}

void BulletSpawner2D::set_homing_per_bullet_smoothing_enabled(bool value) {
	homing_per_bullet_smoothing_enabled = value;
	notify_property_list_changed();
}

double BulletSpawner2D::get_homing_smoothing_start() const {
	return homing_smoothing_start;
}

void BulletSpawner2D::set_homing_smoothing_start(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_smoothing_start must be finite and >= 0, keeping the old value.");
		return;
	}
	homing_smoothing_start = value;
}

double BulletSpawner2D::get_homing_smoothing_step() const {
	return homing_smoothing_step;
}

void BulletSpawner2D::set_homing_smoothing_step(double value) {
	// Any finite step is allowed (even negative): per-bullet results are
	// clamped at 0 when applied, so a downward fan can never poison steering.
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_smoothing_step must be finite, keeping the old value.");
		return;
	}
	homing_smoothing_step = value;
}

BulletSpawner2D::HomingRetargetMode BulletSpawner2D::get_homing_retarget_mode() const {
	return homing_retarget_mode;
}

void BulletSpawner2D::set_homing_retarget_mode(HomingRetargetMode value) {
	if (value != HOMING_RETARGET_OFF && value != HOMING_RETARGET_ON_INTERVAL) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid homing_retarget_mode, keeping the old value.");
		return;
	}
	const bool was_active = homing_retarget_active();
	homing_retarget_mode = value;
	notify_property_list_changed();
	update_homing_process_state(!was_active);
}

double BulletSpawner2D::get_homing_retarget_interval_sec() const {
	return homing_retarget_interval_sec;
}

void BulletSpawner2D::set_homing_retarget_interval_sec(double value) {
	if (!is_finite_real2d(value) || !(value > 0.0)) {
		UtilityFunctions::push_error("BulletSpawner2D: homing_retarget_interval_sec must be finite and > 0, keeping the old value.");
		return;
	}
	homing_retarget_interval_sec = value;
	// A longer period than the pending countdown leaves a pass scheduled
	// past the new period: clamp it so the next retarget honors the new
	// interval now instead of one stale (long) wait later. A shorter-or-equal
	// period never touches the pending pass (no stagger flattening).
	if (homing_retarget_active() && homing_retarget_time_left > value) {
		homing_retarget_time_left = value;
	}
}

bool BulletSpawner2D::get_homing_retarget_previous_volleys() const {
	return homing_retarget_previous_volleys;
}

void BulletSpawner2D::set_homing_retarget_previous_volleys(bool value) {
	homing_retarget_previous_volleys = value;
}

bool BulletSpawner2D::get_homing_retarget_keeps_same_targets() const {
	return homing_retarget_keeps_same_targets;
}

void BulletSpawner2D::set_homing_retarget_keeps_same_targets(bool value) {
	homing_retarget_keeps_same_targets = value;
}

bool BulletSpawner2D::get_orbiting_enabled() const {
	return orbiting_enabled;
}

void BulletSpawner2D::set_orbiting_enabled(bool value) {
	if (value == orbiting_enabled) {
		return; // no-op: not a configuration change, keep the error latch
	}
	on_config_changed();
	orbiting_enabled = value;
	notify_property_list_changed();
	// Orbiting rides on homing targets: toggling it must not leave _process
	// asleep. Editor-guarded: the preview owns processing in the editor.
	if (!Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		refresh_process_state();
	}
}

double BulletSpawner2D::get_orbiting_radius() const {
	return orbiting_radius;
}

void BulletSpawner2D::set_orbiting_radius(double value) {
	if (!is_finite_real2d(value) || value < 0.01) {
		UtilityFunctions::push_error("BulletSpawner2D: orbiting_radius must be finite and >= 0.01, keeping the old value.");
		return;
	}
	orbiting_radius = value;
}

BulletVolley2D::OrbitingDirection BulletSpawner2D::get_orbiting_direction() const {
	return orbiting_direction;
}

void BulletSpawner2D::set_orbiting_direction(BulletVolley2D::OrbitingDirection value) {
	if (value != BulletVolley2D::DontMove && value != BulletVolley2D::OrbitLeft && value != BulletVolley2D::OrbitRight && value != BulletVolley2D::OrbitRandom) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid orbiting_direction, keeping the old value.");
		return;
	}
	orbiting_direction = value;
}

BulletVolley2D::OrbitingTextureRotation BulletSpawner2D::get_orbiting_texture_rotation() const {
	return orbiting_texture_rotation;
}

void BulletSpawner2D::set_orbiting_texture_rotation(BulletVolley2D::OrbitingTextureRotation value) {
	if (value < BulletVolley2D::FaceTarget || value > BulletVolley2D::FaceOppositeOrbitingDirection) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid orbiting_texture_rotation, keeping the old value.");
		return;
	}
	orbiting_texture_rotation = value;
}

bool BulletSpawner2D::get_orbiting_radius_linear_enabled() const {
	return orbiting_radius_linear_enabled;
}

void BulletSpawner2D::set_orbiting_radius_linear_enabled(bool value) {
	orbiting_radius_linear_enabled = value;
	notify_property_list_changed();
}

double BulletSpawner2D::get_orbiting_radius_start() const {
	return orbiting_radius_start;
}

void BulletSpawner2D::set_orbiting_radius_start(double value) {
	if (!is_finite_real2d(value) || value < 0.01) {
		UtilityFunctions::push_error("BulletSpawner2D: orbiting_radius_start must be finite and >= 0.01, keeping the old value.");
		return;
	}
	orbiting_radius_start = value;
}

double BulletSpawner2D::get_orbiting_radius_step() const {
	return orbiting_radius_step;
}

void BulletSpawner2D::set_orbiting_radius_step(double value) {
	// Any finite step is allowed (even negative): per-bullet results are
	// clamped at 0.01 when applied, so a shrinking fan stays valid.
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error("BulletSpawner2D: orbiting_radius_step must be finite, keeping the old value.");
		return;
	}
	orbiting_radius_step = value;
}

BulletVolley2D::OrbitingFollowMode BulletSpawner2D::get_orbiting_follow_mode() const {
	return orbiting_follow_mode;
}

void BulletSpawner2D::set_orbiting_follow_mode(BulletVolley2D::OrbitingFollowMode value) {
	if (value != BulletVolley2D::FollowTarget && value != BulletVolley2D::FollowDeadzone && value != BulletVolley2D::Anchored) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid orbiting_follow_mode, keeping the old value.");
		return;
	}
	orbiting_follow_mode = value;
	notify_property_list_changed();
}

double BulletSpawner2D::get_orbiting_follow_deadzone() const {
	return orbiting_follow_deadzone;
}

void BulletSpawner2D::set_orbiting_follow_deadzone(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: orbiting_follow_deadzone must be finite and >= 0, keeping the old value.");
		return;
	}
	orbiting_follow_deadzone = value;
}

BulletVolley2D::OrbitingLockPolicy BulletSpawner2D::get_orbiting_lock_policy() const {
	return orbiting_lock_policy;
}

void BulletSpawner2D::set_orbiting_lock_policy(BulletVolley2D::OrbitingLockPolicy value) {
	if (value != BulletVolley2D::RelockAlways && value != BulletVolley2D::StayLocked && value != BulletVolley2D::RelockOnTargetChange) {
		UtilityFunctions::push_error("BulletSpawner2D: invalid orbiting_lock_policy, keeping the old value.");
		return;
	}
	orbiting_lock_policy = value;
}

bool BulletSpawner2D::get_orbiting_rigid_follow() const {
	return orbiting_rigid_follow;
}

void BulletSpawner2D::set_orbiting_rigid_follow(bool value) {
	orbiting_rigid_follow = value;
}

bool BulletSpawner2D::homing_retarget_active() const {
	return homing_enabled && homing_retarget_mode == HOMING_RETARGET_ON_INTERVAL && !Engine::get_singleton()->is_editor_hint() && is_inside_tree();
}

void BulletSpawner2D::update_homing_process_state(bool reset_countdown) {
	if (homing_retarget_active()) {
		// Phase-stagger the first pass so N spawners don't scene-scan together;
		// zero phase stays due-now for immediate refresh. Reset only when
		// retargeting just armed: re-running it on every setter call would
		// flatten the stagger phases of already-running spawners.
		if (reset_countdown) {
			arm_retarget_countdown();
		}
		set_loop_active(true);
	} else {
		// Sleep when nothing needs the loop. Mirrors the shooting setters so
		// disabling retarget can actually stop _process.
		refresh_process_state_editor_guarded();
	}
}

void BulletSpawner2D::collect_homing_candidates_by_name(Node *p_node, Array &r_candidates) const {
	// Shared node-name scan (core/node_scan2d.hpp): never a bullet factory's
	// subtree (its containers hold every volley, attachment and effect
	// shard: thousands of nodes, none a target), never this spawner or its
	// markers (a broad pattern like "Node2D" would match them); the visitor
	// applies THE target filter (preview layers, other worlds...).
	const World2D *world = target_world();
	scan_node2ds_by_name(
			p_node, homing_node_name, homing_node_name_match_mode, homing_node_name_case_sensitive, homing_filter_group, homing_scan_stack,
			[this](Node *node) { return node == this || Object::cast_to<BulletFactory2D>(node) != nullptr; },
			[&r_candidates, world](Node2D *node) {
				Vector2 position;
				if (target_node_usable2d(node, world, position)) {
					r_candidates.push_back(node);
				}
			});
}

void BulletSpawner2D::collect_homing_candidates_from_children(Node *p_parent, bool recursive, Array &r_candidates) const {
	// Shared children scan: never this spawner or anything under it (a
	// parent pointing at our own node would make the volley chase its
	// emitter or its markers), never a bullet factory or the bullets inside
	// it; the visitor applies THE target filter.
	if (p_parent == nullptr || p_parent == this || is_ancestor_of(p_parent) || node_in_bullet_factory2d(p_parent)) {
		return;
	}
	const World2D *world = target_world();
	scan_node2d_children(
			p_parent, recursive, homing_filter_group, homing_scan_stack,
			[this](Node *node) { return node == this || Object::cast_to<BulletFactory2D>(node) != nullptr; },
			[&r_candidates, world](Node2D *node) {
				Vector2 position;
				if (target_node_usable2d(node, world, position)) {
					r_candidates.push_back(node);
				}
			});
}

void BulletSpawner2D::warn_empty_homing_targets_once(const String &message, bool quiet) const {
	if (quiet || homing_empty_targets_warned) {
		return;
	}
	homing_empty_targets_warned = true;
	UtilityFunctions::push_warning(message);
}

void BulletSpawner2D::clear_empty_homing_targets_warning() const {
	homing_empty_targets_warned = false;
}

Array BulletSpawner2D::resolve_homing_targets(bool quiet, bool advance_round_robin) const {
	Array targets;
	if (!is_inside_tree()) {
		if (!quiet) {
			UtilityFunctions::push_error("BulletSpawner2D::resolve_homing_targets: spawner is outside the scene tree, no targets resolved.");
		}
		return targets;
	}
	// The cursor is consumed live (never resolved): pushes refresh it
	// themselves, so there is nothing to snapshot here.
	if (homing_target_source == HOMING_SOURCE_MOUSE) {
		return targets;
	}
	if (homing_target_source == HOMING_SOURCE_GLOBAL_POSITION) {
		if (!homing_global_position.is_finite()) {
			if (!quiet) {
				UtilityFunctions::push_error("BulletSpawner2D::resolve_homing_targets: homing_global_position is not finite, no targets resolved.");
			}
			return targets;
		}
		targets.push_back(homing_global_position);
		return targets;
	}
	if (homing_target_source == HOMING_SOURCE_TURRET) {
		if (turret_id == 0 && !actor_id) {
			warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_target_source is Turret but the spawner is not under a BulletTurret2D, volley flies without homing.", quiet);
			return targets;
		}
		const Variant target = get_turret_target();
		if (target.get_type() != Variant::NIL) {
			targets.push_back(target);
		}
		return targets;
	}
	if (homing_target_source == HOMING_SOURCE_NODE_PATH) {
		// Explicit: the path may name this spawner (bullets fly back to or
		// orbit it) or its children. THE target filter still applies: a node
		// queued for deletion dies at the end of this frame, a factory node or
		// another world's node is nothing a volley can chase.
		Node2D *target = Object::cast_to<Node2D>(get_node_or_null(homing_target_path));
		Vector2 target_position;
		if (target == nullptr || !target_node_usable2d(target, target_world(), target_position)) {
			warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_target_path does not point at a live Node2D, volley flies without homing.", quiet);
			return targets;
		}
		if (!homing_filter_group.is_empty() && !target->is_in_group(homing_filter_group)) {
			warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_target_path node is not in homing_filter_group, volley flies without homing.", quiet);
			return targets;
		}
		targets.push_back(target);
		return targets;
	}
	// Multi-target sources (group, name, children) share one tail below
	// (range cull, empty check, selection): each branch only fills
	// `candidates` (member scratch: cleared here, consumed below).
	Array &candidates = homing_candidates_scratch;
	// Inside one shot / one retarget pass the candidate pool cannot change
	// in a way that matters (no user code runs between the resolves), so
	// collect it once and only re-run the per-volley selection below. The
	// group poll / scene scan was paid per volley before.
	const bool reuse_pass_pool = homing_candidate_pass_active && homing_candidate_pass_filled;
	if (reuse_pass_pool) {
		// candidates already hold this pass's range-culled pool.
	} else {
		homing_candidates_scratch.clear();
		if (homing_target_source == HOMING_SOURCE_NODE_CHILDREN) {
			if (homing_children_parent_path.is_empty()) {
				warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: Node Children source needs homing_children_parent_path, volley flies without homing.", quiet);
				return targets;
			}
			Node *parent = get_node_or_null(homing_children_parent_path);
			if (parent == nullptr) {
				warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_children_parent_path does not point at a live node, volley flies without homing.", quiet);
				return targets;
			}
			collect_homing_candidates_from_children(parent, homing_children_recursive, candidates);
		} else {
			// HOMING_SOURCE_NODE_GROUP: poll the tree, keep live Node2Ds (plus
			// the optional allow-list), then pick up to homing_max_targets.
			SceneTree *tree = get_tree();
			if (tree == nullptr) {
				if (!quiet) {
					UtilityFunctions::push_error("BulletSpawner2D::resolve_homing_targets: no SceneTree, no targets resolved.");
				}
				return targets;
			}
			if (homing_target_source == HOMING_SOURCE_NODE_NAME) {
				if (homing_node_name.is_empty()) {
					warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_node_name is empty, volley flies without homing.", quiet);
					return targets;
				}
				// Scan from the scene root: dynamically spawned enemies are found
				// without any group setup. current_scene may be null (autoload-only
				// setups), the viewport root always exists instead.
				Node *scan_root = tree->get_current_scene();
				if (scan_root == nullptr) {
					scan_root = tree->get_root();
				}
				if (scan_root != nullptr) {
					collect_homing_candidates_by_name(scan_root, candidates);
				}
			} else {
				if (homing_node_group.is_empty()) {
					warn_empty_homing_targets_once("BulletSpawner2D::resolve_homing_targets: homing_node_group is empty, volley flies without homing.", quiet);
					return targets;
				}
				TypedArray<Node> members = tree->get_nodes_in_group(homing_node_group);
				const World2D *world = target_world();
				for (int i = 0; i < members.size(); ++i) {
					Node2D *candidate = Object::cast_to<Node2D>(members[i]);
					if (candidate == nullptr) {
						continue; // group may hold anything: only Node2Ds can be chased
					}
					// Never chase ourselves (an enemy turret in the enemies group);
					// our own children may be members (explicit).
					if (candidate == this) {
						continue;
					}
					if (!homing_filter_group.is_empty() && !candidate->is_in_group(homing_filter_group)) {
						continue;
					}
					Vector2 position;
					if (target_node_usable2d(candidate, world, position)) {
						candidates.push_back(candidate);
					}
				}
			}
		}
	} // !reuse_pass_pool
	// Detection range culls all multi-target sources around the spawner.
	// Range and NEAREST measure from the effective generator (the volley's
	// actual muzzle), same as the fire-arc gate: with an external
	// transforms_generator the spawner node can sit far from where bullets
	// spawn.
	const Vector2 muzzle_origin = shot_marker().get_origin();
	// The empty-target warning names the range when the range emptied it.
	String range_note;
	if (homing_max_detection_range > 0.0 && !candidates.is_empty()) {
		const double r = homing_max_detection_range;
		const String r_text = (r == Math::floor(r) && r < 1e15) ? String::num_int64((int64_t)r) : String::num(r);
		range_note = String(" within homing_max_detection_range (") + r_text + " px)";
		const Vector2 origin = muzzle_origin;
		const real_t max_dist_sq = (real_t)(homing_max_detection_range * homing_max_detection_range);
		Array in_range;
		for (int i = 0; i < candidates.size(); ++i) {
			Node2D *candidate = Object::cast_to<Node2D>(candidates[i]);
			if (candidate != nullptr && candidate->get_global_position().distance_squared_to(origin) <= max_dist_sq) {
				in_range.push_back(candidate);
			}
		}
		candidates = in_range;
	}
	if (homing_candidate_pass_active) {
		homing_candidate_pass_filled = true;
	}
	if (candidates.is_empty()) {
		// A source that is set up right and finds nobody (the enemies are
		// gone, or out of range) is gameplay: a game may switch the note off.
		if (!homing_warn_when_no_target) {
			return targets;
		}
		if (homing_target_source == HOMING_SOURCE_NODE_NAME) {
			warn_empty_homing_targets_once(String("BulletSpawner2D::resolve_homing_targets: no live Node2D named like '") + homing_node_name + "' found" + range_note + ", volley flies without homing.", quiet);
		} else if (homing_target_source == HOMING_SOURCE_NODE_CHILDREN) {
			warn_empty_homing_targets_once(String("BulletSpawner2D::resolve_homing_targets: parent has no live Node2D children to chase") + range_note + ", volley flies without homing.", quiet);
		} else {
			warn_empty_homing_targets_once(String("BulletSpawner2D::resolve_homing_targets: no live Node2D found in group '") + String(homing_node_group) + "'" + range_note + ", volley flies without homing.", quiet);
		}
		return targets;
	}
	// No cap: homing_max_targets (the user's choice) and the candidates
	// found decide. DISTRIBUTE deals exactly one target per bullet.
	const int take = MIN(homing_max_targets, (int)candidates.size());
	// DISTRIBUTE deals one target per bullet across the volley (cycling), so
	// the resolution order here does not matter: spawn and retarget build
	// the deal with i % pool themselves. NEAREST order is returned, same as
	// the default selection.
	//
	// With homing_max_targets == 1 (the DEFAULT) the pool is a single target,
	// so the deal `pool[i % pool.size()]` is `pool[0]` for EVERY bullet and
	// DISTRIBUTE degenerates to HOMING_SHARED - no spreading at all. That is
	// a silent no-op the user cannot see, so warn once. Deliberately NOT
	// auto-bumped: silently changing the pool size would alter targeting for
	// everyone who set DISTRIBUTE with the default.
	if (homing_target_selection == HOMING_SELECT_DISTRIBUTE && homing_max_targets < 2) {
		if (!homing_distribute_degenerate_warned) {
			homing_distribute_degenerate_warned = true;
			UtilityFunctions::push_warning("BulletSpawner2D: homing_target_selection is DISTRIBUTE but homing_max_targets is " + String::num_int64(homing_max_targets) + ", so every bullet chases the same target (identical to SHARED). Raise homing_max_targets to 2+ to spread targets across the volley.");
		}
	} else if (homing_target_selection != HOMING_SELECT_DISTRIBUTE) {
		// Re-arm so switching back into DISTRIBUTE warns again.
		homing_distribute_degenerate_warned = false;
	}
	switch (homing_target_selection) {
		case HOMING_SELECT_FIRST: {
			for (int k = 0; k < take; ++k) {
				targets.push_back(candidates[k]);
			}
			break;
		}
		case HOMING_SELECT_RANDOM: {
			if (homing_rng.is_null()) {
				homing_rng.instantiate();
				if (homing_random_seed > 0) {
					homing_rng->set_seed((uint64_t)homing_random_seed);
				} else {
					homing_rng->randomize();
				}
			} else if (homing_random_seed > 0 && homing_rng->get_seed() != (uint64_t)homing_random_seed) {
				// Seed changed at runtime: re-seed so the new value takes effect.
				homing_rng->set_seed((uint64_t)homing_random_seed);
			}
			homing_pool_scratch = candidates.duplicate();
			Array &pool = homing_pool_scratch;
			for (int k = 0; k < take && !pool.is_empty(); ++k) {
				const int idx = (int)homing_rng->randi_range(0, pool.size() - 1);
				targets.push_back(pool[idx]);
				pool.remove_at(idx);
			}
			break;
		}
		case HOMING_SELECT_ROUND_ROBIN: {
			const int n = (int)candidates.size();
			homing_round_robin_last_count = n;
			for (int k = 0; k < take; ++k) {
				targets.push_back(candidates[(homing_round_robin_cursor + k) % n]);
			}
			// Retarget passes peek without consuming: flying volleys keep
			// stable targets while new volleys keep rotating.
			if (advance_round_robin) {
				homing_round_robin_cursor = (homing_round_robin_cursor + take) % n;
			}
			break;
		}
		case HOMING_SELECT_NEAREST:
		default: {
			// Repeated min-extraction: take is tiny (usually 1), so O(n*k)
			// beats sorting and needs no extra includes.
			const Vector2 origin = muzzle_origin;
			homing_pool_scratch = candidates.duplicate();
			Array &pool = homing_pool_scratch;
			for (int k = 0; k < take && !pool.is_empty(); ++k) {
				int best = -1;
				real_t best_dist = 0.0;
				for (int j = 0; j < pool.size(); ++j) {
					// Defensive: only Node2Ds ever enter candidates, but a
					// null here must skip, never dereference.
					Node2D *node = Object::cast_to<Node2D>(pool[j]);
					if (node == nullptr) {
						continue;
					}
					const real_t d = node->get_global_position().distance_squared_to(origin);
					if (best < 0 || d < best_dist) {
						best_dist = d;
						best = j;
					}
				}
				if (best < 0) {
					break; // pool held no live Node2D after all
				}
				targets.push_back(pool[best]);
				pool.remove_at(best);
			}
			break;
		}
	}
	return targets;
}

void BulletSpawner2D::track_live_volley(BulletVolley2D *bullets) {
	volley_tracker.track(bullets, get_instance_id());
}

// Every factory it may have fired into (set_bullet_factory may have switched).
int BulletSpawner2D::get_live_volley_count() const {
	int total = 0;
	for (BulletFactory2D *factory : owner_factories2d(get_bullet_factory())) {
		total += factory->count_active_volleys_owned_by(get_instance_id());
	}
	return total;
}

Array BulletSpawner2D::get_live_volleys() const {
	Array out;
	for (BulletFactory2D *factory : owner_factories2d(get_bullet_factory())) {
		out.append_array(factory->get_active_volleys_owned_by(get_instance_id()));
	}
	return out;
}

int BulletSpawner2D::get_tracked_volley_count() const {
	return volley_tracker.count(get_instance_id());
}

void BulletSpawner2D::forget_tracked_volleys() {
	volley_tracker.clear();
	// Forget targeting rotation too: a manual forget means "start over", so
	// the next wave restarts round-robin from the top instead of resuming
	// mid-rotation from volleys that no longer exist.
	homing_round_robin_cursor = 0;
}

int BulletSpawner2D::clear_active_bullets(bool fire_clear_effects) {
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		UtilityFunctions::push_error("BulletSpawner2D::clear_active_bullets: no BulletFactory2D assigned (bullet_factory_path).");
		return 0;
	}
	// Every factory it may have fired into; a clear's signals are user code
	// that may free any of them (or this spawner: only its id is used).
	const uint64_t self_id = get_instance_id();
	int cleared = 0;
	for (const OwnerFactory2D &entry : snapshot_owner_factories2d(factory)) {
		BulletFactory2D *each = live_factory2d(entry);
		if (each != nullptr) {
			cleared += each->clear_bullets_owned_by(self_id, fire_clear_effects);
		}
	}
	return cleared;
}

void BulletSpawner2D::set_orphaned_volleys(OrphanedVolleys value) {
	if (value < ORPHANED_VOLLEYS_KEEP_FLYING || value > ORPHANED_VOLLEYS_REMOVE) {
		UtilityFunctions::push_error("BulletSpawner2D: orphaned_volleys out of range, keeping the old value.");
		return;
	}
	orphaned_volleys = value;
}

bool BulletSpawner2D::adopt_live_volley(BulletVolley2D *bullets) {
	if (bullets == nullptr) {
		UtilityFunctions::push_error("BulletSpawner2D::adopt_live_volley: instance is null.");
		return false;
	}
	if (!bullets->is_active || !bullets->is_inside_tree()) {
		UtilityFunctions::push_error("BulletSpawner2D::adopt_live_volley: instance is not live (pooled or outside the tree). Wake it first.");
		return false;
	}
	// Same liveness bar as the shoot-path revalidation: adopting a volley
	// that is queued for deletion would stamp, hook, and track an instance
	// that dies at the end of the frame.
	if (bullets->is_queued_for_deletion()) {
		UtilityFunctions::push_error("BulletSpawner2D::adopt_live_volley: instance is queued for deletion.");
		return false;
	}
	// Takes over a live volley: stamps ownership (collision, lifetime and
	// homing-reached signals now reach this spawner: the volley forwards
	// reaches to its owner directly, no connection to rewire) and tracks it
	// for retargeting. Queues are left alone; user handlers connected
	// directly on the volley belong to the game and keep working.
	bullets->owner_spawner_id = get_instance_id();
	// Splits and emitter shots the volley queued before are this spawner's too.
	bullets->reown_queued_requests();
	track_live_volley(bullets);
	return true;
}

int BulletSpawner2D::clear_live_volleys_homing() {
	const PackedInt64Array ids = volley_tracker.snapshot(get_instance_id());
	int done = 0;
	const uint64_t self_id = get_instance_id();
	for (int i = 0; i < ids.size(); ++i) {
		// Parked volleys too: a wake would resume the chase.
		BulletVolley2D *volley = VolleyTracker2D::resolve_tracked(ids[i], self_id);
		if (volley == nullptr) {
			continue;
		}
		// An explicit order: it ends a script's homing_follow (whose next pick
		// would refill the queues).
		volley->stop_homing_follow();
		// Engine clears keep every counter exact; orbit is stopped with the
		// same per-bullet guard the retarget path uses (disable warns when
		// already off).
		volley->shared_homing_deque_clear_homing_targets();
		volley->all_bullets_clear_homing_targets();
		const int bullet_count = volley->get_amount_bullets();
		for (int b = 0; b < bullet_count; ++b) {
			if (volley->bullet_is_orbiting_enabled(b)) {
				volley->bullet_disable_orbiting(b);
			}
		}
		++done;
	}
	return done;
}

int BulletSpawner2D::retarget_live_volleys() {
	// Snapshot prunes first; resolve is the expensive part (group poll /
	// scene scan), so skip it when no live volley could consume the result.
	const PackedInt64Array tracked_ids = volley_tracker.snapshot(get_instance_id());
	if (!homing_enabled || !is_inside_tree() || tracked_ids.is_empty()) {
		return 0;
	}
	// One candidate pool for the whole pass; per-volley modes (random,
	// round-robin, distribute) only re-run the selection.
	HomingCandidatePass candidate_pass(homing_candidate_pass_active, homing_candidate_pass_filled);
	const bool use_mouse = homing_target_source == HOMING_SOURCE_MOUSE;
	// RANDOM rolls, ROUND_ROBIN rotates, and DISTRIBUTE deals per volley at
	// spawn time; a single shared array would hand every volley an identical
	// queue, so those modes re-resolve inside the loop. Round Robin spreads
	// across volleys: a flying volley keeps its target while it is still a
	// candidate, and one whose target is gone takes the next in the rotation.
	const bool per_volley_resolve = !use_mouse && (homing_target_selection == HOMING_SELECT_RANDOM || homing_target_selection == HOMING_SELECT_ROUND_ROBIN || homing_target_selection == HOMING_SELECT_DISTRIBUTE);
	Array shared_targets;
	if (!use_mouse && !per_volley_resolve) {
		// Quiet: an empty group mid-flight keeps the old queues instead of
		// wiping them with a warning every interval.
		shared_targets = resolve_homing_targets(true, false);
	}
	// An empty pool keeps the old queues, but the orbit-off stop needs no
	// targets: it still runs (a ring would circle an emptied group forever).
	const bool shared_pool_empty = !use_mouse && !per_volley_resolve && shared_targets.is_empty();
	auto stop_orbits_when_off = [this](BulletVolley2D *volley) {
		if (orbiting_enabled) {
			return;
		}
		// Guarded per bullet: disabling an already disabled orbit warns, and
		// this runs every pass.
		const int bullet_count = volley->get_amount_bullets();
		for (int b = 0; b < bullet_count; ++b) {
			if (volley->bullet_is_orbiting_enabled(b)) {
				volley->bullet_disable_orbiting(b);
			}
		}
	};
	// Newest tracked volley is last (spawn order preserved by prune).
	const int loop_start = homing_retarget_previous_volleys ? 0 : (int)tracked_ids.size() - 1;
	int done = 0;
	const uint64_t self_id = get_instance_id();
	BulletFactory2D *factory = get_bullet_factory();
	for (int i = loop_start; i < (int)tracked_ids.size(); ++i) {
		BulletVolley2D *volley = VolleyTracker2D::resolve_live(tracked_ids[i], self_id);
		if (volley == nullptr) {
			continue;
		}
		// Factory-scoped retargeting (pinned in test_spawner_homing_queues):
		// after set_bullet_factory() points elsewhere, old-factory volleys
		// keep their last steering instead of being re-aimed at the targets
		// of a world the spawner no longer spawns into. The explicit live
		// calls (home_live_volleys_to, apply_to_live_volleys...) and the
		// census still reach every factory it fired into (owner_factories2d).
		if (volley->bullet_factory != factory) {
			continue;
		}
		// A script's homing_follow owns its targets (like a tracking laser).
		if (volley->is_homing_following()) {
			continue;
		}
		if (shared_pool_empty) {
			stop_orbits_when_off(volley);
			continue;
		}
		Array volley_targets = shared_targets;
		bool keep_queue = false;
		if (per_volley_resolve) {
			// The resolve below runs AFTER the volley was validated above: a
			// handler could adopt/free this volley mid-loop. Capture
			// the id and re-resolve afterwards; a changed volley is skipped
			// instead of steered through a stale pointer.
			const uint64_t volley_id = volley->get_instance_id();
			volley_targets = resolve_homing_targets(true, false);
			volley = VolleyTracker2D::resolve_live((int64_t)volley_id, self_id);
			if (volley == nullptr) {
				continue;
			}
			if (volley_targets.is_empty()) {
				stop_orbits_when_off(volley);
				continue;
			}
			if (homing_target_selection == HOMING_SELECT_ROUND_ROBIN) {
				if (round_robin_front_still_candidate(volley)) {
					keep_queue = true; // its slot of the spread stays
				} else {
					volley_targets = resolve_homing_targets(true, true); // the next in the rotation
					volley = VolleyTracker2D::resolve_live((int64_t)volley_id, self_id);
					if (volley == nullptr) {
						continue;
					}
				}
			}
		}
		// Skip partially-disabled volleys for the queue rewrite below: the
		// tick only trims active bullets, so pushing targets onto disabled
		// slots inflates homing counters and leaks mouse targets that never
		// drain. Fully-disabled volleys are already pruned above; this
		// covers the partial case (some bullets dead, volley still active).
		{
			bool any_enabled = false;
			const int bullet_count = volley->get_amount_bullets();
			for (int b = 0; b < bullet_count; ++b) {
				if (volley->is_bullet_status_enabled(b)) {
					any_enabled = true;
					break;
				}
			}
			if (!any_enabled) {
				continue;
			}
		}
		// Re-apply live tuning: without this, changing smoothing, interval,
		// reached distance, auto-pop, or orbit settings mid-fight would only
		// ever affect future volleys.
		apply_steering_to_volley(volley);
		// The rewrite below decides each orbiting bullet's lock by its policy:
		// a policy written since the last pass must rule this one.
		sync_orbit_lock_policy(volley);
		if (!keep_queue && homing_retarget_keeps_same_targets) {
			keep_queue = volley_holds_retarget_targets(volley, volley_targets, use_mouse);
		}
		if (keep_queue) {
			// Nothing to rewrite.
		} else if (homing_mode == HOMING_SHARED) {
			if (use_mouse) {
				volley->shared_homing_deque_clear_homing_targets();
				volley->shared_homing_deque_push_back_mouse_position_target();
			} else {
				volley->shared_homing_deque_replace_homing_targets_with_new_target_array(volley_targets);
			}
		} else {
			if (use_mouse) {
				volley->all_bullets_replace_homing_targets_with_mouse();
			} else if (homing_target_selection == HOMING_SELECT_DISTRIBUTE) {
				// Re-deal like at spawn: per-bullet replace (not clear +
				// assign) so locked rings survive per the lock policy instead
				// of unlocking on every pass. Skips disabled slots silently.
				// Own index name (not the outer volley-loop i it shadows):
				// shadowing compiles today but invites a real bug on the
				// next edit touching either loop.
				const int bullet_count = volley->get_amount_bullets();
				for (int bi = 0; bi < bullet_count; ++bi) {
					if (!volley->is_bullet_status_enabled(bi)) {
						continue;
					}
					volley->bullet_replace_homing_targets_with_new_target(bi, volley_targets[bi % volley_targets.size()]);
				}
			} else {
				volley->all_bullets_replace_homing_targets_with_new_target_array(volley_targets);
			}
		}
		// Toggle switched off after spawn: stop live rings instead of
		// orbiting forever (homing_enabled is checked at the top).
		if (orbiting_enabled) {
			apply_orbiting_to_volley(volley);
		} else {
			stop_orbits_when_off(volley);
		}
		++done;
	}
	return done;
}

// Whether the queues a retarget pass would write are already in place
// (homing_retarget_keeps_same_targets): the shared queue, or every enabled
// bullet's own queue (Distribute: the bullet's dealt target). No user code
// runs here (targets are read by id).
bool BulletSpawner2D::volley_holds_retarget_targets(BulletVolley2D *volley, const Array &targets, bool use_mouse) const {
	if (homing_mode == HOMING_SHARED) {
		return use_mouse ? volley->homing_queue_holds_only_mouse(-1) : volley->homing_queue_holds_exactly(-1, targets);
	}
	const bool distribute = !use_mouse && homing_target_selection == HOMING_SELECT_DISTRIBUTE;
	if (distribute && targets.is_empty()) {
		return false;
	}
	Array dealt;
	const int bullet_count = volley->get_amount_bullets();
	for (int b = 0; b < bullet_count; ++b) {
		if (!volley->is_bullet_status_enabled(b)) {
			continue;
		}
		bool same = false;
		if (use_mouse) {
			same = volley->homing_queue_holds_only_mouse(b);
		} else if (distribute) {
			dealt.clear();
			dealt.push_back(targets[b % targets.size()]);
			same = volley->homing_queue_holds_exactly(b, dealt);
		} else {
			same = volley->homing_queue_holds_exactly(b, targets);
		}
		if (!same) {
			return false;
		}
	}
	return true;
}

// Whether a Round Robin volley's front target is still in this pass's
// candidate pool (the scratch the last resolve filled, range-culled). Per
// bullet volleys share one queue content: the first live bullet answers.
bool BulletSpawner2D::round_robin_front_still_candidate(BulletVolley2D *volley) const {
	Variant front;
	if (homing_mode == HOMING_SHARED) {
		front = volley->shared_homing_deque_get_current_homing_target();
	} else {
		const int bullet_count = volley->get_amount_bullets();
		for (int b = 0; b < bullet_count; ++b) {
			if (volley->is_bullet_status_enabled(b)) {
				front = volley->bullet_get_current_homing_target(b);
				break;
			}
		}
	}
	const Node2D *node = live_object2d<Node2D>(front);
	if (node == nullptr) {
		return false;
	}
	for (int i = 0; i < homing_candidates_scratch.size(); ++i) {
		if (live_object2d<Node2D>(homing_candidates_scratch[i]) == node) {
			return true;
		}
	}
	return false;
}

void BulletSpawner2D::apply_steering_to_volley(BulletVolley2D *volley) const {
	volley->set_homing_smoothing((real_t)homing_smoothing);
	volley->set_homing_update_interval((real_t)homing_update_interval);
	volley->set_homing_distance_before_reached((real_t)homing_distance_before_reached);
	volley->set_homing_reach_counts_bullet_size(homing_reach_counts_bullet_size);
	volley->set_homing_take_control_of_texture_rotation(homing_take_control_of_texture_rotation);
	// One switch for both queue kinds: the volley only reads the one that
	// matches its homing mode.
	volley->set_bullet_homing_auto_pop_after_target_reached(homing_auto_pop_after_target_reached);
	volley->set_shared_homing_deque_auto_pop_after_target_reached(homing_auto_pop_after_target_reached);
	volley->set_homing_delay_sec((real_t)homing_delay_sec);
	volley->set_homing_duration_sec((real_t)homing_duration_sec);
	volley->set_homing_lose_range_px((real_t)homing_lose_range_px);
	if (homing_per_bullet_smoothing_enabled) {
		const int bullet_count = volley->get_amount_bullets();
		for (int i = 0; i < bullet_count; ++i) {
			// A negative step fans downward, a huge one past what real_t
			// holds: clamp per bullet so every bullet gets a valid value
			// (like the orbiting fan).
			const double per_bullet = Math::clamp(homing_smoothing_start + homing_smoothing_step * i, 0.0, (double)std::numeric_limits<real_t>::max());
			volley->fan_set_homing_smoothing(i, (real_t)per_bullet);
		}
		volley->mark_homing_smoothing_fanned();
	} else if (volley->is_homing_smoothing_fanned()) {
		// Turning the fan off hands control back to the shared homing_smoothing:
		// every slot the fan wrote follows it again. Slots a script wrote (also
		// after the fan) are the script's: kept.
		volley->release_fanned_homing_smoothing();
	}
}

// Orbiting bullets take the current lock policy before a queue rewrite
// consults it (apply_orbiting_to_volley afterwards sets the rest).
void BulletSpawner2D::sync_orbit_lock_policy(BulletVolley2D *volley) const {
	if (!orbiting_enabled) {
		return;
	}
	const int bullet_count = volley->get_amount_bullets();
	for (int i = 0; i < bullet_count; ++i) {
		if (volley->is_bullet_status_enabled(i) && volley->bullet_is_orbiting_enabled(i)) {
			volley->bullet_set_orbiting_lock_policy(i, orbiting_lock_policy);
		}
	}
}

void BulletSpawner2D::apply_orbiting_to_volley(BulletVolley2D *volley) const {
	// No direction is skipped: DontMove = escort (fixed ring slot, follows the
	// target without circling), armed through the same engine path below.
	// Disabled bullets are skipped: they own no orbit state (disable clears
	// it), and enabling there would inflate the orbiting counter for a slot
	// the tick never moves.
	const int bullet_count = volley->get_amount_bullets();
	for (int i = 0; i < bullet_count; ++i) {
		if (!volley->is_bullet_status_enabled(i)) {
			continue;
		}
		// Negative linear steps fan downward, huge ones past what real_t
		// holds: clamp per bullet so the engine never sees an invalid radius
		// (it errors per bullet).
		const double radius = orbiting_radius_linear_enabled
				? Math::clamp(orbiting_radius_start + orbiting_radius_step * i, 0.01, (double)std::numeric_limits<real_t>::max())
				: orbiting_radius;
		if (!volley->bullet_is_orbiting_enabled(i)) {
			volley->bullet_enable_orbiting(i, (real_t)radius, orbiting_direction, orbiting_texture_rotation, orbiting_follow_mode, (real_t)orbiting_follow_deadzone, orbiting_lock_policy, orbiting_rigid_follow);
		} else if (orbiting_direction == BulletVolley2D::OrbitRandom) {
			// OrbitRandom rolls once per bullet at enable time: re-rolling on
			// every retarget pass would flip circling directions mid-flight,
			// so live bullets keep their rolled direction here.
			volley->bullet_set_orbiting_radius(i, (real_t)radius);
			volley->bullet_set_orbiting_texture_rotation(i, orbiting_texture_rotation);
			volley->bullet_set_orbiting_follow_mode(i, orbiting_follow_mode);
			volley->bullet_set_orbiting_follow_deadzone(i, (real_t)orbiting_follow_deadzone);
			volley->bullet_set_orbiting_lock_policy(i, orbiting_lock_policy);
			volley->bullet_set_orbiting_rigid_follow(i, orbiting_rigid_follow);
		} else {
			// No-op writes keep the engine lock (radius/direction setters skip
			// identical values), so a retarget pass with unchanged tuning no
			// longer causes the 1-frame fly-to-rim flicker.
			volley->bullet_set_orbiting_radius(i, (real_t)radius);
			volley->bullet_set_orbiting_direction(i, orbiting_direction);
			volley->bullet_set_orbiting_texture_rotation(i, orbiting_texture_rotation);
			volley->bullet_set_orbiting_follow_mode(i, orbiting_follow_mode);
			volley->bullet_set_orbiting_follow_deadzone(i, (real_t)orbiting_follow_deadzone);
			volley->bullet_set_orbiting_lock_policy(i, orbiting_lock_policy);
			volley->bullet_set_orbiting_rigid_follow(i, orbiting_rigid_follow);
		}
	}
}

void BulletSpawner2D::apply_volley_homing_and_orbiting(BulletVolley2D *bullets, const Array *pre_resolved) {
	if (bullets == nullptr) {
		return;
	}
	if (!homing_enabled && !orbiting_enabled) {
		return;
	}
	// NOTE: spawn_position_offset is applied by shoot_once() for EVERY volley
	// (not here): it used to live below, so plain non-homing, non-orbiting
	// spawners silently ignored the muzzle offset.
	// Orbiting locks onto a homing target: without homing there is nothing
	// to orbit, so skip it outright instead of arming a dead feature.
	// The volley instance id names the affected volley: with several
	// spawners firing, a bare warning cannot tell which volley flew straight.
	if (!homing_enabled) {
		// Orbiting alone: warn once per configuration and leave the volley
		// plain (no homing signals: nothing was resolved or configured).
		if (!orbit_without_homing_warned) {
			orbit_without_homing_warned = true;
			UtilityFunctions::push_warning("BulletSpawner2D: orbiting_enabled needs homing_enabled (orbiting locks onto a homing target); volleys fly without orbiting.");
		}
		return;
	}
	// Flat post-spawn nudge (muzzle offsets, whole-volley follows) moved to
	// shoot_once() so it applies to every volley, not just homing/orbiting
	// ones. Kept FIRST there (before homing/orbit seeding) so orbit locks
	// and homing caches form at the final positions.
	Array resolved_targets;
	if (homing_enabled) {
		apply_steering_to_volley(bullets);
		sync_orbit_lock_policy(bullets); // a live re-arm: the rewrite reads the policy
		// The volley instance is freshly spawned/enabled, so both deques are
		// empty: replace (clear + push) keeps that invariant explicit and
		// stays correct even if the pool ever changes.
		if (homing_target_source == HOMING_SOURCE_MOUSE) {
			if (homing_mode == HOMING_SHARED) {
				bullets->shared_homing_deque_clear_homing_targets();
				bullets->shared_homing_deque_push_back_mouse_position_target();
			} else {
				bullets->all_bullets_replace_homing_targets_with_mouse();
			}
		} else {
			// Warn-once: a missing enemy roster is reported once per homing
			// configuration, never once per volley; the volley flies plain.
			resolved_targets = (pre_resolved != nullptr) ? *pre_resolved : resolve_homing_targets(false);
			if (!resolved_targets.is_empty()) {
				if (homing_mode == HOMING_SHARED) {
					bullets->shared_homing_deque_replace_homing_targets_with_new_target_array(resolved_targets);
				} else if (homing_target_selection == HOMING_SELECT_DISTRIBUTE) {
					// Deal the pool 1:1 across bullets (cycling): bullet i
					// chases pool[i % pool]. Each queue is REPLACED like every
					// other arming path (a re-arm by apply_to_live_volleys
					// must never keep a script's old target in front); a
					// fresh spawn's queues are empty, so it is the same deal.
					const int bullet_count = bullets->get_amount_bullets();
					for (int bi = 0; bi < bullet_count; ++bi) {
						if (!bullets->is_bullet_status_enabled(bi)) {
							continue;
						}
						bullets->bullet_replace_homing_targets_with_new_target(bi, resolved_targets[bi % resolved_targets.size()]);
					}
				} else {
					bullets->all_bullets_replace_homing_targets_with_new_target_array(resolved_targets);
				}
			}
			// Empty = plain volley: flies straight, and a later retarget
			// pass can still pick up targets.
		}
	}
	// Targets go in first so freshly spawned bullets can lock onto their
	// ring on the very first tick instead of flying straight for a frame.
	if (orbiting_enabled && homing_enabled) {
		apply_orbiting_to_volley(bullets);
	}
	// Only homing volleys are worth tracking: without homing, retargeting
	// can never touch them, so tracking would only grow the list.
	if (homing_enabled) {
		track_live_volley(bullets);
	}
	const uint64_t volley_id = bullets->get_instance_id();
	emit_on2d(this, "homing_targets_resolved", bullets, resolved_targets);
	// The handler may have freed the volley: a Variant built from the freed
	// pointer would read freed memory. The caller revalidates and drops it.
	// A handler that freed the spawner (refused until the shot ends) ends the
	// shot's reports, like every other emit of the shot.
	if (user_code_freed2d(bullets, volley_id) || shot_owner_dying()) {
		return;
	}
	// volleys_fired still holds the previous count here (shoot_once bumps it
	// right after), so +1 names the volley being configured.
	emit_on2d(this, "volley_homing_configured", bullets, cadence.volleys_fired + 1);
}

bool BulletSpawner2D::fire_arc_covers_targets(const Array &targets) const {
	if (homing_fire_arc_deg <= 0.0 || !Math::is_finite(homing_fire_arc_deg)) {
		return true;
	}
	if (targets.is_empty() || !is_inside_tree()) {
		return false;
	}
	// Origin and facing come from the EFFECTIVE GENERATOR (the volley's
	// actual muzzle), not the spawner node: with an external
	// transforms_generator the two differ, and gating on the spawner frame
	// would skip valid shots or admit invalid ones.
	Node2D *base = get_effective_generator();
	if (base == nullptr || !is_inside_tree()) {
		return false;
	}
	// The generator's pose, or the shoot_from pose for that one shot.
	const Transform2D marker = shot_marker();
	const Vector2 origin = marker.get_origin();
	// The volley's actual facing: generator rotation plus the emitter spin
	// (negated on a mirrored burst shot, like the pattern itself).
	real_t spin_rad = Math::deg_to_rad((real_t)(spin.angle_deg + (shot_pose_active ? shot_pose_extra_spin_deg : 0.0)));
	if (cadence.burst_alternate_mirror && cadence.burst_mirror_next) {
		spin_rad = -spin_rad;
	}
	const real_t facing = marker.get_rotation() + spin_rad;
	const real_t half_arc = Math::deg_to_rad((real_t)homing_fire_arc_deg) * 0.5;
	for (int i = 0; i < targets.size(); ++i) {
		Vector2 pos = Vector2(0, 0);
		bool has_pos = false;
		if (Node2D *node = live_object2d<Node2D>(targets[i])) {
			pos = node->get_global_position();
			has_pos = pos.is_finite();
		} else if (targets[i].get_type() == Variant::VECTOR2) {
			pos = targets[i];
			has_pos = pos.is_finite();
		}
		if (!has_pos) {
			continue;
		}
		const Vector2 diff = pos - origin;
		if (diff.length_squared() <= 0.0) {
			return true;
		}
		const real_t delta = (real_t)wrap_angle_pi2d((double)diff.angle() - (double)facing);
		if (Math::abs(delta) <= half_arc) {
			return true;
		}
	}
	return false;
}

} // namespace BlastBullets2D
