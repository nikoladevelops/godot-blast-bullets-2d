#include "actor/bullet_actor2d.hpp"
#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "combat/bullet_status2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/owned_node2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include <algorithm>

// Wiring (factory/generator/spawn data), shooting cadence, spin, bursts,
// telegraph, pattern lists, lifecycle (_ready/_notification/_process) and
// the shoot_once() path.

using namespace godot;

namespace BlastBullets2D {

// Global shoot_once() nesting depth across ALL spawners sharing this module.
// The per-spawner latch stops self-recursion; this stops A->B->A ping-pong
// through signal handlers sharing one factory pool. Incremented alongside the
// latch, decremented at the same single clear-point after volley_fired + cap
// transition. File-local: never exposed, never persisted.
static int g_shoot_once_nesting_depth = 0;

// Applies the orphan policy to everything this spawner still owns, in EVERY
// factory it may have fired into (set_bullet_factory may have switched
// since): the factories in the tree plus its own by cached id. Teardown-safe:
// no tree lookups, factories resolved by id before each use (the policy runs
// user code), dying factories skipped. Once: a free refused inside user code
// applies it at the refusal, the deletion at the end of the frame skips it.
void PatternSpawner2D::apply_orphan_policies_once() {
	if (orphan_policies_applied || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	orphan_policies_applied = true;
	std::vector<uint64_t> factory_ids;
	for (const BulletFactory2D *in_tree : BulletFactory2D::factories_in_tree) {
		factory_ids.push_back(in_tree->get_instance_id());
	}
	if (bullet_factory_id != 0 && std::find(factory_ids.begin(), factory_ids.end(), bullet_factory_id) == factory_ids.end()) {
		factory_ids.push_back(bullet_factory_id);
	}
	for (const uint64_t id : factory_ids) {
		BulletFactory2D *factory = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(id)));
		if (factory == nullptr || factory->get_is_tearing_down()) {
			continue;
		}
		on_predelete_owned(factory);
	}
}

void PatternSpawner2D::clear_shoot_once_latch() {
	shoot_once_reentrant_guard = false;
	--g_shoot_once_nesting_depth;
	if (g_shoot_once_nesting_depth < 0) {
		g_shoot_once_nesting_depth = 0;
	}
	if (refused_free_during_shot) {
		// Godot keeps ONE "free ok" flag per object: the refused free()
		// cancelled the deletion. Finish it at the end of the frame.
		refused_free_during_shot = false;
		queue_free();
	}
}

NodePath PatternSpawner2D::get_bullet_factory_path() const {
	return assigned_path_now(bullet_factory, bullet_factory_id, bullet_factory_path);
}

void PatternSpawner2D::set_bullet_factory_path(const NodePath &p_path) {
	if (!node_path_type_ok<BulletFactory2D>(this, p_path, "bullet_factory_path", "BulletFactory2D")) {
		return;
	}
	// A same-path write still re-resolves the cache but is not a
	// configuration change (it keeps the auto-fire error latch).
	if (p_path != bullet_factory_path) {
		on_config_changed();
	}
	bullet_factory_path = p_path;
	bullet_factory = nullptr;
	bullet_factory_id = 0;
	if (!bullet_factory_path.is_empty() && is_inside_tree()) {
		BulletFactory2D *resolved = resolve_node_path(this, bullet_factory_path, bullet_factory);
		bullet_factory_id = resolved != nullptr ? resolved->get_instance_id() : 0;
		if (resolved == nullptr)
			bullet_factory = nullptr;
	}
}

BulletFactory2D *PatternSpawner2D::get_bullet_factory() const {
	// Validate the stale cache BEFORE touching it: with an empty path or
	// outside the tree, resolve_node_path() returns the pointer untouched
	// and it may dangle after the node was freed.
	BulletFactory2D *assigned = validate_cached_node(this, bullet_factory_path, bullet_factory, bullet_factory_id);
	if (assigned != nullptr && assigned->is_queued_for_deletion()) {
		assigned = nullptr; // freed inside user code (refused, queued) or queue_freed: gone like a deleted one
	}
	if (assigned != nullptr || !bullet_factory_path.is_empty()) {
		return assigned; // a path or set_bullet_factory() decides (a broken path never falls back)
	}
	return find_world_factory();
}

BulletFactory2D *PatternSpawner2D::find_world_factory() const {
	if (world_factory_id != 0) {
		// Still in this spawner's world: a factory moved to another one (a
		// level swapped into a SubViewport) is no longer the fallback.
		BulletFactory2D *found = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(world_factory_id)));
		if (found != nullptr && found->is_inside_tree() && !found->is_queued_for_deletion() && is_inside_tree() && found->get_world_2d() == get_world_2d()) {
			return found;
		}
		world_factory_id = 0;
	}
	if (!is_inside_tree()) {
		return nullptr;
	}
	const std::vector<BulletFactory2D *> &factories = BulletFactory2D::factories_in_tree;
	if (factories.empty()) {
		return nullptr;
	}
	const Ref<World2D> world = get_world_2d();
	BulletFactory2D *first = nullptr;
	int candidates = 0;
	for (BulletFactory2D *f : factories) {
		if (f->is_queued_for_deletion() || f->get_world_2d() != world) {
			continue;
		}
		if (first == nullptr) {
			first = f;
		}
		++candidates;
	}
	if (first == nullptr) {
		return nullptr;
	}
	world_factory_id = first->get_instance_id();
	world_factory_candidates = candidates;
	return first;
}

void PatternSpawner2D::queue_warm_up() {
	if (warm_up_queued || !is_node_ready() || !is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	warm_up_queued = true;
	callable_mp_safe(this, &PatternSpawner2D::warm_up_payload).call_deferred();
}

void PatternSpawner2D::warm_up_payload() {
	warm_up_queued = false;
	if (!is_inside_tree() || is_queued_for_deletion()) {
		return;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (bullet_factory_path.is_empty()) {
		world_factory_id = 0; // the first shot looks again: factories may still join
	}
	if (factory == nullptr || !factory->is_inside_tree()) {
		return; // nobody to do it yet, and nothing to say about it before a shot
	}
	WarmUpList2D list;
	collect_shots(list);
	factory->warm_up_all(list, factory->level_begins()); // user code: neither of us may be left
}

void PatternSpawner2D::collect_shots(WarmUpList2D &list) const {
	collect_warm_up(list);
	if (clash_enabled && clash.is_valid()) {
		const TypedArray<BulletStatus2D> given = clash->get_gives_statuses();
		for (int64_t i = 0; i < given.size(); ++i) {
			list.add(given[i]);
		}
	}
}

void PatternSpawner2D::warn_if_world_factory_ambiguous(const BulletFactory2D *factory) const {
	// Warned at a shot, never at a lookup: code that adds a spawner and then
	// assigns a factory (set_bullet_factory) asked the fallback in between.
	if (world_factory_candidates < 2 || factory == nullptr || !bullet_factory_path.is_empty() || (uint64_t)factory->get_instance_id() != world_factory_id) {
		return;
	}
	if (validate_cached_node(this, bullet_factory_path, bullet_factory, bullet_factory_id) != nullptr) {
		return; // assigned by code
	}
	WarnOnce2D::warn(get_instance_id(), kWarnSeveralWorldFactories, 0, 0, String(get_class()) + " '" + String(get_name()) + "': bullet_factory_path is empty and " + itos(world_factory_candidates) + " BulletFactory2D share its world; it fires into '" + String(factory->get_name()) + "' (the first one in the tree). Set bullet_factory_path to choose another.");
}

void PatternSpawner2D::set_bullet_factory(BulletFactory2D *factory) {
	const NodeAssignment2D<BulletFactory2D> before(this, bullet_factory_path, bullet_factory, bullet_factory_id);
	assign_node_to_path(this, factory, bullet_factory_path, bullet_factory);
	bullet_factory_id = factory != nullptr ? factory->get_instance_id() : 0;
	if (factory == nullptr)
		bullet_factory = nullptr;
	if (before.changed_to(factory, bullet_factory_path)) {
		on_config_changed();
	}
}

NodePath PatternSpawner2D::get_transforms_generator_path() const {
	return assigned_path_now(transforms_generator, transforms_generator_id, transforms_generator_path);
}

void PatternSpawner2D::set_transforms_generator_path(const NodePath &p_path) {
	if (!node_path_type_ok<Node2D>(this, p_path, "transforms_generator", "Node2D")) {
		return;
	}
	const bool changed = p_path != transforms_generator_path;
	transforms_generator_path = p_path;
	transforms_generator = nullptr;
	transforms_generator_id = 0;
	if (!transforms_generator_path.is_empty() && is_inside_tree()) {
		Node2D *resolved = resolve_node_path(this, transforms_generator_path, transforms_generator);
		transforms_generator_id = resolved != nullptr ? resolved->get_instance_id() : 0;
		if (resolved == nullptr)
			transforms_generator = nullptr;
	}
	// A real change re-arms the auto-fire error report (the same path written
	// back is a no-op that keeps the latch, per the documented policy).
	if (changed) {
		on_config_changed();
	}
	on_pattern_changed();
}

Node2D *PatternSpawner2D::get_transforms_generator() const {
	return validate_cached_node(this, transforms_generator_path, transforms_generator, transforms_generator_id);
}

void PatternSpawner2D::set_transforms_generator(Node2D *generator) {
	const NodeAssignment2D<Node2D> before(this, transforms_generator_path, transforms_generator, transforms_generator_id);
	assign_node_to_path(this, generator, transforms_generator_path, transforms_generator);
	transforms_generator_id = generator != nullptr ? generator->get_instance_id() : 0;
	if (generator == nullptr)
		transforms_generator = nullptr;
	if (before.changed_to(generator, transforms_generator_path)) {
		on_config_changed();
	}
	on_pattern_changed();
}

// Anchor for every pattern_source mode. Empty/unresolvable path falls back
// to the spawner itself. A generator outside the tree is ignored while the
// spawner is inside it (its global transform is invalid), so callers can
// always use the result for global-space work when inside the tree.
Node2D *PatternSpawner2D::get_effective_generator() const {
	Node2D *base = get_transforms_generator();
	if (base == nullptr) {
		return const_cast<PatternSpawner2D *>(this);
	}
	if (is_inside_tree() && !base->is_inside_tree()) {
		return const_cast<PatternSpawner2D *>(this);
	}
	return base;
}

// shooting_* transitions are reported only for a live spawner at runtime:
// the scene loader calls setters before the tree (and _ready reports the
// start itself), and the editor never auto-fires.
static bool reports_shooting_transitions(const Node *self) {
	return self->is_inside_tree() && !Engine::get_singleton()->is_editor_hint();
}

bool PatternSpawner2D::auto_shooting_active() const {
	return cadence.auto_active();
}

bool PatternSpawner2D::get_shooting_enabled() const {
	return cadence.shooting_enabled;
}

bool PatternSpawner2D::is_shooting_active() const {
	return auto_shooting_active();
}

void PatternSpawner2D::set_shooting_enabled(bool value) {
	const bool was_active = auto_shooting_active();
	cadence.shooting_enabled = value;
	const bool now_active = auto_shooting_active();
	if (is_inside_tree()) {
		refresh_process_state();
	}
	if (!reports_shooting_transitions(this)) {
		return;
	}
	if (!was_active && now_active) {
		emit_on2d(this, "shooting_started");
	} else if (was_active && !now_active) {
		emit_on2d(this, "shooting_stopped");
	}
}

double PatternSpawner2D::get_shoot_interval_sec() const {
	return cadence.shoot_interval_sec;
}

void PatternSpawner2D::set_shoot_interval_sec(double value) {
	if (!is_finite_real2d(value) || !(value > 0.0)) {
		UtilityFunctions::push_error((String(get_class()) + ": shoot_interval_sec must be finite and > 0, keeping the old value."));
		return;
	}
	cadence.shoot_interval_sec = value;
	clamp_shoot_wait_to_settings();
}

void PatternSpawner2D::clamp_shoot_wait_to_settings() {
	cadence.clamp_wait_to_settings();
}

double PatternSpawner2D::get_shoot_initial_delay_sec() const {
	return cadence.shoot_initial_delay_sec;
}

void PatternSpawner2D::set_shoot_initial_delay_sec(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": shoot_initial_delay_sec must be finite and >= 0, keeping the old value."));
		return;
	}
	cadence.shoot_initial_delay_sec = value;
}

