// Lasers on the factory side: spawning (script and native span), the tracked
// list and the pool (keyed by beam count), the per-sweep laser tick (after
// the volleys and their timers, before the splits), redraws for the
// interpolation pass, clears and the teardown. LaserVolley2D does the beam
// work itself (laser/laser_volley2d*.cpp).

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/color_math2d.hpp"
#include "core/live_object2d.hpp"
#include "core/owned_node2d.hpp"
#include "core/spawn_report2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"
#include "laser/laser_volley2d.hpp"
#include "patterns/pattern_inputs2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::add_laser_container() {
	Node *container = memnew(Node);
	laser_container.set(container);
	container->set_name("LaserVolleysContainer");
	run_user_code2d([&]() { add_child(container); });
}

double BulletFactory2D::laser_time_factor(const LaserVolley2D &laser) const {
	double factor = time_scale * laser.own_time_scale;
	if (laser.owner_spawner_id != 0) {
		const PatternSpawner2D *spawner = Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(laser.owner_spawner_id)));
		if (spawner != nullptr) {
			factor *= spawner->get_fired_time_factor();
		}
	}
	if (!mask_time_scales.empty() && laser.data.is_valid()) {
		factor *= mask_time_factor(laser.hit_mask());
	}
	return Math::is_finite(factor) && factor > 0.0 ? factor : 0.0;
}

LaserVolley2D *BulletFactory2D::spawn_laser(const Ref<LaserData2D> &data, const TypedArray<Transform2D> &transforms, Node2D *anchor, const char *caller) {
	std::vector<Transform2D> slots;
	slots.reserve((size_t)transforms.size());
	for (int i = 0; i < transforms.size(); ++i) {
		const Variant entry = transforms[i];
		if (entry.get_type() != Variant::TRANSFORM2D) {
			UtilityFunctions::push_error(String(caller) + ": every transform must be finite and invertible, nothing fired.");
			return nullptr;
		}
		slots.push_back((Transform2D)entry);
	}
	const uint64_t anchor_id = anchor != nullptr ? anchor->get_instance_id() : 0;
	const bool in_tree = anchor != nullptr && anchor->is_inside_tree();
	Transform2D frame = in_tree ? anchor->get_global_transform() : Transform2D();
	Vector2 offset;
	// A spawner anchor is read the way every tick reads it (its shot frame:
	// spin included, plus its spawn offset): read another way here, the beams
	// jumped by the spin and the offset on their first tick.
	if (const PatternSpawner2D *sp = in_tree ? Object::cast_to<PatternSpawner2D>(anchor) : nullptr) {
		frame = sp->get_shot_frame();
		offset = sp->resolve_spawn_offset_global();
	}
	// An anchor outside the tree: the beams fire from their global poses and
	// ride it once it enters (no jump by its transform).
	return spawn_laser_span(data, slots.data(), (int)slots.size(), 0, anchor_id, frame, caller, offset, anchor != nullptr && !in_tree);
}