int PatternSpawner2D::get_max_volleys() const {
	return cadence.max_volleys;
}

void PatternSpawner2D::set_max_shots_per_frame(int value) {
	if (value < 1) {
		UtilityFunctions::push_error(String(get_class()) + ": max_shots_per_frame must be >= 1, keeping the old value.");
		return;
	}
	cadence.max_shots_per_frame = value;
}

void PatternSpawner2D::set_max_volleys(int value) {
	if (value < -1) {
		UtilityFunctions::push_error((String(get_class()) + ": max_volleys must be -1 (infinite) or >= 0, keeping the old value."));
		return;
	}
	// Raising the cap resumes a stopped spawner; lowering it below the count
	// stops it on the next opportunity.
	const bool was_active = auto_shooting_active();
	cadence.max_volleys = value;
	const bool now_active = auto_shooting_active();
	if (is_inside_tree()) {
		refresh_process_state();
	}
	// The shoot_once() cap path emits shooting_finished for the volley that
	// trips the cap. When this setter crosses the same boundary (e.g. a
	// volley_fired handler lowering the cap onto the just-fired count),
	// emitting here too would fire the signal twice for one volley, so the
	// setter only reports start/stop transitions and leaves the finish report
	// to the shooting path. Same reporting guard as set_shooting_enabled.
	if (!reports_shooting_transitions(this)) {
		return;
	}
	if (!was_active && now_active) {
		emit_on2d(this, "shooting_started");
	} else if (was_active && !now_active) {
		emit_on2d(this, "shooting_stopped");
	}
}

int PatternSpawner2D::get_volleys_fired() const {
	return cadence.volleys_fired;
}

Vector2 PatternSpawner2D::resolve_spawn_offset_global() const {
	if (spawn_position_offset == Vector2(0, 0)) {
		return Vector2();
	}
	if (spawn_position_offset_space == SPAWN_OFFSET_LOCAL) {
		// The frame shot_marker() reads: also a detached spawner's generator
		// (still in the tree), never a detached spawner's own transform.
		const Node2D *base = get_effective_generator();
		const bool framed = base != nullptr && (base != this ? base->is_inside_tree() : is_inside_tree());
		if (framed || shot_pose_active) {
			const Vector2 v = shot_marker().basis_xform(spawn_position_offset);
			if (v.is_finite()) {
				return v;
			}
		}
	}
	return spawn_position_offset;
}

const World2D *PatternSpawner2D::target_world() const {
	BulletFactory2D *factory = get_bullet_factory();
	const Ref<World2D> world = factory != nullptr && factory->is_inside_tree() ? factory->get_world_2d() : get_world_2d();
	return world.ptr();
}

bool PatternSpawner2D::get_spin_enabled() const {
	return spin.enabled;
}

void PatternSpawner2D::set_spin_enabled(bool value) {
	spin.enabled = value;
	notify_property_list_changed(); // spin knobs gate on it (_validate_property)
	if (!Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		// Spinning needs _process even when auto-shooting is off.
		refresh_process_state_editor_guarded();
	}
}

double PatternSpawner2D::get_spin_speed_deg_per_sec() const {
	return spin.speed_deg_per_sec;
}

void PatternSpawner2D::set_spin_speed_deg_per_sec(double value) {
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error((String(get_class()) + ": spin_speed_deg_per_sec must be finite, keeping the old value."));
		return;
	}
	spin.speed_deg_per_sec = value;
}

PatternSpawner2D::SpinMode PatternSpawner2D::get_spin_mode() const {
	return (SpinMode)spin.mode;
}

void PatternSpawner2D::set_spin_mode(SpinMode value) {
	if (value < SPIN_CONTINUOUS || value > SPIN_OSCILLATE) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid spin_mode, keeping the old value."));
		return;
	}
	spin.mode = value;
	notify_property_list_changed(); // speed vs amplitude/frequency per mode
}

double PatternSpawner2D::get_spin_amplitude_deg() const {
	return spin.amplitude_deg;
}

void PatternSpawner2D::set_spin_amplitude_deg(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": spin_amplitude_deg must be finite and >= 0, keeping the old value."));
		return;
	}
	spin.amplitude_deg = value;
}

double PatternSpawner2D::get_spin_frequency_hz() const {
	return spin.frequency_hz;
}

void PatternSpawner2D::set_spin_frequency_hz(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": spin_frequency_hz must be finite and >= 0, keeping the old value."));
		return;
	}
	spin.frequency_hz = value;
}

double PatternSpawner2D::get_spin_angle_deg() const {
	return spin.angle_deg;
}

void PatternSpawner2D::set_spin_angle_deg(double degrees) {
	if (!is_finite_real2d(degrees)) {
		UtilityFunctions::push_error((String(get_class()) + "::set_spin_angle_deg: degrees must be finite, keeping the old angle."));
		return;
	}
	if (spin.mode == SPIN_OSCILLATE) {
		UtilityFunctions::push_error((String(get_class()) + "::set_spin_angle_deg: in Oscillate mode the angle follows spin_amplitude_deg and spin_frequency_hz; use reset_spin_angle() to restart the swing. Keeping the old angle."));
		return;
	}
	spin.angle_deg = Math::fposmod(degrees, 360.0);
	if (preview_active()) {
		set_preview_pose(spin.angle_deg);
	}
}

void PatternSpawner2D::reset_spin_angle() {
	spin.reset();
	if (spin.random_start_phase) {
		roll_spin_start_phase();
	}
	if (preview_active()) {
		set_preview_pose(spin.angle_deg); // like set_spin_angle_deg: the gizmo follows at once
	}
}

void PatternSpawner2D::advance_spin(double delta) {
	spin.advance(delta);
}

double PatternSpawner2D::get_reload_jitter_sec() const { return cadence.reload_jitter_sec; }

void PatternSpawner2D::set_reload_jitter_sec(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": reload_jitter_sec must be finite and >= 0, keeping the old value."));
		return;
	}
	cadence.reload_jitter_sec = value;
	clamp_shoot_wait_to_settings();
}

// Burst / telegraph / targeting / perf setters: same reject-and-keep
// contract as every other spawner knob (validated setters never leave a
// half-applied value behind).
bool PatternSpawner2D::get_burst_enabled() const {
	return cadence.burst_enabled;
}

void PatternSpawner2D::set_burst_enabled(bool value) {
	cadence.burst_enabled = value;
	notify_property_list_changed(); // burst_* knobs gate on it
	if (!value) {
		// A running chain ends with its first-shot warning; a plain
		// telegraphed shot (no chain) is not a burst's and keeps its warning.
		// Cleared BEFORE burst_finished: a handler that starts its own chain
		// (or a telegraphed shot) keeps its warning, and a handler may free
		// this spawner (nothing is written after the emit).
		if (cadence.telegraph_pending && cadence.burst_shots_left > 0) {
			cadence.telegraph_pending = false;
			cadence.telegraph_time_left = 0.0;
		}
		cancel_burst_chain();
	} else if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		set_loop_active(true);
	}
}

int PatternSpawner2D::get_burst_count() const {
	return cadence.burst_count;
}

void PatternSpawner2D::set_burst_count(int value) {
	// No upper cap: a chain fires one shot per interval (max_shots_per_frame
	// bounds a frame), so any length the developer picks is cheap.
	if (value < 1) {
		UtilityFunctions::push_error(String(get_class()) + ": burst_count must be >= 1, keeping the old value.");
		return;
	}
	cadence.burst_count = value;
	// A running chain never exceeds the new count (shot indexes stay 1..n).
	// Shrunk to the shots already fired, the chain ends with its report
	// (cancel_burst_chain must still see it running).
	if (cadence.burst_shots_left > 0) {
		const int left = MAX(0, MIN(cadence.burst_shots_left, cadence.burst_count - cadence.burst_shots_fired));
		if (left == 0) {
			cancel_burst_chain();
		} else {
			cadence.burst_shots_left = left;
		}
	}
}

double PatternSpawner2D::get_burst_interval_sec() const {
	return cadence.burst_interval_sec;
}

void PatternSpawner2D::set_burst_interval_sec(double value) {
	if (!is_finite_real2d(value) || !(value > 0.0)) {
		UtilityFunctions::push_error((String(get_class()) + ": burst_interval_sec must be finite and > 0, keeping the old value."));
		return;
	}
	cadence.burst_interval_sec = value;
}

bool PatternSpawner2D::get_burst_alternate_mirror() const {
	return cadence.burst_alternate_mirror;
}

void PatternSpawner2D::set_burst_alternate_mirror(bool value) {
	cadence.burst_alternate_mirror = value;
}

bool PatternSpawner2D::get_telegraph_enabled() const {
	return cadence.telegraph_enabled;
}

void PatternSpawner2D::set_telegraph_enabled(bool value) {
	cadence.telegraph_enabled = value;
	notify_property_list_changed(); // telegraph_sec gates on it
	if (!value) {
		cadence.telegraph_pending = false;
		cadence.telegraph_time_left = 0.0;
	} else if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		set_loop_active(true);
	}
}

double PatternSpawner2D::get_telegraph_sec() const {
	return cadence.telegraph_sec;
}

void PatternSpawner2D::set_telegraph_sec(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": telegraph_sec must be finite and >= 0, keeping the old value."));
		return;
	}
	cadence.telegraph_sec = value;
}

int PatternSpawner2D::get_reload_jitter_seed() const {
	return cadence.reload_jitter_seed;
}

void PatternSpawner2D::set_reload_jitter_seed(int value) {
	if (value < 0) {
		UtilityFunctions::push_error((String(get_class()) + ": reload_jitter_seed must be >= 0 (0 = non-deterministic), keeping the old value."));
		return;
	}
	cadence.reload_jitter_seed = value;
}

int PatternSpawner2D::get_burst_shots_left() const {
	return cadence.burst_shots_left;
}

void PatternSpawner2D::reset_shooting() {
	const bool was_active = auto_shooting_active();
	++cadence.serial;
	cadence.volleys_fired = 0;
	cadence.shooting_paused = false;
	cadence.oneshot_volleys_left = -1;
	cadence.shoot_time_left = cadence.shoot_initial_delay_sec;
	cadence.shoot_initial_wait = true;
	restart_owned_clocks();
	// Burst/telegraph chains never survive a restart: a stale mid-burst
	// countdown firing into a reset wave would double-fire volleys. A
	// running chain ends with its burst_finished report.
	cancel_burst_chain();
	cadence.telegraph_pending = false;
	cadence.telegraph_time_left = 0.0;
	// Pattern-list sequencers clear with the rest: resuming a stale queue
	// into a reset wave would fire another wave's pattern entries.
	stop_pattern_list();
	if (is_inside_tree()) {
		refresh_process_state();
	}
	// Transitions only (like every other emitter): a spawner that was
	// already firing restarts its cadence silently.
	if (!was_active && auto_shooting_active() && reports_shooting_transitions(this)) {
		emit_on2d(this, "shooting_started");
	}
}

void PatternSpawner2D::fire_n_volleys(int n) {
	if (n <= 0) {
		UtilityFunctions::push_error((String(get_class()) + "::fire_n_volleys: n must be > 0."));
		return;
	}
	// One-shot budget only: max_volleys is never touched, so an unlimited
	// spawner stays unlimited. Replaces any previous budget. Unpauses: an
	// explicit fire request resumes a paused wave (the budget pauses it again
	// when spent). Armed while disabled too: volleys fire once re-enabled.
	++cadence.serial;
	cadence.oneshot_volleys_left = n;
	const bool was_active = auto_shooting_active();
	cadence.shooting_paused = false;
	if (is_inside_tree()) {
		refresh_process_state();
	}
	if (!was_active && auto_shooting_active() && reports_shooting_transitions(this)) {
		emit_on2d(this, "shooting_started");
	}
}

void PatternSpawner2D::pause_shooting() {
	const bool was_active = auto_shooting_active();
	cadence.shooting_paused = true;
	if (is_inside_tree()) {
		refresh_process_state();
	}
	if (was_active && !auto_shooting_active() && reports_shooting_transitions(this)) {
		emit_on2d(this, "shooting_stopped");
	}
}

void PatternSpawner2D::resume_shooting() {
	const bool was_active = auto_shooting_active();
	cadence.shooting_paused = false;
	if (is_inside_tree()) {
		refresh_process_state();
	}
	if (!was_active && auto_shooting_active() && reports_shooting_transitions(this)) {
		emit_on2d(this, "shooting_started");
	}
}

bool PatternSpawner2D::is_shooting_paused() const {
	return cadence.shooting_paused;
}

double PatternSpawner2D::get_shoot_time_left() const {
	return auto_shooting_active() ? Math::max(cadence.shoot_time_left, 0.0) : 0.0;
}

double PatternSpawner2D::get_burst_time_left() const {
	if (cadence.burst_shots_left <= 0) {
		return 0.0;
	}
	// The chain's first shot waits behind its warning.
	return Math::max(cadence.telegraph_pending ? cadence.telegraph_time_left : cadence.burst_time_left, 0.0);
}

bool PatternSpawner2D::is_telegraph_pending() const {
	return cadence.telegraph_pending;
}

double PatternSpawner2D::get_telegraph_time_left() const {
	return cadence.telegraph_pending ? Math::max(cadence.telegraph_time_left, 0.0) : 0.0;
}

double PatternSpawner2D::get_pattern_list_time_left() const {
	return cadence.pattern_list_active ? Math::max(cadence.pattern_list_time_left, 0.0) : 0.0;
}

int PatternSpawner2D::volleys_remaining() const {
	return cadence.volleys_remaining();
}

// Work that keeps _process alive independently of auto-shooting. The single
// source of truth for the keep-awake set: needs_process() and the two
// "auto-shooting stopped" sleep paths in _process/shoot_once all use it, so a
// new subsystem (e.g. movement) is added in exactly one place.
bool PatternSpawner2D::needs_process_besides_shooting() const {
	return spin.enabled || needs_process_owned() || preview_active() || graze_preview_active() || cadence.burst_shots_left > 0 || cadence.telegraph_pending || cadence.pattern_list_active || movement_active();
}

bool PatternSpawner2D::needs_process() const {
	return auto_shooting_active() || needs_process_besides_shooting();
}

void PatternSpawner2D::refresh_process_state() {
	if (!is_inside_tree()) {
		return;
	}
	if (Engine::get_singleton()->is_editor_hint()) {
		// The editor never shoots: only the preview may keep _process alive.
		update_preview_process_state();
		return;
	}
	set_loop_active(needs_process());
}

void PatternSpawner2D::refresh_process_state_editor_guarded() {
	if (!Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		set_loop_active(needs_process());
	}
}

// Any configuration change: the auto-fire error latch re-arms (a new
// misconfiguration reports again) and the editor's warning triangle updates.
void PatternSpawner2D::on_config_changed() {
	shoot_error_latch = 0;
	on_config_changed_owned();
	refresh_editor_warnings();
}

void PatternSpawner2D::refresh_editor_warnings() {
	if (Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		update_configuration_warnings();
	}
}

// ---- Editor configuration warnings ------------------------------------------
// The yellow triangle in the scene dock: every misconfiguration that would
// make a shot fail (or the spawner silently do nothing) is listed here, so
// non-programmers see the problem before pressing play.
PackedStringArray PatternSpawner2D::_get_configuration_warnings() const {
	PackedStringArray out;
	warn_of_sub_thread2d(*this, out);
	if (bullet_factory_path.is_empty() && bullet_factory == nullptr) {
		if (is_inside_tree() && get_bullet_factory() == nullptr) {
			out.push_back("No BulletFactory2D in this world: an empty bullet_factory_path fires into the factory of the world the spawner runs in (fine for a scene instanced into one that has a factory); otherwise add one or set bullet_factory_path.");
		}
	} else if (is_inside_tree() && get_bullet_factory() == nullptr) {
		out.push_back("bullet_factory_path does not point to a BulletFactory2D.");
	}
	append_payload_warnings(out);
	if ((pattern_source == PATTERN_FROM_HELPER_AIMED || pattern_source == PATTERN_FROM_HELPER_CORRIDOR) && helper_aimed_target_path.is_empty() && helper_aimed_target_group.is_empty() && !actor_id && !turret_id) {
		out.push_back(pattern_source == PATTERN_FROM_HELPER_AIMED ? "Aimed pattern needs helper_aimed_target (the node to aim at) or helper_aimed_target_group." : "Corridor pattern aims at helper_aimed_target or helper_aimed_target_group (falls back to the static aim direction without one).");
	}
	if (pattern_source == PATTERN_FROM_HELPER_PATH2D && helper_path2d_path.is_empty()) {
		out.push_back("Path2D pattern needs helper_path2d_path (a Path2D with a curve).");
	}
	if (pattern_source == PATTERN_FROM_HELPER_CUSTOM && helper_custom_transforms.is_empty()) {
		out.push_back("Custom pattern has no helper_custom_transforms.");
	}
	if (movement.enabled && movement.path.is_empty()) {
		out.push_back("movement_enabled is on but movement_path is empty: assign a Path2D to move along.");
	}
	append_setup_warnings(out);
	if (graze_enabled) {
		bool any_zone = false;
		for (int i = 0; i < graze_zones.size(); ++i) {
			const Variant entry = graze_zones[i];
			const GrazeZone2D *zone = live_object2d<GrazeZone2D>(entry);
			if (zone == nullptr) {
				out.push_back("graze_zones[" + String::num_int64(i) + "] is empty.");
				continue;
			}
			any_zone = true;
		}
		if (!any_zone) {
			out.push_back(String("Graze is enabled but graze_zones is empty: no ") + shot_noun() + " of this spawner can be grazed.");
		}
		if (graze_target_source == GRAZE_SOURCE_NODE_GROUP && graze_targets.config.node_group.is_empty()) {
			out.push_back("graze_target_source is Node Group but graze_node_group is empty: no graze target is found.");
		} else if (graze_target_source == GRAZE_SOURCE_NODE_PATH && graze_targets.config.target_path.is_empty()) {
			out.push_back("graze_target_source is Node Path but graze_target_path is empty: no graze target is found.");
		} else if (graze_target_source == GRAZE_SOURCE_NODE_NAME && graze_targets.config.node_name.is_empty()) {
			out.push_back("graze_target_source is Node Name but graze_node_name is empty: no graze target is found.");
		} else if (graze_target_source == GRAZE_SOURCE_NODE_CHILDREN && graze_targets.config.children_parent_path.is_empty()) {
			out.push_back("graze_target_source is Node Children but graze_children_parent_path is empty: no graze target is found.");
		} else if (graze_target_source == GRAZE_SOURCE_GLOBAL_POSITIONS && graze_targets.config.global_positions.is_empty()) {
			out.push_back("graze_target_source is Global Positions but graze_global_positions is empty: no graze target is found.");
		}
	}
	if (sound_enabled) {
		bool any_sound = false;
		for (int i = 0; i < sound_effects.size(); ++i) {
			const Variant entry = sound_effects[i];
			if (sound_entry_of(entry) == nullptr) {
				out.push_back("sound_effects[" + String::num_int64(i) + "] is empty.");
				continue;
			}
			any_sound = true;
		}
		if (!any_sound) {
			out.push_back(String("Sound is enabled but sound_effects is empty: no ") + shot_noun() + " of this spawner plays sounds.");
		}
		if (sound_listener_source == SOUND_LISTENER_NODE_GROUP && sound_targets.config.node_group.is_empty()) {
			out.push_back("sound_listener_source is Node Group but sound_listener_node_group is empty: sounds measure from Godot's listener.");
		} else if (sound_listener_source == SOUND_LISTENER_NODE_PATH && sound_targets.config.target_path.is_empty()) {
			out.push_back("sound_listener_source is Node Path but sound_listener_path is empty: sounds measure from Godot's listener.");
		} else if (sound_listener_source == SOUND_LISTENER_NODE_NAME && sound_targets.config.node_name.is_empty()) {
			out.push_back("sound_listener_source is Node Name but sound_listener_node_name is empty: sounds measure from Godot's listener.");
		} else if (sound_listener_source == SOUND_LISTENER_NODE_CHILDREN && sound_targets.config.children_parent_path.is_empty()) {
			out.push_back("sound_listener_source is Node Children but sound_listener_children_parent_path is empty: sounds measure from Godot's listener.");
		} else if (sound_listener_source == SOUND_LISTENER_GLOBAL_POSITIONS && sound_targets.config.global_positions.is_empty()) {
			out.push_back("sound_listener_source is Global Positions but sound_listener_global_positions is empty: sounds measure from Godot's listener.");
		}
	}
	if (clash_enabled && clash.is_null()) {
		out.push_back(String("clash_enabled is on but clash is empty: no ") + shot_noun() + " of this spawner clashes. Assign a BulletClash2D.");
	}
	return out;
}