LaserVolley2D *BulletFactory2D::spawn_laser_span(const Ref<LaserData2D> &data, const Transform2D *transforms, int count, uint64_t owner_id, uint64_t anchor_id, const Transform2D &anchor_frame, const char *caller, const Vector2 &anchor_offset, bool anchor_frame_pending, const Vector2 &inherited_velocity, const LaserTuning2D &tuning, int64_t mask_override) {
	if (is_factory_busy) {
		SpawnReport2D::error(String(caller) + ": BulletFactory2D is currently busy. Ignoring the request.");
		return nullptr;
	}
	follow_world_physics_space(); // a new World2D since the last sweep: query the live space
	if (!is_ready) {
		// The native start may run user code (tree signals): never captured.
		String *held_capture = SpawnReport2D::capture;
		SpawnReport2D::release_capture();
		ensure_factory_initialized();
		SpawnReport2D::capture = held_capture;
	}
	if (!is_ready || is_tearing_down || !is_inside_tree()) {
		if (!is_ready && refused_in_editor(caller)) {
			return nullptr;
		}
		SpawnReport2D::error(String(caller) + ": BulletFactory2D is not in the scene tree (or is being freed). Ignoring the request.");
		return nullptr;
	}
	if (data.is_null()) {
		SpawnReport2D::error(String(caller) + ": data is null, nothing fired.");
		return nullptr;
	}
	if (count <= 0 || transforms == nullptr) {
		SpawnReport2D::error(String(caller) + ": no transforms, nothing fired.");
		return nullptr;
	}
	if (count > pattern_max_bullets()) {
		SpawnReport2D::error(String(caller) + ": " + String::num_int64(count) + " beams is more than BulletPatterns2D.max_bullets_per_pattern (" + String::num_int64(pattern_max_bullets()) + "), nothing fired.");
		return nullptr;
	}
	for (int i = 0; i < count; ++i) {
		if (!transform_is_sane2d(transforms[i]) || !BulletVolley2D::is_transform_invertible_safe(transforms[i])) {
			SpawnReport2D::error(String(caller) + ": every transform must be finite and invertible, nothing fired.");
			return nullptr;
		}
	}
	if (!anchor_frame.is_finite() || (anchor_id != 0 && !BulletVolley2D::is_transform_invertible_safe(anchor_frame))) {
		SpawnReport2D::error(String(caller) + ": the anchor's transform must be finite and invertible, nothing fired.");
		return nullptr;
	}
	// Validated: anything later is not a refusal of this request.
	SpawnReport2D::release_capture();
	heal_owned_children();
	if (laser_container.get() == nullptr) {
		add_laser_container();
	}
	LaserVolley2D *laser = nullptr;
	auto bucket = laser_pool.find(count);
	if (bucket != laser_pool.end()) {
		// A laser a script queued for deletion while it waited is never
		// handed out (its deletion would end the new life): dropped here,
		// its PREDELETE forgets the rest.
		std::vector<LaserVolley2D *> &list = bucket->second;
		while (!list.empty() && laser == nullptr) {
			LaserVolley2D *candidate = list.back();
			list.pop_back();
			if (candidate != nullptr && !candidate->is_queued_for_deletion()) {
				laser = candidate;
			}
		}
	}
	if (laser == nullptr) {
		laser = memnew(LaserVolley2D);
		laser->pool_key = count;
		laser->set_name("LaserVolley2D");
		run_user_code2d([&]() { laser_container.get()->add_child(laser); });
		all_lasers.push_back(laser);
	}
	// begin_life shows the laser: its visibility_changed handler may free
	// this factory (a release-build free is refused on the laser itself by
	// its emit guard). Never hand out a laser of a life that died there.
	const uint64_t laser_id = (uint64_t)laser->get_instance_id();
	const LifeWatch watch = watch_life();
	laser->gun_mask = mask_override;
	laser->begin_life(this, data, transforms, count, owner_id, anchor_id, anchor_frame, anchor_offset.is_finite() ? anchor_offset : Vector2(), anchor_frame_pending, inherited_velocity.is_finite() ? inherited_velocity : Vector2(), tuning);
	if (watch.died() || ObjectDB::get_instance(ObjectID(laser_id)) != (Object *)laser || laser->is_queued_for_deletion()) {
		return nullptr;
	}
	return laser;
}

namespace {

// One end of a strike: a point, or a node (r_node) and where it is now.
bool read_strike_end(const Variant &value, const char *name, Vector2 &r_at, Node2D *&r_node) {
	r_node = nullptr;
	if (value.get_type() == Variant::VECTOR2) {
		r_at = value;
	} else {
		r_node = live_object2d<Node2D>(value);
		if (r_node == nullptr || !r_node->is_inside_tree()) {
			UtilityFunctions::push_error(String("strike_lightning: ") + name + " must be a Vector2 or a Node2D in the scene tree, nothing fired.");
			return false;
		}
		r_at = r_node->get_global_position();
	}
	if (!r_at.is_finite()) {
		UtilityFunctions::push_error(String("strike_lightning: ") + name + " must be at a finite position, nothing fired.");
		return false;
	}
	return true;
}

} // namespace