bool PatternSpawner2D::shoot_once() {
	if (shot_owner_dying()) {
		return false; // freed from a handler (the free finishes this frame): never shoots again
	}
	// No nesting: every emit below runs user handlers synchronously, and a
	// nested shoot_once() would recurse past the volley cap. Per-spawner latch
	// stops self-recursion; global depth stops cross-spawner A->B->A ping-pong.
	if (shoot_once_reentrant_guard || g_shoot_once_nesting_depth > 0) {
		UtilityFunctions::push_error((String(get_class()) + "::shoot_once: re-entrant call from inside a spawner signal handler is not allowed (" + nested_shot_signal_names() + "). Use call_deferred(\"shoot_once\") instead."));
		return false;
	}
	// Latch held for the whole body; every return below goes through
	// fail_early or the single clear-point, never a bare return.
	shoot_once_reentrant_guard = true;
	++g_shoot_once_nesting_depth;
	cadence.last_shot_spent_budget = false;
	auto fail_early = [&](const String &message, const StringName &skip_reason, bool with_signal) -> bool {
		// Auto-fire repeats the same misconfiguration every interval: report
		// it once until the configuration changes or a shot succeeds (manual
		// shoot_once() calls always report). Empty = no error text.
		if (!message.is_empty()) {
			const uint32_t key = (uint32_t)message.hash();
			if (!auto_fire_in_progress || shoot_error_latch != key) {
				UtilityFunctions::push_error(message);
			}
			if (auto_fire_in_progress) {
				shoot_error_latch = key;
			}
		}
		if (with_signal) {
			emit_on2d(this, "volley_skipped", skip_reason);
		}
		clear_shoot_once_latch();
		return false;
	};
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return fail_early((String(get_class()) + "::shoot_once: no BulletFactory2D assigned (bullet_factory_path)."), StringName("no_factory"), true);
	}
	warn_if_world_factory_ambiguous(factory);
	if (!shot_is_due && !shot_pose_active && held_by_turret()) {
		return fail_early(String(), StringName("no_target"), true);
	}
	{
		const ShotRefusal2D refusal = shot_preflight(factory);
		if (refusal.refused) {
			return fail_early(refusal.message, refusal.reason, refusal.with_signal);
		}
	}
	// Despawn bounds: bullets born outside them (and not flying in) would be
	// culled on the first tick, so a muzzle outside simply does not shoot.
	// Edges count as inside, like the cull pass.
	if (muzzle_outside_despawn_bounds(factory)) {
		return fail_early(String(), StringName("outside_despawn_bounds"), true);
	}
	{
		const ShotRefusal2D refusal = shot_prepare();
		if (refusal.refused) {
			return fail_early(refusal.message, refusal.reason, refusal.with_signal);
		}
	}
	// Native shot buffer: no TypedArray / Variant per bullet anywhere between
	// the pattern bake and the volley setup (spawn_volley_span).
	shot_reports_muted = auto_fire_in_progress && shoot_error_latch != 0;
	collect_shot(shot_transforms);
	shot_reports_muted = false;
	if (shot_owner_dying()) {
		// The aimed target's get_velocity (user code) freed this spawner:
		// the free waits for the shot, which reports nothing.
		return fail_early(String(), StringName("dropped"), false);
	}
	if (shot_transforms.empty() && nobody_to_aim_at()) {
		return fail_early(String(), StringName("no_aimed_target"), true);
	}
	if (shot_transforms.empty()) {
		// Fail loud with the mode name: the generic factory "no transforms"
		// error alone never says which source misfired (unset aimed target,
		// rejected helper input, ...). The cause was already reported above.
		// Reported as a skipped volley (not just an error) so games can fall
		// back instead of log-diving.
		return fail_early(String(String((String(get_class()) + "::shoot_once: pattern_source ")) + pattern_source_name(pattern_source) + " produced no transforms, volley skipped.").utf8().get_data(), StringName("no_transforms"), true);
	}
	// Randomization: per-bullet scale / rotation / position rolls on top of
	// the pattern (all off = untouched shot, nothing drawn). What the shot
	// fires rolls its own channels in fire_shot, right after these.
	if (randomization_active()) {
		randomize_shot_transforms(shot_transforms);
	}
	warn_half_configured_once();
	const int fired_before = cadence.volleys_fired;
	const ShotResult2D result = fire_shot(shot_transforms);
	if (result.refusal.refused) {
		return fail_early(result.refusal.message, result.refusal.reason, result.refusal.with_signal);
	}
	const int fired_amount = result.amount;
	const bool cadence_replaced = result.cadence_replaced;
	// The shot succeeded (no drop path follows): spawner-only entries fire
	// at the spawner's global position.
	fire_spawner_sound(SPAWNER_SOUND_SHOT, fired_amount);
	// One-shot budget counts every fired volley (auto or manual) without
	// touching max_volleys. Spent budget pauses via the standard path, so
	// transitions stay consistent; placed after volley_fired so the last
	// volley's signal precedes the stop.
	if (!cadence_replaced && cadence.oneshot_volleys_left > 0 && --cadence.oneshot_volleys_left == 0) {
		// Spent: the budget clears itself (volleys_remaining and a later
		// resume_shooting() behave like an unlimited spawner again).
		cadence.oneshot_volleys_left = -1;
		cadence.last_shot_spent_budget = true;
		pause_shooting();
	}
	// Exact-equality = transition only: further manual shots past the cap do
	// not re-emit, and the setter path reports its own transition.
	// NOTE: a shooting_finished handler runs while the latch is still up, so
	// a nested shoot_once() from there is rejected the same way.
	// The shot that tripped the cap reports it: a handler's new budget
	// (fire_n_volleys) never lifts max_volleys; a reset (the count went back)
	// leaves nothing to report.
	if (cadence.max_volleys >= 0 && cadence.volleys_fired == fired_before + 1 && cadence.volleys_fired == cadence.max_volleys) {
		// Stop shooting, but stay awake while spinning, retargeting, bursting,
		// telegraphing, sequencing, or previewing (same keep-awake set as everywhere else).
		set_loop_active(needs_process_besides_shooting());
		// shooting_* signals track auto-fire: manual shots on a spawner with
		// auto-shooting off never report a finish.
		if (cadence.shooting_enabled && reports_shooting_transitions(this)) {
			emit_on2d(this, "shooting_finished");
		}
	}
	shoot_error_latch = 0;
	clear_shoot_once_latch();
	on_shot_fired();
	return true;
}

void PatternSpawner2D::append_half_configured(uint32_t &r_bits, std::vector<String> &r_texts) const {
	if (graze_enabled) {
		bool any_zone = false;
		for (int i = 0; i < graze_zones.size() && !any_zone; ++i) {
			any_zone = live_object2d<GrazeZone2D>(graze_zones[i]) != nullptr;
		}
		if (!any_zone) {
			r_bits |= 1u << 0;
			r_texts.push_back(String("graze_enabled is on but graze_zones is empty: no ") + shot_noun() + " of this spawner can be grazed. Add a GrazeZone2D.");
		}
	}
	if (clash_enabled && clash.is_null()) {
		r_bits |= 1u << 1;
		r_texts.push_back(String("clash_enabled is on but clash is empty: no ") + shot_noun() + " of this spawner clashes. Assign a BulletClash2D.");
	}
}

void PatternSpawner2D::warn_half_configured_once() {
	uint32_t bits = 0;
	std::vector<String> texts;
	append_half_configured(bits, texts);
	const uint32_t fresh = bits & ~warned_half_configured;
	warned_half_configured = bits;
	if (fresh == 0) {
		return;
	}
	// Texts come in bit order: warn the ones that just appeared.
	int text = 0;
	for (int bit = 0; bit < 32 && text < (int)texts.size(); ++bit) {
		if ((bits & (1u << bit)) == 0) {
			continue;
		}
		if (fresh & (1u << bit)) {
			UtilityFunctions::push_warning(String(get_class()) + ": " + texts[text]);
		}
		++text;
	}
}

ShotResult2D PatternSpawner2D::fire_shot(std::vector<Transform2D> &transforms) {
	// The abstract base fires nothing (it is never instantiated): the derived
	// spawner decides what a shot spawns.
	ShotResult2D result;
	result.refusal = ShotRefusal2D::refuse(String(), StringName("factory_refused"), true);
	return result;
}

bool PatternSpawner2D::shoot_from(const Transform2D &global_transform, double extra_spin_deg) {
	return shoot_from_with_velocity(global_transform, extra_spin_deg, Vector2());
}

bool PatternSpawner2D::shoot_from_with_velocity(const Transform2D &global_transform, double extra_spin_deg, const Vector2 &inherited_velocity) {
	if (shoot_once_reentrant_guard || g_shoot_once_nesting_depth > 0) {
		return shoot_once(); // refused with shoot_once's nesting error, before the pose is touched
	}
	// The spin feeds real_t math: a finite double past FLT_MAX is INF there (and
	// the shot fired unspun without a word).
	if (!global_transform.is_finite() || !BulletVolley2D::is_transform_invertible_safe(global_transform) || !is_finite_real2d(extra_spin_deg) || !inherited_velocity.is_finite()) {
		UtilityFunctions::push_error(String(get_class()) + "::shoot_from: global_transform must be finite and invertible (and the spin finite), nothing fired.");
		return false;
	}
	struct PoseScope {
		PatternSpawner2D *self;
		uint64_t id;
		~PoseScope() {
			// A handler of the shot may have freed this spawner (refused and
			// queued): touch it only while it lives.
			if (ObjectDB::get_instance(ObjectID(id)) == self) {
				self->shot_pose_active = false;
			}
		}
	} scope{ this, get_instance_id() };
	shot_pose_active = true;
	shot_pose = global_transform;
	shot_pose_extra_spin_deg = extra_spin_deg;
	shot_pose_velocity = inherited_velocity;
	return shoot_once();
}

bool PatternSpawner2D::emit_shot_from(const Transform2D &global_transform, double extra_spin_deg, const Vector2 &inherited_velocity, double overshoot_sec) {
	const uint64_t self_id = get_instance_id();
	const bool was_auto = auto_fire_in_progress;
	auto_fire_in_progress = true;
	shot_overshoot_sec = Math::is_finite(overshoot_sec) && overshoot_sec > 0.0 ? overshoot_sec : 0.0;
	shot_timed = true;
	const bool fired = shoot_from_with_velocity(global_transform, extra_spin_deg, inherited_velocity);
	if (!user_code_freed2d(this, self_id)) {
		auto_fire_in_progress = was_auto; // a handler may have freed this spawner
		clear_shot_timing();
	}
	return fired;
}

bool PatternSpawner2D::shoot_late(double late_sec) {
	if (shoot_once_reentrant_guard || g_shoot_once_nesting_depth > 0) {
		return shoot_once(); // refused with shoot_once's nesting error, before the running shot's timing is touched
	}
	if (!Math::is_finite(late_sec) || late_sec < 0.0) {
		UtilityFunctions::push_error(String(get_class()) + "::shoot_late: late_sec must be a finite number >= 0, nothing fired.");
		return false;
	}
	const uint64_t self_id = get_instance_id();
	shot_overshoot_sec = late_sec;
	shot_timed = true;
	const bool fired = shoot_once();
	if (!user_code_freed2d(this, self_id)) {
		clear_shot_timing(); // a handler may have freed this spawner
	}
	return fired;
}

void PatternSpawner2D::set_shot_overshoot(double clock_seconds) {
	const double scale = get_process_time_scale();
	shot_overshoot_sec = Math::is_finite(clock_seconds) && clock_seconds > 0.0 && scale > 0.0 && Math::is_finite(scale) ? clock_seconds / scale : 0.0;
	shot_timed = true;
}

Transform2D PatternSpawner2D::get_shot_frame() const {
	const Transform2D marker = shot_marker();
	const real_t spin_rad = Math::deg_to_rad((real_t)(spin.angle_deg + (shot_pose_active ? shot_pose_extra_spin_deg : 0.0)));
	if (!Math::is_finite(spin_rad) || spin_rad == (real_t)0.0) {
		return marker;
	}
	const Transform2D turn(spin_rad, Vector2());
	Transform2D out = marker;
	out.columns[0] = turn.basis_xform(marker.columns[0]);
	out.columns[1] = turn.basis_xform(marker.columns[1]);
	return out;
}

Transform2D PatternSpawner2D::shot_marker() const {
	if (shot_pose_active) {
		return shot_pose;
	}
	// The effective generator decides, also for a spawner outside the tree
	// whose generator is in it (the collect builds the pattern there: the
	// muzzle check and the pattern must read the same pose).
	const Node2D *base = get_effective_generator();
	return (base != nullptr && base != this && base->is_inside_tree()) ? base->get_global_transform() : get_global_transform();
}

// Deferred variant for signal handlers / physics callbacks: queues the shot
// so it runs after the current emission / physics step instead of nesting.
bool PatternSpawner2D::shoot_once_deferred() {
	if (!is_inside_tree()) {
		UtilityFunctions::push_error((String(get_class()) + "::shoot_once_deferred: spawner is not inside the tree, shot dropped."));
		return false;
	}
	call_deferred("shoot_once");
	return true;
}

void PatternSpawner2D::native_ready() {
	// Same contract as BulletFactory2D::_ready: never arm shooting in the
	// editor. Extension nodes still get _ready/_process there, and without
	// this the shoot timer would fire against a factory that is deliberately
	// never ready outside the running game.
	if (Engine::get_singleton()->is_editor_hint()) {
		// Editor preview: the tracked-sources loop (_process) refreshes
		// markers/generator/target/children moves. (Transform notifications
		// are deliberately NOT enabled: nothing consumed them, and every
		// move of a spawner would pay a notification.)
		update_preview_process_state();
		rebuild_preview();
		refresh_graze_preview();
		return;
	}
	// Runtime: the preview draws only when the user opted into a runtime
	// preview (its canvas items are never saved: nothing to clean up).
	if (!preview_active()) {
		remove_preview_layers();
	} else {
		rebuild_preview();
	}
	// The same stray cleanup for the spawner's own ring layer.
	if (!graze_preview_active()) {
		graze_preview_free_item();
	} else {
		refresh_graze_preview();
	}
	if (spin.random_start_phase) {
		roll_spin_start_phase(); // each spawner starts its spin somewhere else
	}
	// Controls called before the tree (pause, fire_n_volleys, ...) are kept:
	// only the timer arms here.
	cadence.shoot_time_left = cadence.shoot_initial_delay_sec;
	cadence.shoot_initial_wait = true;
	// The derived spawner's clocks (bullets: the retarget stagger).
	restart_owned_clocks();
	queue_warm_up();
	// Movement autostart: the spawner's pose when it enters play is the
	// RELATIVE_TO_START anchor.
	movement.autostart_pending = false;
	if (movement.enabled && movement.autostart && !movement.playing) {
		movement.has_last_position = false;
		movement.finished = false;
		movement.legs_completed = 0;
		movement.leg_elapsed = 0.0;
		movement_play();
	}
	if (preview_active()) {
		set_loop_active(true);
	} else {
		refresh_process_state();
	}
	if (auto_shooting_active()) {
		emit_on2d(this, "shooting_started");
	}
}

void PatternSpawner2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	// The callbacks (core/native_callbacks2d.hpp): gated by the plugin's own
	// switches, a script may keep the engine processing for its callbacks.
	if (p_what == NOTIFICATION_PROCESS) {
		if (callbacks.idle_on) {
			native_process(get_process_delta_time());
		}
		return;
	}
	if (p_what == NOTIFICATION_PHYSICS_PROCESS) {
		if (callbacks.physics_on) {
			native_physics_process(get_physics_process_delta_time());
		}
		return;
	}
	if (p_what == NOTIFICATION_READY) {
		native_ready();
		return;
	}
	if (p_what == NOTIFICATION_RESET_PHYSICS_INTERPOLATION) {
		on_interpolation_reset();
		return;
	}
	if (p_what == NOTIFICATION_CHILD_ORDER_CHANGED) {
		// Instant refresh for marker changes under this spawner. Markers under
		// an external generator are picked up by the _process dirty-check
		// instead (no notification arrives here for another node's children).
		if (is_inside_tree()) {
			rebuild_preview();
			// Rebuild already re-snapshots; the loop below stays in sync.
		}
	} else if (p_what == NOTIFICATION_PREDELETE) {
		if (destroying) {
			cancel_free(); // a free from user code the destructor ran (a dropped member Ref)
			return;
		}
		if (emit_guard.depth > 0) {
			// Freed from a handler of one of our own signals (a release
			// build: debug builds refuse first). The emit queues it.
			cancel_free();
			emit_guard.refused_free = true;
			queue_free(); // queued at once like any free inside user code (the emit's own queue_free repeats harmlessly)
			return;
		}
		if (user_code_depth2d() > 0) {
			// The runtime model (core/user_code_scope2d.hpp): inside user code the
			// plugin called, a free() of any plugin object acts like queue_free():
			// refused now (Godot detaches the node), deleted at the end of the
			// frame, outside any user code (so this refusal never repeats). Its
			// bullets learn their fate now, as a deletion here always did.
			cancel_free();
			queue_free();
			apply_orphan_policies_once();
			return;
		}
		if (shoot_once_reentrant_guard) {
			// Unreachable by design: every user-code channel of a shot runs
			// inside the user-code scope (refused above). Measured never to
			// fire (full suite, 200 chaos seeds, 30 mix seeds, the soak);
			// kept as a safety net because the alternative is a deletion
			// under the running shot. Refuse, queue at the latch's
			// clear-point, and say so: reaching it is a plugin bug.
			cancel_free();
			refused_free_during_shot = true;
			UtilityFunctions::push_error(String(get_class()) + ": internal error: freed inside a shot outside the user-code scope; the free was turned into queue_free(). Please report this as a bug.");
			return;
		}
		// Freed for good (a reparent never gets here).
		apply_orphan_policies_once();
	} else if (p_what == NOTIFICATION_POST_ENTER_TREE) {
		// Movement switched on while out of the tree after the first _ready
		// (a pooled enemy, a reparent): autostart now (_ready never runs again).
		if (movement.autostart_pending && is_node_ready() && !Engine::get_singleton()->is_editor_hint()) {
			movement.autostart_pending = false;
			if (movement.enabled && movement.autostart && !movement.playing) {
				movement_play();
			}
		}
	} else if (p_what == NOTIFICATION_ENTER_TREE) {
		// The world may differ from the one the factory fallback was found in.
		world_factory_id = 0;
		find_turret();
		fill_assigned_node_paths();
		// Setters only refresh the process flag inside the tree: settings changed
		// while out of it (a pooled spawner) take effect on re-entry.
		refresh_process_state();
		queue_warm_up(); // maybe another factory
	} else if (p_what == NOTIFICATION_DISABLED) {
		on_disabled_owned();
	} else if (p_what == NOTIFICATION_EXIT_TREE) {
		// Leaving the tree (reparent, scene change, quit). Reparenting must
		// not lose state, so assigned nodes (id-validated caches), tracked
		// volleys, burst chains, telegraphs and pattern lists are KEPT: they
		// pause with _process and resume on re-entry. Only the preview gizmo
		// is dropped (its canvas items are freed at once: one under an
		// external generator would stay drawn); a re-entry builds a new one.
		leave_turret();
		remove_preview_layers();
		graze_preview_free_item(); // a re-entry may land on another canvas
		preview.tracked_base = nullptr;
		preview.tracked_base_id = 0;
		preview.tracked_has_base_global = false;
		preview.tracked_spin_angle = 0.0;
		preview.tracked_target_id = 0;
		preview.tracked_has_target_origin = false;
		preview.tracked_marker_origins.clear();
		preview.tracked_marker_rots.clear();
		preview.tracked_marker_ids.clear();
		preview.tracked_child_count = -1;
		preview.tracked_has_self = false;
		preview.tracked_custom_transforms.clear();
		preview.path2d_sample_cooldown = 0;
		preview.tracked_path2d_node_id = 0;
		preview.tracked_has_path2d_node_global = false;
		on_exit_tree_owned();
		// The next pose after re-entry is a jump, not motion: report no
		// velocity for it (shots would inherit it).
		movement.jumped = true;
		movement.velocity = Vector2();
	}
}

void PatternSpawner2D::fill_assigned_node_paths() {
	// Paths are relative to the spawner: after a runtime reparent (or a
	// pointer assignment made out of the tree) the stored path is rewritten
	// from the live node it already points at, so saving the scene keeps
	// the right target.
	auto fill = [&](Node *cache, uint64_t id, NodePath &r_path) {
		const NodePath now = assigned_path_now(cache, id, NodePath());
		if (!now.is_empty()) {
			r_path = now;
		}
	};
	fill(bullet_factory, bullet_factory_id, bullet_factory_path);
	fill(transforms_generator, transforms_generator_id, transforms_generator_path);
	fill(helper_aimed_target, helper_aimed_target_id, helper_aimed_target_path);
	fill(helper_path2d_cache, helper_path2d_id, helper_path2d_path);
	fill(movement.path_cache, movement.path_id, movement.path);
}

NodePath PatternSpawner2D::assigned_path_now(const Node *cache, uint64_t id, const NodePath &stored) const {
	if (!stored.is_empty() || cache == nullptr || id == 0 || !is_inside_tree()) {
		return stored;
	}
	// The id first: the cache may point at a freed node.
	Node *live = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(id)));
	if (live == cache && live->is_inside_tree() && live->get_tree() == get_tree()) {
		return get_path_to(live);
	}
	return stored;
}

void PatternSpawner2D::set_time_scale(double value) {
	// Any finite scale (the volley tick caps the bullet time it covers).
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": time_scale must be finite and >= 0, keeping the old value."));
		return;
	}
	time_scale = value;
}

bool PatternSpawner2D::muzzle_outside_despawn_bounds(const BulletFactory2D *factory) const {
	if (shoot_outside_despawn_bounds || factory == nullptr || !factory->get_despawn_bounds_enabled()) {
		return false;
	}
	// Bullets that ignore the bounds are never culled, so there is nothing to
	// protect them from.
	if (shots_ignore_despawn_bounds()) {
		return false;
	}
	const Rect2 bounds = factory->get_despawn_bounds_rect();
	// Bullets are born at the effective generator (the transforms generator
	// when set), so that is where the muzzle sits.
	const Vector2 muzzle = shot_marker().get_origin() + resolve_spawn_offset_global();
	return muzzle.x < bounds.position.x || muzzle.y < bounds.position.y || muzzle.x > bounds.position.x + bounds.size.x || muzzle.y > bounds.position.y + bounds.size.y;
}

void PatternSpawner2D::find_turret() {
	leave_turret();
	for (Node *p = get_parent(); p; p = p->get_parent()) {
		if (!clock_owner_id && Object::cast_to<BulletHurtbox2D>(p)) {
			clock_owner_id = p->get_instance_id();
		}
		if (Object::cast_to<ActorState2D>(p)) {
			state_id = p->get_instance_id();
		}
		if (Object::cast_to<BulletCharacter2D>(p)) {
			actor_id = p->get_instance_id();
			break;
		}
	}
	if (BulletTurret2D *turret = BulletTurret2D::above(*this)) {
		turret_id = (uint64_t)turret->get_instance_id();
		turret->add_gun((uint64_t)get_instance_id());
	}
}

void PatternSpawner2D::leave_turret() {
	actor_id = state_id = clock_owner_id = 0;
	if (turret_id == 0) {
		return;
	}
	if (BulletTurret2D *turret = Object::cast_to<BulletTurret2D>(ObjectDB::get_instance(ObjectID(turret_id)))) {
		turret->remove_gun((uint64_t)get_instance_id());
	}
	turret_id = 0;
}

int64_t PatternSpawner2D::gun_mask() const {
	if (actor_id) {
		auto *c = Object::cast_to<BulletCharacter2D>(ObjectDB::get_instance(ObjectID(actor_id)));
		if (c && c->get_guns_hit_layers()) {
			return c->get_guns_hit_layers();
		}
	}
	return -1;
}

void PatternSpawner2D::count_actor_shot() const {
	if (actor_id && state_id) {
		if (auto *actor = Object::cast_to<BulletActor2D>(ObjectDB::get_instance(ObjectID(actor_id)))) {
			actor->fired(state_id);
		}
	}
}
bool PatternSpawner2D::held_by_turret() const {
	if (actor_id) {
		auto *actor = Object::cast_to<BulletCharacter2D>(ObjectDB::get_instance(ObjectID(actor_id)));
		if (!actor || actor->holds_gun(state_id)) {
			return true;
		}
	}
	if (turret_id == 0) {
		return false;
	}
	const BulletTurret2D *turret = Object::cast_to<BulletTurret2D>(ObjectDB::get_instance(ObjectID(turret_id)));
	return turret != nullptr && turret->holds_fire();
}