Ref<LaserData2D> BulletFactory2D::get_default_strike() {
	if (default_strike.is_null()) {
		default_strike.instantiate();
		default_strike->set_collision_mask(0);
		default_strike->set_width(8.0);
		default_strike->set_charge_sec(0.0);
		default_strike->set_grow_sec(0.0);
		default_strike->set_active_sec(0.15);
		default_strike->set_fade_sec(0.2);
		default_strike->set_lightning(LaserLightning2D::create());
	}
	return default_strike;
}

LaserVolley2D *BulletFactory2D::strike_lightning(const Variant &from, const Variant &to, const Ref<LaserData2D> &data, const Color &color, double width_scale) {
	Vector2 start;
	Vector2 end;
	Node2D *start_node = nullptr;
	Node2D *end_node = nullptr;
	if (!read_strike_end(from, "from", start, start_node) || !read_strike_end(to, "to", end, end_node)) {
		return nullptr;
	}
	if (data.is_valid() && data->get_type() != LaserData2D::LASER_BEAM) {
		UtilityFunctions::push_error("strike_lightning: data must be a Beam (LaserData2D.type), nothing fired.");
		return nullptr;
	}
	if (!color_is_finite2d(color)) {
		UtilityFunctions::push_error("strike_lightning: color must be finite, nothing fired.");
		return nullptr;
	}
	if (!Math::is_finite(width_scale) || width_scale < 0.0) {
		UtilityFunctions::push_error("strike_lightning: width_scale must be finite and >= 0, nothing fired.");
		return nullptr;
	}
	const uint64_t end_id = end_node != nullptr ? (uint64_t)end_node->get_instance_id() : 0;
	TypedArray<Transform2D> slot;
	slot.push_back(Transform2D((end - start).angle(), start));
	LaserVolley2D *laser = spawn_laser(data.is_valid() ? data : get_default_strike(), slot, start_node, "strike_lightning");
	if (laser != nullptr) {
		laser->strike_at(end, end_id);
		laser->set_width_scale(width_scale);
		laser->set_lightning_color(color);
	}
	return laser;
}

namespace {

bool laser_pool_args_valid(const char *fn, int beam_count, int amount) {
	if (beam_count <= 0 || beam_count > pattern_max_bullets()) {
		UtilityFunctions::push_error(String(fn) + ": beam_count must be between 1 and BulletPatterns2D.max_bullets_per_pattern (" + String::num_int64(pattern_max_bullets()) + "), nothing was created.");
		return false;
	}
	if (amount <= 0) {
		UtilityFunctions::push_error(String(fn) + ": amount must be > 0, nothing was created.");
		return false;
	}
	if (amount > pattern_max_bullets()) {
		UtilityFunctions::push_error(String(fn) + ": amount must be <= BulletPatterns2D.max_bullets_per_pattern (" + String::num_int64(pattern_max_bullets()) + "), nothing was created.");
		return false;
	}
	return true;
}

bool laser_free_args_valid(const char *fn, int beam_count) {
	if (beam_count == 0 || beam_count < -1) {
		UtilityFunctions::push_error(String(fn) + ": beam_count must be -1 (every bucket) or > 0, nothing was freed.");
		return false;
	}
	return true;
}

} // namespace