Variant PatternSpawner2D::get_turret_target() const {
	const BulletTurret2D *turret = turret_id != 0 ? Object::cast_to<BulletTurret2D>(ObjectDB::get_instance(ObjectID(turret_id))) : nullptr;
	if (turret_id) {
		return turret ? turret->get_target_or_place() : Variant();
	}
	auto *actor = actor_id ? Object::cast_to<BulletCharacter2D>(ObjectDB::get_instance(ObjectID(actor_id))) : nullptr;
	return actor ? actor->gun_target() : Variant();
}

double PatternSpawner2D::get_process_time_scale() const {
	double scale = time_scale * status_fire_rate;
	const auto *owner = clock_owner_id ? Object::cast_to<BulletHurtbox2D>(ObjectDB::get_instance(ObjectID(clock_owner_id))) : nullptr;
	if (owner) {
		scale *= owner->get_time_scale();
	}
	if (state_id && actor_id) {
		auto *state = Object::cast_to<ActorState2D>(ObjectDB::get_instance(ObjectID(state_id)));
		if (state && state->get_parent() && state->get_parent()->get_instance_id() == actor_id) {
			scale *= state->get_guns_time_scale();
		}
	}
	const BulletFactory2D *factory = get_bullet_factory();
	if (factory != nullptr) {
		scale *= factory->get_time_scale();
		if (factory->has_mask_time_scales()) {
			// An entry shared by shooter and shot counts only once.
			scale *= factory->mask_time_factor(effective_shot_mask() | (owner ? owner->get_collision_layer() : 0));
		}
	}
	return (Math::is_finite(scale) && scale > 0.0) ? scale : 0.0;
}

void PatternSpawner2D::native_process(double delta) {
	// Self-healing: even if processing gets enabled in the editor somehow
	// (e.g. set_shooting_enabled(true) from an editor dock), never shoot.
	// The editor only runs the preview live-refresh loop.
	if (Engine::get_singleton()->is_editor_hint()) {
		if (preview_active() && preview_sources_dirty()) {
			rebuild_preview();
		}
		if (graze_preview_active() || graze_preview_item.is_valid()) {
			refresh_graze_preview();
		}
		return;
	}
	if (effective_process_callback() != PROCESS_IDLE) {
		// Auto: the factory started interpolating. The loop moves to the
		// physics ticks (from the next one: this frame stepped already).
		set_loop_active(true);
		return;
	}
	// Idle steps once per frame: a handler that switched from Physics inside
	// this frame's physics step already stepped it.
	if (last_run_process_frame != Engine::get_singleton()->get_process_frames()) {
		run_frame(delta);
	}
}

void PatternSpawner2D::native_physics_process(double delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (effective_process_callback() != PROCESS_PHYSICS) {
		// Auto: the factory stopped interpolating. The loop moves to the idle
		// frames (this frame's idle step runs it: nothing stepped yet).
		set_loop_active(true);
		return;
	}
	run_frame(delta);
}

PatternSpawner2D::SpawnerProcessCallback PatternSpawner2D::effective_process_callback() const {
	if (Engine::get_singleton()->is_editor_hint()) {
		return PROCESS_IDLE;
	}
	if (process_callback != PROCESS_AUTO) {
		return process_callback;
	}
	const BulletFactory2D *factory = get_bullet_factory();
	return factory != nullptr && factory->use_physics_interpolation ? PROCESS_PHYSICS : PROCESS_IDLE;
}

void PatternSpawner2D::set_loop_active(bool active) {
	if (effective_process_callback() == PROCESS_IDLE) {
		callbacks.apply(*this, active, false);
	} else {
		callbacks.apply(*this, false, active);
	}
}

bool PatternSpawner2D::is_loop_active() const {
	return callbacks.idle_on || callbacks.physics_on;
}

void PatternSpawner2D::set_process_callback(SpawnerProcessCallback value) {
	if (value != PROCESS_IDLE && value != PROCESS_PHYSICS && value != PROCESS_AUTO) {
		UtilityFunctions::push_error(String(get_class()) + ": process_callback must be 0 (Idle), 1 (Physics) or 2 (Auto), keeping the old value.");
		return;
	}
	if (value == process_callback) {
		return;
	}
	const bool was_active = is_inside_tree() && is_loop_active();
	process_callback = value;
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		set_loop_active(was_active || needs_process());
	}
}

void PatternSpawner2D::set_volley_time_scale(double value) {
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error(String(get_class()) + ": volley_time_scale must be finite and >= 0 (0 freezes what this spawner fired), keeping the old value.");
		return;
	}
	volley_time_scale = value;
}

double PatternSpawner2D::get_fired_time_factor() const {
	return (time_scale_affects_volleys ? time_scale : 1.0) * volley_time_scale;
}

void PatternSpawner2D::run_frame(double delta) {
	++run_frame_count;
	last_run_process_frame = Engine::get_singleton()->get_process_frames();
	bool delta_ok = Math::is_finite(delta) && delta > 0.0;
	if (delta_ok && delta > 0.5) {
		delta = 0.5; // clamp hitch spikes so one stall can't fast-forward volleys
	}
	if (delta_ok) {
		// The spawner's clock: real delta (hitch-clamped above) x its own
		// time_scale x the factory's. A product of 0 freezes everything below
		// (movement, spin, countdowns) and the remaining times resume exactly.
		delta *= get_process_time_scale();
		if (!(delta > 0.0) || !Math::is_finite(delta)) {
			delta_ok = false;
			movement.velocity = Vector2(); // standing still: nothing to inherit
		} else if (delta > 0.5) {
			// Clamped again AFTER the scale: time_scale has no upper bound, so
			// one frame could otherwise run the whole 64-leg movement catch-up
			// with a month-long scaled delta (128 movement signals in one
			// frame at 1e9).
			delta = 0.5;
		}
	}
	// Movement first: shots and the preview this frame use the new pose.
	// A movement signal handler may free this spawner: stop touching it.
	if (delta_ok && movement_active()) {
		if (!advance_movement(delta)) {
			return;
		}
	}
	// Spin runs independently of shooting: a silent rotating emitter is valid.
	// Advanced BEFORE the preview check so the gizmo shows this frame's pose
	// (it used to lag one frame behind the shots).
	if (delta_ok && spin.enabled) {
		advance_spin(delta);
	}
	// Live-refresh loop for the preview: any tracked source move/add/remove
	// rebuilds at once; rigid generator moves and spin only re-pose.
	// Crash-safe: preview_sources_dirty() never dereferences a stale node.
	if (preview_active() && preview_sources_dirty()) {
		rebuild_preview();
	}
	// Ring preview: targets move every frame; one redraw only on change.
	if (graze_preview_active()) {
		refresh_graze_preview();
	}
	if (!delta_ok) {
		return;
	}
	// The derived spawner's per-frame work (bullets: interval retargeting).
	if (!process_owned(delta)) {
		return; // a handler freed this spawner
	}
	// Telegraph countdown: warn first, fire after. Transforms re-collect at
	// fire time, so markers that move during the warning still aim right.
	// Telegraph and burst are mutually exclusive states: a stale burst
	// countdown can never run while a telegraph is pending (begin_burst
	// always clears the telegraph), so only one branch fires per tick.
	// Telegraph countdown: frozen while paused (burst/burst-telegraph chains
	// must not fire into a pause). Resume continues the warning.
	if (cadence.telegraph_pending && cadence.telegraph_from_auto && !cadence.shooting_enabled) {
		// Auto-fire switched off during the warning: the shot is cancelled
		// (a burst's first-shot warning ends its chain with a report).
		cadence.telegraph_pending = false;
		cadence.telegraph_time_left = 0.0;
		if (cadence.burst_shots_left > 0) {
			cancel_burst_chain();
		}
	}
	if (cadence.telegraph_pending && !cadence.shooting_paused) {
		cadence.telegraph_time_left -= delta;
		if (cadence.telegraph_time_left <= 0.0) {
			cadence.telegraph_pending = false;
			auto_fire_in_progress = cadence.telegraph_from_auto;
			set_shot_overshoot(-cadence.telegraph_time_left);
			fire_burst_volley();
			clear_shot_timing();
			auto_fire_in_progress = false;
		}
		// Telegraph never sleeps the loop: the countdown owns it.
		if (!is_loop_active()) {
			set_loop_active(true);
		}
		return;
	}
	// Burst chain countdown: frozen while paused like the telegraph above.
	// The keep-alive below still runs via the sleep path (burst_shots_left).
	if (cadence.burst_shots_left > 0 && cadence.burst_from_auto && !cadence.shooting_enabled) {
		cancel_burst_chain(); // auto-fire switched off mid-chain
	}
	if (cadence.burst_shots_left > 0 && !cadence.shooting_paused) {
		cadence.burst_time_left -= delta;
		// Overshoot carries into the next wait (like the main timer below),
		// so sub-frame intervals keep their average rate; bounded catch-up.
		int pulls = 0;
		while (cadence.burst_shots_left > 0 && !cadence.shooting_paused && cadence.burst_time_left <= 0.0) {
			if (++pulls > cadence.max_shots_per_frame) {
				cadence.burst_time_left = next_burst_interval_sec(); // anti-spiral resync
				break;
			}
			const double overshoot = cadence.burst_time_left;
			const int left_before = cadence.burst_shots_left;
			const uint32_t serial = cadence.burst_serial;
			// Auto chains report a misconfiguration once (like plain auto
			// shots); manual chains report every attempt.
			auto_fire_in_progress = cadence.burst_from_auto;
			set_shot_overshoot(-overshoot);
			fire_burst_volley();
			clear_shot_timing();
			auto_fire_in_progress = false;
			if (serial != cadence.burst_serial || shot_owner_dying()) {
				break; // a handler ended or replaced the chain (a new one keeps its own clock)
			}
			if (cadence.burst_shots_left <= 0) {
				break;
			}
			if (cadence.burst_shots_left == left_before) {
				break; // failed shot: retried a full interval out (no catch-up)
			}
			cadence.burst_time_left += overshoot; // fire_burst_volley set the next wait
		}
		if (!is_loop_active()) {
			set_loop_active(true);
		}
		return;
	}
	// Pattern-list sequencer: frozen while paused like burst/telegraph.
	// Runs even with auto-shooting off (manual boss-phase driver).
	if (cadence.pattern_list_active && !cadence.shooting_paused) {
		cadence.pattern_list_time_left -= delta;
		// Same overshoot carry as the burst chain; interval 0 stays one
		// entry per frame.
		int pulls = 0;
		while (cadence.pattern_list_active && !cadence.shooting_paused && cadence.pattern_list_time_left <= 0.0) {
			if (++pulls > cadence.max_shots_per_frame) {
				cadence.pattern_list_time_left = cadence.pattern_list_interval_sec; // anti-spiral resync
				break;
			}
			const double overshoot = cadence.pattern_list_time_left;
			const uint32_t serial = cadence.pattern_list_serial;
			set_shot_overshoot(-overshoot);
			fire_pattern_list_entry();
			clear_shot_timing();
			if (!cadence.pattern_list_active || serial != cadence.pattern_list_serial) {
				break; // finished, stopped, or replaced (the new list keeps its own clock)
			}
			if (!(cadence.pattern_list_interval_sec > 0.0)) {
				cadence.pattern_list_time_left = 0.0;
				break;
			}
			cadence.pattern_list_time_left = cadence.pattern_list_interval_sec + overshoot;
		}
		if (!is_loop_active()) {
			set_loop_active(true);
		}
		return;
	}
	if (!auto_shooting_active()) {
		// Sleep when there is nothing to do, but stay awake while spinning,
		// retargeting, bursting, telegraphing, sequencing, or while the
		// runtime preview loop must keep refreshing.
		set_loop_active(needs_process_besides_shooting());
		return;
	}
	// Main shooting timer: accumulator with catch-up. Overshoot carries into
	// the next wait (shoot_time_left += interval) so the average rate stays
	// exact at any interval, and sub-frame intervals repay every due volley
	// in the same tick instead of quantizing to whole frames. Same
	// anti-spiral contract as the bullet animation timer: a bounded number
	// of pulls per tick, then resync (drop the remaining hitch backlog)
	// instead of looping forever.
	if (has_burning_shot()) {
		return;
	}
	const bool was_held = cadence.held && cadence.shoot_time_left <= 0.0;
	if (!was_held) {
		cadence.shoot_time_left -= delta;
	}
	cadence.held = cadence.shoot_time_left <= 0.0 && held_by_turret();
	if (cadence.held) {
		cadence.shoot_time_left = 0.0; // loaded: it fires as soon as it may, with nothing to repay
		return;
	}
	int pulls = 0;
	while (auto_shooting_active() && cadence.shoot_time_left <= 0.0) {
		cadence.shoot_initial_wait = false;
		if (++pulls > cadence.max_shots_per_frame) {
			// Anti-spiral: resync the timer instead of repaying a huge hitch
			// backlog in one tick (which would melt signal handlers/physics).
			cadence.shoot_time_left = next_shoot_interval_sec();
			break;
		}
		// Trigger pull: burst mode fans out from here, plain mode fires once.
		// Telegraph inserts the warning first (fire happens on countdown).
		// Burst/telegraph arming owns the rest of the tick: their chains run
		// on their own timers, so the catch-up loop stops here.
		// A handler inside the pull that reset the wave or armed a budget
		// owns the cadence: its restarted delay is never rearmed over.
		const uint32_t cadence_before = cadence.serial;
		if (cadence.burst_enabled && cadence.burst_count > 1 && !fires_burning_shots()) {
			set_shot_overshoot(-cadence.shoot_time_left); // the chain's first shot
			begin_burst_chain(true);
			clear_shot_timing();
			if (cadence_before == cadence.serial && !shot_owner_dying()) {
				cadence.shoot_time_left += next_shoot_interval_sec();
			}
			break;
		}
		if (telegraph_wanted() && !cadence.telegraph_pending) {
			begin_telegraph(true);
			if (cadence_before == cadence.serial && !shot_owner_dying()) {
				cadence.shoot_time_left += next_shoot_interval_sec();
			}
			break;
		}
		// Plain pull. Errors, if any, are per-attempt (interval-gated, no
		// spam storm). A skipped/failed/dropped shot stops the catch-up: the
		// throttle-on-pull rearm below spaces the retry a full interval out,
		// so a persistently failing shot (busy factory, over budget) can
		// never hot-loop.
		auto_fire_in_progress = true;
		set_shot_overshoot(-cadence.shoot_time_left);
		const bool fired = shoot_once();
		clear_shot_timing();
		auto_fire_in_progress = false;
		if (cadence_before != cadence.serial || shot_owner_dying()) {
			break;
		}
		// Throttle-on-pull: the interval rearms even when the pull skipped,
		// failed, or dropped its volley. Throttle-on-success instead would
		// hot-loop a persistently failing shot (busy factory, over budget)
		// every frame until it succeeds.
		cadence.shoot_time_left += next_shoot_interval_sec();
		if (!fired) {
			break;
		}
	}
}