int BulletFactory2D::populate_lasers_pool(int beam_count, int amount) {
	if (is_factory_busy) {
		UtilityFunctions::push_error("populate_lasers_pool: BulletFactory2D is currently busy. Ignoring the request.");
		return 0;
	}
	if (!is_ready) {
		ensure_factory_initialized();
	}
	if (!is_ready || is_tearing_down || !is_inside_tree()) {
		if (!is_ready && refused_in_editor("populate_lasers_pool")) {
			return 0;
		}
		UtilityFunctions::push_error("populate_lasers_pool: BulletFactory2D is not in the scene tree (or is being freed). Ignoring the request.");
		return 0;
	}
	if (reject_when_iterating("populate_lasers_pool") || !laser_pool_args_valid("populate_lasers_pool", beam_count, amount)) {
		return 0;
	}
	// add_child runs SceneTree.node_added / child_entered_tree handlers (user
	// code): the guard refuses structural calls from them (like
	// populate_bullets_pool), and nothing is held across it (the bucket is
	// looked up again, the new laser and this factory re-checked).
	FactoryOperationGuard op(this);
	const LifeWatch watch = watch_life();
	int made = 0;
	for (int k = 0; k < amount; ++k) {
		heal_owned_children();
		if (laser_container.get() == nullptr) {
			add_laser_container();
		}
		Node *container = laser_container.get();
		if (container == nullptr) {
			break;
		}
		LaserVolley2D *laser = memnew(LaserVolley2D);
		const uint64_t laser_id = laser->get_instance_id();
		laser->pool_key = beam_count;
		laser->set_name("LaserVolley2D");
		run_user_code2d([&]() { container->add_child(laser); });
		if (watch.died()) {
			return made;
		}
		if (ObjectDB::get_instance(ObjectID(laser_id)) != laser || laser->is_queued_for_deletion()) {
			continue; // a handler freed it
		}
		all_lasers.push_back(laser);
		laser->enter_pool_unfired(this);
		if (watch.died()) {
			return made;
		}
		if (ObjectDB::get_instance(ObjectID(laser_id)) != laser || laser->is_queued_for_deletion()) {
			continue; // its own visibility handler freed it (it forgot itself)
		}
		laser_pool[beam_count].push_back(laser);
		++made;
	}
	return made;
}

void BulletFactory2D::populate_lasers_pool_deferred(int beam_count, int amount) {
	if (is_tearing_down) {
		UtilityFunctions::push_error("populate_lasers_pool_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	if (!laser_pool_args_valid("populate_lasers_pool_deferred", beam_count, amount)) {
		return;
	}
	queue_structural_call([this, beam_count, amount]() { populate_lasers_pool(beam_count, amount); });
}

int BulletFactory2D::free_lasers_pool(int beam_count) {
	if (is_factory_busy) {
		UtilityFunctions::push_error("free_lasers_pool: BulletFactory2D is currently busy. Ignoring the request.");
		return 0;
	}
	if (reject_when_iterating("free_lasers_pool") || !laser_free_args_valid("free_lasers_pool", beam_count)) {
		return 0;
	}
	std::vector<LaserVolley2D *> doomed;
	for (auto &bucket : laser_pool) {
		if (beam_count == -1 || bucket.first == beam_count) {
			doomed.insert(doomed.end(), bucket.second.begin(), bucket.second.end());
			bucket.second.clear();
		}
	}
	// Pooled lasers run no user code: each PREDELETE forgets itself.
	for (LaserVolley2D *laser : doomed) {
		laser->internal_deletion = true;
		memdelete(laser);
	}
	return (int)doomed.size();
}

void BulletFactory2D::free_lasers_pool_deferred(int beam_count) {
	if (is_tearing_down) {
		UtilityFunctions::push_error("free_lasers_pool_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	if (!laser_free_args_valid("free_lasers_pool_deferred", beam_count)) {
		return;
	}
	queue_structural_call([this, beam_count]() { free_lasers_pool(beam_count); });
}

void BulletFactory2D::laser_forget(LaserVolley2D *laser) {
	for (size_t i = 0; i < all_lasers.size(); ++i) {
		if (all_lasers[i] == laser) {
			all_lasers[i] = all_lasers.back();
			all_lasers.pop_back();
			break;
		}
	}
	living_lasers.leave(*laser);
	auto bucket = laser_pool.find(laser->pool_key);
	if (bucket != laser_pool.end()) {
		std::vector<LaserVolley2D *> &list = bucket->second;
		list.erase(std::remove(list.begin(), list.end(), laser), list.end());
	}
	++laser_free_epoch;
}

void BulletFactory2D::laser_finished_now(LaserVolley2D *laser) {
	if (laser == nullptr || laser->pooled) {
		return;
	}
	const uint64_t laser_id = (uint64_t)laser->get_instance_id();
	const LifeWatch watch = watch_life();
	living_lasers.leave(*laser);
	// release_life hides the laser: its visibility_changed handlers may free
	// this factory or queue/free the laser. No `this` or `laser` use after a
	// handler that did (release_life itself re-checks and returns early).
	laser->release_life();
	if (watch.died()) {
		return;
	}
	if (ObjectDB::get_instance(ObjectID(laser_id)) != (Object *)laser || laser->is_queued_for_deletion()) {
		return; // gone at the next idle frame: never pooled
	}
	laser_pool[laser->pool_key].push_back(laser);
}

bool BulletFactory2D::tick_lasers(double delta, const bool &alive) {
	if (living_lasers.in_order().empty()) {
		return true;
	}
	// (pointer, id) pairs: a handler may free any laser, or this factory.
	laser_iteration_scratch.clear();
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser->active && !laser->is_queued_for_deletion()) {
			laser_iteration_scratch.push_back({ laser, (uint64_t)laser->get_instance_id() });
		}
	}
	laser_clock_step = capped_volley_delta(delta, time_scale);
	laser_clock_sec += laser_clock_step;
	const uint64_t snapshot_epoch = laser_free_epoch;
	for (const auto &entry : laser_iteration_scratch) {
		LaserVolley2D *laser = entry.first;
		if (laser_free_epoch != snapshot_epoch && ObjectDB::get_instance(ObjectID(entry.second)) != (Object *)laser) {
			continue;
		}
		if (!laser->active || laser->sweep_tick_stamp == sweep_counter || laser->is_queued_for_deletion()) {
			continue; // finished or queued by a handler, or begun during this sweep
		}
		laser->sweep_tick_stamp = sweep_counter;
		const double time_factor = laser_time_factor(*laser);
		double laser_delta = capped_volley_delta(delta, time_factor);
		if (laser->first_tick_lead != 0.0) {
			if (Engine::get_singleton()->get_physics_frames() == laser->first_tick_due_frame) {
				laser_delta = first_tick_delta(delta, laser->first_tick_lead, laser->first_tick_lead_factor, time_factor); // see first_tick_lead
			}
			laser->first_tick_lead = 0.0;
		}
		laser->tick(laser_delta);
		if (!alive || !flush_laser_effects() || !sweep_may_continue(alive)) {
			return false;
		}
		if (sweep_paused()) {
			break; // a handler paused the factory: the lasers after it hold
		}
	}
	return true;
}

bool BulletFactory2D::flush_laser_effects() {
	if (pending_laser_effects.empty()) {
		return true;
	}
	std::vector<PendingLaserEffect2D> batch;
	batch.swap(pending_laser_effects);
	const LifeWatch watch = watch_life();
	for (const PendingLaserEffect2D &e : batch) {
		if (e.burst.is_valid()) {
			throw_burst(e.burst, e.at, Vector2(1, 1) * (real_t)e.burst_size, Vector2(), e.burst_color, e.z_index, e.y_sort_offset);
			if (watch.died()) {
				return false;
			}
		}
		if (e.layer.is_null()) {
			continue;
		}
		if (fx_play_laser_effect(e.layer, e.at, e.y_sort_offset)) {
			if (watch.died()) {
				return false;
			}
			debug_log_laser_effect(e.event, e.laser_id, e.life_id, e.beam, e.at.get_origin());
		}
		if (watch.died()) {
			return false; // user code (node_added) freed this factory
		}
	}
	return true;
}

bool BulletFactory2D::laser_listed(const LaserVolley2D *laser) {
	// Firing and not queued for deletion (a queued laser is gone, like a
	// queued volley).
	return laser != nullptr && laser->active && !laser->is_queued_for_deletion();
}

void BulletFactory2D::redraw_lasers() {
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser->active) {
			laser->request_redraw();
		}
	}
}

TypedArray<LaserVolley2D> BulletFactory2D::get_lasers_owned_by(const Variant &spawner) const {
	TypedArray<LaserVolley2D> out;
	uint64_t owner_id = 0;
	if (!listing_owner_id(spawner, "get_lasers_owned_by", owner_id)) {
		return out;
	}
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser_listed(laser) && laser->owner_spawner_id == owner_id) {
			out.push_back(laser);
		}
	}
	return out;
}