void PatternSpawner2D::begin_burst() {
	if (held_by_turret()) {
		emit_on2d(this, "volley_skipped", StringName("no_target"));
		return;
	}
	begin_burst_chain(false);
}

void PatternSpawner2D::begin_burst_chain(bool auto_started) {
	// A chain still running ends first, with its burst_finished report. A
	// handler of that report that started its own chain wins.
	if (cadence.burst_shots_left > 0 || cadence.burst_chain_closing) {
		cancel_burst_chain();
		if (cadence.burst_shots_left > 0) {
			return;
		}
	}
	// A fresh trigger always owns the phrasing: stale telegraphs from an
	// interrupted trigger never fire into the new burst. Plain-burst mode
	// with count 1 collapses to a single immediate shot (no chain to drain).
	++cadence.burst_serial;
	cadence.telegraph_pending = false;
	cadence.telegraph_time_left = 0.0;
	cadence.burst_telegraph_done = false;
	cadence.burst_consecutive_failures = 0;
	cadence.burst_shots_fired = 0;
	cadence.burst_from_auto = auto_started;
	if (!cadence.burst_enabled || cadence.burst_count <= 1) {
		cadence.burst_shots_left = 0;
		// One shot, warned first like an auto pull (the expiry fires it
		// through fire_burst_volley; outside the bounds the warning refuses).
		if (telegraph_wanted()) {
			begin_telegraph(auto_started);
			return;
		}
		fire_burst_volley();
		return;
	}
	int length = cadence.burst_count;
	if (auto_started) {
		// Auto chains never fire past max_volleys or a fire_n_volleys budget.
		const int remaining = volleys_remaining();
		if (remaining >= 0) {
			length = MIN(length, remaining);
		}
		if (length <= 0) {
			return;
		}
	}
	cadence.burst_shots_left = length;
	cadence.burst_time_left = 0.0;
	set_loop_active(true);
}

void PatternSpawner2D::begin_telegraph(bool auto_started) {
	// No warning for a shot that cannot happen (the muzzle is outside the
	// despawn bounds): report the skip, the pull rearms the interval.
	if (muzzle_outside_despawn_bounds(get_bullet_factory())) {
		emit_on2d(this, "volley_skipped", StringName("outside_despawn_bounds"));
		return;
	}
	// Snapshot the aim for the warning signal; the actual fire re-collects,
	// so this is advisory (preview/telegraph visuals), never stale logic.
	// The collect runs the aimed target's get_velocity (user code): a script
	// there that reset the wave, ended the burst or turned telegraphs off
	// owns the cadence, and the warning it interrupted never starts.
	const uint32_t cadence_before = cadence.serial;
	const uint32_t burst = cadence.burst_serial;
	TypedArray<Transform2D> aim = collect_spawn_transforms_impl(true);
	if (shot_owner_dying()) {
		return; // the aimed target's get_velocity freed this spawner
	}
	if (cadence_before != cadence.serial || burst != cadence.burst_serial || !telegraph_wanted()) {
		return;
	}
	if (nobody_to_aim_at()) { // no telegraph for a shot at nobody
		warn_nobody_to_aim_at();
		emit_on2d(this, "volley_skipped", StringName("no_aimed_target"));
		return;
	}
	cadence.telegraph_pending = true;
	cadence.telegraph_from_auto = auto_started;
	cadence.telegraph_time_left = next_telegraph_sec();
	emit_on2d(this, "volley_telegraphed", aim);
	// A handler that cancelled the warning (or freed this spawner) silences
	// it; one that started another warning there already played its own.
	if (shot_owner_dying() || !cadence.telegraph_pending || cadence_before != cadence.serial || burst != cadence.burst_serial) {
		return;
	}
	fire_spawner_sound(SPAWNER_SOUND_TELEGRAPH);
	set_loop_active(true);
}

void PatternSpawner2D::cancel_burst_chain() {
	const bool was_running = cadence.burst_shots_left > 0 || cadence.burst_chain_closing;
	cadence.burst_chain_closing = false;
	++cadence.burst_serial;
	cadence.burst_shots_left = 0;
	cadence.burst_shots_fired = 0;
	cadence.burst_consecutive_failures = 0;
	cadence.burst_time_left = 0.0;
	cadence.burst_telegraph_done = false;
	cadence.burst_mirror_next = false;
	if (was_running) {
		emit_on2d(this, "burst_finished");
	}
}

void PatternSpawner2D::fire_burst_volley() {
	if (cadence.burst_enabled && cadence.burst_shots_left > 0) {
		const uint32_t serial = cadence.burst_serial;
		bool fired = false;
		bool mirrored = false;
		if (telegraph_wanted() && !cadence.telegraph_pending && !cadence.burst_telegraph_done && cadence.burst_shots_fired == 0) {
			// First burst shot warns once; done-flag stops the expiry from
			// re-firing the warning in a loop instead of firing the shot.
			begin_telegraph(cadence.burst_from_auto);
			if (serial != cadence.burst_serial || shot_owner_dying()) {
				return; // a handler of the warning took the chain over
			}
			if (cadence.telegraph_pending) {
				cadence.burst_telegraph_done = true;
				return;
			}
			// Refused (the muzzle outside the despawn bounds): a failed
			// attempt, retried a burst interval out, warning first again.
		} else if (cadence.burst_from_auto && volleys_remaining() == 0) {
			// The cap or the budget was lowered onto the shots already
			// fired: the auto chain ends without another shot.
			cadence.burst_shots_left = 0;
		} else {
			// Mirror rhythm: the first shot is plain, then shots alternate
			// (plain, mirrored, plain, ...) for any burst_count.
			mirrored = cadence.burst_alternate_mirror && (cadence.burst_shots_fired % 2 == 1);
			cadence.burst_mirror_next = mirrored;
			shot_is_due = true;
			fired = shoot_once();
			shot_is_due = false;
			cadence.burst_mirror_next = false;
			if (serial != cadence.burst_serial || shot_owner_dying()) {
				return; // a shot handler cancelled, restarted or reset the chain: it owns it
			}
		}
		if (fired) {
			++cadence.burst_shots_fired;
			--cadence.burst_shots_left;
			cadence.burst_consecutive_failures = 0;
			// An auto chain never fires past the cap or the budget, also when
			// either changed after the chain started.
			if (cadence.burst_from_auto && (volleys_remaining() == 0 || cadence.last_shot_spent_budget)) {
				cadence.burst_shots_left = 0;
			}
			cadence.burst_chain_closing = cadence.burst_shots_left <= 0;
			emit_on2d(this, "burst_shot_fired", cadence.burst_shots_fired, mirrored);
			if (serial != cadence.burst_serial || shot_owner_dying()) {
				return; // its handler owns the chain now (its cancel reported the old one)
			}
			cadence.burst_chain_closing = false;
		} else if (++cadence.burst_consecutive_failures >= cadence.burst_count) {
			// Persistent failure (bad config, permanent over-budget): end the
			// chain instead of retrying forever. Each attempt already reported
			// through volley_skipped, so nothing fails silently.
			cadence.burst_shots_left = 0;
			cadence.burst_consecutive_failures = 0;
		}
		// On a transient failure the shot is retried next interval (no
		// decrement above), so the mirror rhythm and shot indexes stay stable.
		cadence.burst_time_left = next_burst_interval_sec();
		if (cadence.burst_shots_left <= 0) {
			cadence.burst_telegraph_done = false;
			cadence.burst_consecutive_failures = 0;
			cadence.burst_shots_fired = 0;
			emit_on2d(this, "burst_finished");
		}
		set_loop_active(true);
		return;
	}
	// Plain telegraphed shot (also the manual-begin_burst escape hatch when
	// burst mode is off: a hand-started chain with no burst config must fire
	// exactly once, not loop forever on a stale burst_shots_left).
	cadence.telegraph_pending = false;
	cadence.burst_shots_left = 0;
	cadence.burst_telegraph_done = false;
	cadence.burst_mirror_next = false;
	if (auto_fire_in_progress && volleys_remaining() == 0) {
		// The cap or the budget was reached during the warning (lowered, or a
		// manual shot): the auto shot never fires past it.
		refresh_process_state();
		return;
	}
	shot_is_due = true;
	shoot_once();
	shot_is_due = false;
	refresh_process_state();
}