Array BulletFactory2D::get_active_lasers() const {
	Array out;
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser_listed(laser)) {
			out.push_back(laser);
		}
	}
	return out;
}

int BulletFactory2D::get_active_laser_count() const {
	int n = 0;
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		n += laser_listed(laser) ? 1 : 0;
	}
	return n;
}

int BulletFactory2D::debug_get_laser_pool_amount() const {
	int n = 0;
	for (const auto &bucket : laser_pool) {
		n += (int)bucket.second.size();
	}
	return n;
}

int BulletFactory2D::clear_active_lasers(bool fade, int64_t can_hit_mask) {
	if (!can_hit_mask_valid("clear_active_lasers", can_hit_mask)) {
		return 0;
	}
	int n = 0;
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser_listed(laser) && laser->phase != LaserVolley2D::PHASE_FINISHED && (can_hit_mask == 0 || (laser->data.is_valid() && can_hit(can_hit_mask, laser->hit_mask())))) {
			laser->end_laser(fade);
			++n;
		}
	}
	return n;
}

void BulletFactory2D::collect_lasers_owned_by(uint64_t owner_id, std::vector<LaserVolley2D *> &r_out, bool firing_only) const {
	r_out.clear();
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		// Still firing: a finished/pooled laser is no longer its spawner's,
		// and a fading one no longer hits (firing_only default).
		if (!laser_listed(laser) || laser->owner_spawner_id != owner_id || laser->phase == LaserVolley2D::PHASE_FINISHED) {
			continue;
		}
		if (firing_only && laser->phase >= LaserVolley2D::PHASE_FADING) {
			continue;
		}
		r_out.push_back(laser);
	}
}

void BulletFactory2D::free_all_lasers() {
	// Destroyed, never pooled (reset): detached first, so their PREDELETE
	// never calls back into these lists.
	std::vector<LaserVolley2D *> doomed;
	doomed.swap(all_lasers);
	living_lasers.clear();
	laser_pool.clear();
	++laser_free_epoch;
	// By id: removing one laser fires tree signals (user code) that may free a
	// later one; a freed entry is skipped, never dereferenced.
	std::vector<uint64_t> ids;
	ids.reserve(doomed.size());
	for (LaserVolley2D *laser : doomed) {
		ids.push_back(laser != nullptr ? (uint64_t)laser->get_instance_id() : 0);
	}
	for (size_t k = 0; k < doomed.size(); ++k) {
		LaserVolley2D *laser = doomed[k];
		if (laser == nullptr || ObjectDB::get_instance(ObjectID(ids[k])) != static_cast<Object *>(laser)) {
			continue;
		}
		laser->factory = nullptr;
		laser->internal_deletion = true;
		remove_and_delete2d(laser);
	}
}

void BulletFactory2D::detach_lasers_for_teardown() {
	for (LaserVolley2D *laser : all_lasers) {
		if (laser != nullptr) {
			laser->factory = nullptr;
		}
	}
	all_lasers.clear();
	living_lasers.clear();
	laser_pool.clear();
	++laser_free_epoch;
}

String BulletFactory2D::debug_check_lasers() const {
	for (LaserVolley2D *laser : all_lasers) {
		if (laser == nullptr) {
			return "a tracked laser is null";
		}
		const String err = laser->debug_check_invariants();
		if (!err.is_empty()) {
			return err;
		}
		if (laser->factory != this) {
			return "a tracked laser belongs to another factory";
		}
		if (laser->active != living_lasers.contains(*laser)) {
			return "the list of living lasers is not the lasers in a life";
		}
	}
	for (const auto &bucket : laser_pool) {
		for (LaserVolley2D *laser : bucket.second) {
			if (laser == nullptr || !laser->pooled || laser->active) {
				return "the laser pool holds an active laser";
			}
			if (std::find(all_lasers.begin(), all_lasers.end(), laser) == all_lasers.end()) {
				return "the laser pool holds an untracked laser";
			}
			if (laser->clash_config != nullptr) {
				return "a pooled laser still clashes";
			}
		}
	}
	return String();
}

} // namespace BlastBullets2D