bool PatternSpawner2D::telegraph_wanted() const {
	return cadence.telegraph_wanted();
}

double PatternSpawner2D::next_shoot_interval_sec() const {
	return cadence.next_shoot_interval();
}

int PatternSpawner2D::spawn_pattern_list(const Array &entries, bool simultaneous, double interval_sec) {
	if (entries.is_empty()) {
		UtilityFunctions::push_error((String(get_class()) + "::spawn_pattern_list: entries is empty, nothing queued."));
		return 0;
	}
	if (!Math::is_finite(interval_sec) || interval_sec < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + "::spawn_pattern_list: interval_sec must be finite and >= 0; using 0 (one entry per frame)."));
		interval_sec = 0.0;
	}
	if (!is_inside_tree()) {
		UtilityFunctions::push_error((String(get_class()) + "::spawn_pattern_list: spawner is outside the scene tree."));
		return 0;
	}
	// A simultaneous list fires now: inside a shot (any spawner's) every
	// entry would be refused by the shot nesting rule. Refused once, up
	// front, before it replaces the running list.
	if (simultaneous && (shoot_once_reentrant_guard || g_shoot_once_nesting_depth > 0)) {
		UtilityFunctions::push_error(String(get_class()) + "::spawn_pattern_list: a simultaneous list fires now, which a spawner signal handler can't do (" + nested_shot_signal_names() + "). Use call_deferred(\"spawn_pattern_list\", entries, true), or a sequential list (simultaneous false) that starts on the next frame.");
		return 0;
	}
	// A new list replaces the running one (which never reports finished).
	++cadence.pattern_list_serial;
	if (simultaneous) {
		// One tick, N shots: each entry overrides the spawner temporarily,
		// fires through the guarded shoot_once() path (homing/orbit/signals
		// consistent), then everything it changed is restored. A bad entry
		// skips with an error, never aborts. It walks its own copy: a list a
		// handler starts meanwhile runs on its own.
		cadence.pattern_list_active = false;
		cadence.pattern_list_cursor = 0;
		cadence.pattern_list_time_left = 0.0;
		if (!drop_pattern_list_entries(Array())) {
			return 0; // the old entries' last Ref freed this spawner
		}
		const Array list = entries.duplicate();
		const uint32_t stop_serial = cadence.pattern_list_stop_serial;
		const uint64_t self_id = get_instance_id();
		int fired = 0;
		for (int i = 0; i < list.size(); ++i) {
			if (fire_pattern_list_override(list[i])) {
				++fired;
			}
			if (user_code_freed2d(this, self_id)) {
				return fired; // gone (queued) inside the shot or its restore
			}
			if (cadence.pattern_list_stop_serial != stop_serial) {
				return fired; // a handler stopped the list: nothing more, never finished
			}
		}
		emit_on2d(this, "pattern_list_finished");
		return fired;
	}
	if (!drop_pattern_list_entries(entries.duplicate())) {
		return 0; // the old entries' last Ref freed this spawner
	}
	cadence.pattern_list_interval_sec = interval_sec;
	cadence.pattern_list_cursor = 0;
	cadence.pattern_list_time_left = 0.0;
	cadence.pattern_list_active = true;
	set_loop_active(true);
	return cadence.pattern_list_entries.size();
}

void PatternSpawner2D::stop_pattern_list() {
	++cadence.pattern_list_serial;
	++cadence.pattern_list_stop_serial;
	cadence.pattern_list_active = false;
	cadence.pattern_list_cursor = 0;
	cadence.pattern_list_time_left = 0.0;
	if (!drop_pattern_list_entries(Array())) {
		return; // the entries' last Ref freed this spawner
	}
	refresh_process_state();
}

// Stores `entries` as the list and drops the old one as user code (an entry's
// last Ref may run a script that frees this spawner). False when it did.
bool PatternSpawner2D::drop_pattern_list_entries(const Array &entries) {
	const uint64_t self_id = get_instance_id();
	Array old = cadence.pattern_list_entries;
	cadence.pattern_list_entries = entries;
	run_user_code2d([&]() { old.clear(); });
	return !user_code_freed2d(this, self_id);
}

bool PatternSpawner2D::is_pattern_list_active() const {
	return cadence.pattern_list_active;
}

bool PatternSpawner2D::apply_pattern_list_entry(const Variant &entry, const String &p_caller) {
	const String caller = p_caller.is_empty() ? String(get_class()) + "::spawn_pattern_list" : p_caller;
	if (entry.get_type() != Variant::DICTIONARY) {
		UtilityFunctions::push_error(String(caller) + ": every entry must be a Dictionary, skipping one.");
		return false;
	}
	const Dictionary dict = entry;
	// Unknown keys fail loud (a typo like "patern_source" used to be ignored
	// silently: the entry fired with the WRONG pattern and no hint why). The
	// valid keys still apply; the closest known key is suggested.
	// The last key swaps what the spawner fires (spawn_data for bullets).
	const String payload = String(payload_key());
	const String known_keys[] = { String("preset"), String("pattern_source"), String("helper_bullets_amount"), payload };
	const Array keys = dict.keys();
	for (int k = 0; k < keys.size(); ++k) {
		const String key = keys[k];
		bool known = false;
		String best;
		double best_score = 0.0;
		for (const String &candidate : known_keys) {
			if (candidate.is_empty()) {
				continue;
			}
			if (key == candidate) {
				known = true;
				break;
			}
			const double score = key.similarity(candidate);
			if (score > best_score) {
				best_score = score;
				best = candidate;
			}
		}
		if (!known) {
			// Renamed keys get a precise hint; anything else a close match.
			String hint;
			if (key == "transforms_source") {
				hint = " (renamed to 'pattern_source')";
			} else if (best_score >= 0.5) {
				hint = String(" (did you mean '") + best + "'?)";
			}
			UtilityFunctions::push_error(String(caller) + ": unknown entry key '" + key + "'" + hint + "; valid keys: preset, pattern_source, helper_bullets_amount" + (payload.is_empty() ? String() : ", " + payload) + ". Ignoring it.");
		}
	}
	if (dict.has("preset")) {
		Variant v = dict["preset"];
		if (v.get_type() == Variant::INT) {
			// The whole 64-bit int: out of int range is out of preset range
			// (apply_pattern_preset reports it), never wrapped into it.
			const int64_t preset = v;
			apply_pattern_preset(preset >= (int64_t)INT32_MIN && preset <= (int64_t)INT32_MAX ? (int)preset : INT32_MAX);
		} else {
			UtilityFunctions::push_error(String(caller) + ": entry 'preset' must be an int, skipping preset.");
		}
	}
	const StringName source_key = "pattern_source";
	if (dict.has(source_key)) {
		Variant v = dict[source_key];
		if (v.get_type() == Variant::INT) {
			const int64_t src = v; // the whole 64-bit int: never wrapped into range
			if (src < (int64_t)PATTERN_FROM_CHILDREN || src >= (int64_t)PATTERN_FROM_LAST) {
				UtilityFunctions::push_error(String(caller) + ": entry 'pattern_source' out of range, keeping current.");
			} else {
				set_pattern_source((PatternSource)src);
			}
		} else {
			UtilityFunctions::push_error(String(caller) + ": entry 'pattern_source' must be an int, keeping current.");
		}
	}
	if (dict.has("helper_bullets_amount")) {
		Variant v = dict["helper_bullets_amount"];
		if (v.get_type() == Variant::INT) {
			set_helper_bullets_amount((int64_t)v); // the knob refuses what an int cannot hold
		} else {
			UtilityFunctions::push_error(String(caller) + ": entry 'helper_bullets_amount' must be an int, keeping current.");
		}
	}
	if (!payload.is_empty() && dict.has(payload)) {
		if (!apply_payload_override(dict[payload])) {
			UtilityFunctions::push_error(String(caller) + ": entry '" + payload + "' must be a " + payload_class_name() + ", keeping current.");
		}
	}
	return true;
}

void PatternSpawner2D::fire_pattern_list_entry() {
	if (!cadence.pattern_list_active || cadence.pattern_list_cursor < 0 || cadence.pattern_list_cursor >= cadence.pattern_list_entries.size()) {
		stop_pattern_list();
		return;
	}
	// Every entry is a temporary override (same rule as simultaneous mode).
	const Variant entry = cadence.pattern_list_entries[cadence.pattern_list_cursor];
	++cadence.pattern_list_cursor;
	const uint32_t serial = cadence.pattern_list_serial;
	const uint64_t self_id = get_instance_id();
	fire_pattern_list_override(entry);
	if (user_code_freed2d(this, self_id)) {
		return; // gone (queued) inside the shot or its restore: no more of the list
	}
	if (serial != cadence.pattern_list_serial) {
		return; // a handler stopped this list or started another one
	}
	if (cadence.pattern_list_cursor >= cadence.pattern_list_entries.size()) {
		stop_pattern_list();
		emit_on2d(this, "pattern_list_finished");
	}
}

bool PatternSpawner2D::shoot_once_with(const Dictionary &overrides) {
	return fire_pattern_list_override(overrides, (String(get_class()) + "::shoot_once_with"));
}

bool PatternSpawner2D::fire_pattern_list_override(const Variant &entry, const String &caller) {
	// Apply, fire, restore inside one pattern batch: the preview rebuilds
	// once at the end, and the restored knobs bump the pattern version so the
	// next normal shot rebakes from the spawner's own configuration.
	// Only what the entry changed goes back: a shot handler's own edits to
	// other knobs stick.
	const uint64_t self_id = get_instance_id();
	begin_pattern_batch();
	PatternStateSnapshot2D saved;
	snapshot_pattern_state(saved);
	PatternStateSnapshot2D applied;
	// The snapshots hold Refs to the data the shot replaced (a handler may
	// have swapped it): their last Ref may run a script that frees this
	// spawner, so they drop as user code, on every way out.
	auto drop_snapshots = [&]() -> bool {
		run_user_code2d([&]() {
			saved.others.clear();
			applied.others.clear();
		});
		return !user_code_freed2d(this, self_id);
	};
	// The spin angle is state a preset entry resets: it comes back too.
	const double saved_angle = spin.angle_deg;
	const double saved_spin_phase = spin.phase;
	bool fired = false;
	if (apply_pattern_list_entry(entry, caller)) {
		const double applied_angle = spin.angle_deg;
		const double applied_spin_phase = spin.phase;
		snapshot_pattern_state(applied);
		shot_is_due = caller.is_empty(); // an entry of a running list, not shoot_once_with
		fired = shoot_once();
		shot_is_due = false;
		if (!restore_pattern_state(saved, applied)) {
			drop_snapshots();
			return fired; // the restore's dropped Resource freed this spawner
		}
		// Only what the entry changed goes back (a handler's own edit sticks).
		if (applied_angle != saved_angle && spin.angle_deg == applied_angle) {
			spin.angle_deg = saved_angle;
		}
		if (applied_spin_phase != saved_spin_phase && spin.phase == applied_spin_phase) {
			spin.phase = saved_spin_phase;
		}
	}
	end_pattern_batch();
	drop_snapshots();
	return fired;
}

} // namespace BlastBullets2D
