// Spawning: request validation (spawn data, transforms, factory state), the
// spawn_volley entry points with pool reuse, and pool pre-population for volleys
// and attachments.

#include "bullet_spawner/bullet_spawner2d.hpp"
#include "core/attachment_scene_check2d.hpp"
#include "core/cached_string_names2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/spawn_report2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"
#include "patterns/pattern_inputs2d.hpp"

using namespace godot;

namespace BlastBullets2D {

// Per-transform spawn check (finite + invertible). Shared by the script path
// (unboxed from data.transforms) and the native span path.
static bool validate_one_spawn_transform(const Transform2D &t, int i, const char *caller_name) {
	const Vector2 o = t.get_origin();
	if (!o.is_finite() || !Math::is_finite(t.get_rotation()) || !t.get_scale().is_finite()) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": transforms[" + String::num_int64(i) + "] contains NaN/Inf. Nothing was spawned.");
		return false;
	}
	if (t.get_scale().length_squared() < 0.00000001 || !BulletVolley2D::is_transform_invertible_safe(t)) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": transforms[" + String::num_int64(i) + "] has zero or singular scale. Nothing was spawned.");
		return false;
	}
	return true;
}

bool validate_spawn_transform_span(const Transform2D *transforms, int count, const char *caller_name) {
	if (transforms == nullptr || count <= 0) {
		SpawnReport2D::error(String("Error when trying to spawn bullets in ") + caller_name + ". No spawn_data or no transforms were provided. Ignoring the request");
		return false;
	}
	for (int i = 0; i < count; ++i) {
		if (!validate_one_spawn_transform(transforms[i], i, caller_name)) {
			return false;
		}
	}
	return true;
}

// Everything except the transforms themselves, for a volley of bullet_count.
bool validate_spawn_data_fields(const Ref<BulletVolleyData2D> &spawn_data, int bullet_count, const char *caller_name) {
	if (spawn_data.is_null() || bullet_count <= 0) {
		SpawnReport2D::error(String("Error when trying to spawn bullets in ") + caller_name + ". No spawn_data or no transforms were provided. Ignoring the request");
		return false;
	}
	// One volley is one physics area with a shape per bullet: Godot's
	// broadphase aborts the game past ~35k clustered shapes. The developer-set
	// pattern limit bounds every way of making a volley, not only generators.
	if (bullet_count > pattern_max_bullets()) {
		SpawnReport2D::error(String(caller_name) + ": a volley holds at most " + String::num_int64(pattern_max_bullets()) + " bullets (got " + String::num_int64(bullet_count) + "). Raise blastbullets2d/patterns/max_bullets_per_pattern (BulletPatterns2D.max_bullets_per_pattern) for more. Nothing was spawned.");
		return false;
	}
	// Per-bullet array sizes are the volley's to report (one warning per
	// short array, none when its tile checkbox wraps it): any size is fine here.
	// A non-positive finite lifetime would die on the first tick; fail open with an error instead of a silent vanish.
	// NaN must be rejected explicitly: NaN <= 0.0 is false, so it would slip through and never expire.
	if (!spawn_data->is_life_time_infinite && (!(spawn_data->max_life_time > 0.0) || !Math::is_finite(spawn_data->max_life_time))) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": max_life_time must be a finite value > 0 when lifetime is not infinite.");
		return false;
	}
	// Second line of defence, for state the setters cannot cover: a caller can
	// write the public members directly from C++, or a resource loaded from
	// disk can carry a bad value. These fields are added to (or offset onto)
	// EVERY bullet's transform, so a single NaN here silently produces a
	// fully-NaN volley that the per-transform check cannot see.
	if (!Math::is_finite(spawn_data->texture_rotation_radians)) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": texture_rotation_radians must be finite (it is added to every bullet rotation). Nothing was spawned.");
		return false;
	}
	if (!spawn_data->texture_size.is_finite()) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": texture_size must be finite. Nothing was spawned.");
		return false;
	}
	if (!spawn_data->collision_shape_offset.is_finite()) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": collision_shape_offset must be finite. Nothing was spawned.");
		return false;
	}
	if (!Math::is_finite(spawn_data->self_modulate.r) || !Math::is_finite(spawn_data->self_modulate.g) ||
			!Math::is_finite(spawn_data->self_modulate.b) || !Math::is_finite(spawn_data->self_modulate.a)) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": self_modulate must be finite. Nothing was spawned.");
		return false;
	}
	return true;
}

// Heads-up, not an error: with no sprite frames, no mesh and no texture size
// the bullets will be invisible. (Sprite art should face Vector2.RIGHT.)
void warn_if_spawn_invisible(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name) {
	if (spawn_data.is_valid() && !spawn_data->draws_something()) {
		WarnOnce2D::warn(spawn_data->get_instance_id(), 13u, 0, 0, String("Warning in ") + caller_name + ": no sprite_frames/mesh/texture_size, bullets will be invisible. Assign SpriteFrames with art facing Vector2.RIGHT, or set texture_size/mesh.");
	}
}

bool validate_spawn_data_transforms(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name) {
	const int bullet_count = spawn_data.is_valid() ? (int)spawn_data->transforms.size() : 0;
	for (int i = 0; i < bullet_count; ++i) {
		if (!validate_one_spawn_transform(spawn_data->transforms[i], i, caller_name)) {
			return false;
		}
	}
	return true;
}

bool validate_spawn_data(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name) {
	if (spawn_data.is_null() || spawn_data->transforms.size() == 0) {
		SpawnReport2D::error(String("Error when trying to spawn bullets in ") + caller_name + ". No spawn_data or no transforms were provided. Ignoring the request");
		return false;
	}
	const int bullet_count = spawn_data->transforms.size();
	if (!validate_spawn_data_fields(spawn_data, bullet_count, caller_name)) {
		return false;
	}
	// NaN/Inf origins or rotations would poison movement, physics and the
	// pool key; zero/near-zero scale would split visual vs collision. Reject
	// the whole spawn instead of emitting broken bullets.
	for (int i = 0; i < bullet_count; ++i) {
		if (!validate_one_spawn_transform(spawn_data->transforms[i], i, caller_name)) {
			return false;
		}
	}
	warn_if_spawn_invisible(spawn_data, caller_name);
	return true;
}

// A @tool script calling a spawn or pool method in the editor: the factory
// never starts there (no physics space, no sweep). One warning per factory
// says so (a tool calls every frame), never the runtime "not in the scene
// tree" text, which names the wrong cause.
bool BulletFactory2D::refused_in_editor(const char *caller_name) {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return false;
	}
	if (!editor_refusal_warned) {
		editor_refusal_warned = true;
		UtilityFunctions::push_warning(String(caller_name) + ": BulletFactory2D does not run in the editor (it starts when the game runs), so nothing was spawned. Call it from the running project.");
	}
	return true;
}

bool BulletFactory2D::validate_spawn_request(const char *caller_name, const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &inherited_velocity_offset, int override_count) {
	if (is_factory_busy) {
		SpawnReport2D::error("Error when trying to spawn bullets. BulletFactory2D is currently busy. Ignoring the request");
		return false;
	}
	// Used before its READY notification (a script _ready that spawns runs
	// first): the native start runs now.
	if (!is_ready) {
		// The native start builds the factory's children (their tree signals
		// may run user code): a shot's capture never sees what that reports.
		String *held_capture = SpawnReport2D::capture;
		SpawnReport2D::release_capture();
		ensure_factory_initialized();
		SpawnReport2D::capture = held_capture;
	}
	if (!is_ready) {
		if (refused_in_editor(caller_name)) {
			return false;
		}
		SpawnReport2D::error(String(caller_name) + ": BulletFactory2D is not in the scene tree yet. Add it first, then spawn.");
		return false;
	}
	if (is_tearing_down) {
		SpawnReport2D::error(String(caller_name) + ": BulletFactory2D is being freed. Ignoring the request.");
		return false;
	}
	// A factory removed from the tree (but kept alive) still holds a
	// valid physics space: spawning would create bullets that collide
	// but never render. Refuse loudly instead.
	if (!is_inside_tree()) {
		SpawnReport2D::error(String(caller_name) + ": BulletFactory2D is not inside the scene tree. Ignoring the request.");
		return false;
	}
	if (!inherited_velocity_offset.is_finite()) {
		SpawnReport2D::error(String("Error in ") + caller_name + ": inherited velocity offset must be finite. Nothing was spawned.");
		return false;
	}
	if (spawn_data.is_valid() && spawn_data->look.is_valid()) {
		// User code (a look's `changed` handlers) runs before the data is read:
		// what follows checks and spawns what the handlers left.
		String *held_capture = SpawnReport2D::capture;
		SpawnReport2D::release_capture();
		const bool alive = look_listen(spawn_data->look);
		SpawnReport2D::capture = held_capture;
		if (!alive) {
			return false;
		}
	}
	const int count = override_count >= 0 ? override_count : (spawn_data.is_null() ? 0 : (int)spawn_data->transforms.size());
	if (spawn_data.is_null() || count == 0) {
		SpawnReport2D::error(String("Error when trying to spawn bullets in ") + caller_name + ". No spawn_data or no transforms were provided. Ignoring the request");
		return false;
	}
	// Native span callers validated their transforms already (no Variant
	// per bullet); script callers get the full per-transform check.
	if (override_count >= 0) {
		return validate_spawn_data_fields(spawn_data, override_count, caller_name);
	}
	return validate_spawn_data(spawn_data, caller_name);
}

void BulletFactory2D::populate_pool_bucket(const PoolKey &key, const Ref<BulletVolleyData2D> &spawn_data, int instance_count) {
	all_volleys.reserve(all_volleys.size() + instance_count);
	// A colors key on plain data: the volleys take the colors format (white).
	std::vector<Color> whites;
	if (key.colors && !spawn_data->wants_bullet_colors()) {
		whites.assign((size_t)spawn_data->transforms.size(), Color(1, 1, 1, 1));
	}
	for (int i = 0; i < instance_count; ++i) {
		heal_owned_children(); // a script may have freed the container (an earlier callback too)
		if (volley_container.get() == nullptr) {
			return;
		}
		BulletVolley2D *volley = memnew(BulletVolley2D);
		volley->spawn_colors_ptr = whites.empty() ? nullptr : whites.data(); // consumed by the spawn
		// The index is claimed now so a later pop() reuses a
		// stable slot. A volley without a life stays out of living_volleys.
		volley->spawn(*spawn_data.ptr(), &volley_pool, this, volley_container.get(), Vector2(0, 0), (int)all_volleys.size(), true);
#ifdef DEV_ENABLED
		ERR_FAIL_COND(!(volley->get_pool_key() == key));
#else
		(void)key;
#endif
		// The slot is taken AFTER the spawn: its on_spawn_in_pool callbacks
		// may have spawned or freed volleys, which moves the list's end.
		volley->storage_index = (int)all_volleys.size();
		all_volleys.emplace_back(volley);
	}
}

BulletVolley2D *BulletFactory2D::spawn_volley_internal(const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &new_inherited_velocity_offset, uint64_t spawner_id, const Transform2D *transforms_ptr, int transforms_count, const Color *colors_ptr, int64_t mask_override) {
	// Quiet: creation prints the shape error once per spawn. The pool key must
	// use the effective type (fallback included) to match the area's shape.
	const PhysicsServer2D::ShapeType shape_type = CollisionShapeHelper2D::get_effective_type(spawn_data->collision_shape, false);
	const int bullet_count = transforms_ptr != nullptr ? transforms_count : (int)spawn_data->transforms.size();
	const PoolKey key{ bullet_count, shape_type, spawn_data->wants_bullet_colors() || colors_ptr != nullptr, spawn_data->look.is_valid() };
	// A script may have freed the volley container (or the others).
	heal_owned_children();
	// A SubViewport may have been given a new World2D since the last sweep:
	// never hand the new area the freed space of the old one.
	follow_world_physics_space();
	if (volley_container.get() == nullptr) {
		UtilityFunctions::push_error("spawn_volley: BulletFactory2D has no volley container (not ready or being freed). Ignoring the request.");
		return nullptr;
	}

	// The attachment callbacks of a spawn are user code: they may free the
	// volley being set up, or this factory (then nothing is returned).
	const LifeWatch watch = watch_life();
	BulletVolley2D *volley = volley_pool.pop(key);
	if (volley != nullptr) {
		volley->gun_mask = mask_override;
		volley->spawn_transforms_ptr = transforms_ptr;
		volley->spawn_transforms_count = bullet_count;
		volley->spawn_colors_ptr = colors_ptr;
		const uint64_t reuse_volley_id = volley->get_instance_id();
		const int reuse_generation = volley->get_life_id();
		const bool enabled = volley->enable_volley(*spawn_data.ptr(), new_inherited_velocity_offset, spawner_id);
		if (watch.died()) {
			return nullptr;
		}
		if (user_code_freed2d(volley, reuse_volley_id)) {
			// A callback inside begin_life freed the volley: it is gone, so
			// nothing may touch or re-pool it. Fall through to a fresh one.
			volley = nullptr;
		} else {
			volley->spawn_transforms_ptr = nullptr;
			volley->spawn_colors_ptr = nullptr;
		}
		if (volley != nullptr && !enabled) {
			// enable_volley rolls its own mutations back on failure, so the
			// volley is a clean disabled one: file it back under its live key
			// (not the spawn key) and fall through to a fresh allocation. A
			// refused reuse must never turn a valid spawn into a silent null.
			// A volley a handler queued for deletion (the enable was refused
			// by an emit guard) is never pushed back: the bucket would hold a
			// dying instance.
			if (!volley->is_queued_for_deletion()) {
				volley_pool.push(volley, volley->get_pool_key());
			}
			volley = nullptr;
		}
		if (volley != nullptr && volley->get_life_id() != reuse_generation + 1) {
			// A callback drained this volley and a NESTED same-key spawn took
			// the very same instance out of the pool again: that life belongs
			// to the nested caller, which tracks it. Never hand it out (or
			// re-track it) here - begin_life bumps the life id once per life.
			return nullptr;
		}
		if (volley != nullptr && volley->is_queued_for_deletion()) {
			// A callback queued it for deletion: a dying volley is never handed
			// out (it is already tracked, so its PREDELETE untracks it).
			return nullptr;
		}
		if (volley != nullptr && !volley->is_active) {
			// An attachment callback drained it (a clear from on_bullet_enable):
			// it went back to the pool on its own. Never hand out (or re-track)
			// a pooled handle.
			return nullptr;
		}
	}
	if (volley != nullptr) {
		// Counted only on success: a popped-but-refused reuse must not skew
		// debug_get_pool_hit_stats.
		++pool_hits;
		// Identity-checked: a stale pooled id must never activate a foreign
		// entry. Pooled volleys normally stay tracked, so this is a lookup.
		int reuse_id = volley->storage_index;
		if (reuse_id < 0 || reuse_id >= (int)all_volleys.size() || all_volleys[reuse_id] != volley) {
			reuse_id = -1;
			for (int i = 0; i < (int)all_volleys.size(); ++i) {
				if (all_volleys[i] == volley) {
					reuse_id = i;
					break;
				}
			}
			if (reuse_id < 0) {
				// Orphaned pooled volley (unreachable via factory paths): adopt
				// it exactly once so later frees stay correct instead of leaking.
				reuse_id = (int)all_volleys.size();
				all_volleys.push_back(volley);
			}
			volley->storage_index = reuse_id;
		}
		living_volleys.enter(*volley);
		volley->life_spawn_data_id = spawn_data.is_valid() ? (uint64_t)spawn_data->get_instance_id() : 0;
		stats_spawned_bullets_total += (uint64_t)volley->amount_bullets;
		note_volley_spawned(volley, spawner_id);
		return volley;
	}

	// Pool miss: allocate a brand new volley.
	++pool_misses;
	volley = memnew(BulletVolley2D);
	volley->gun_mask = mask_override;
	volley->spawn_transforms_ptr = transforms_ptr;
	volley->spawn_transforms_count = bullet_count;
	volley->spawn_colors_ptr = colors_ptr;
	const uint64_t fresh_volley_id = volley->get_instance_id();
	const int fresh_generation = volley->get_life_id();
	volley->spawn(*spawn_data.ptr(), &volley_pool, this, volley_container.get(), new_inherited_velocity_offset, (int)all_volleys.size(), false, spawner_id);
	if (watch.died()) {
		return nullptr;
	}
	if (user_code_freed2d(volley, fresh_volley_id)) {
		return nullptr; // its own attachment callback freed it mid-spawn (deleted, or refused and queued)
	}
	volley->spawn_transforms_ptr = nullptr;
	volley->spawn_colors_ptr = nullptr;
	const bool drained = !volley->is_active; // a callback cleared it: pooled already
	// A callback may also have drained it and a NESTED same-key spawn taken the
	// very same instance out of the pool again (on_bullet_spawn): that life
	// belongs to the nested caller, which already tracks it. Appending it here
	// would file the instance twice (its storage_index would name the second
	// entry, and freeing it later would leave the first one dangling).
	if (volley->get_life_id() != fresh_generation + 1) {
		return nullptr;
	}
	// The slot is taken AFTER the spawn: its on_bullet_spawn callbacks may
	// have spawned or freed other volleys, which moves the list's end.
	const int storage_index = (int)all_volleys.size();
	volley->storage_index = storage_index;
	all_volleys.emplace_back(volley);
	if (!volley->life_released) {
		living_volleys.enter(*volley);
	}
	if (drained || volley->is_queued_for_deletion()) {
		return nullptr; // tracked (frees reach it), never ticked or handed out
	}
	volley->life_spawn_data_id = spawn_data.is_valid() ? (uint64_t)spawn_data->get_instance_id() : 0;
	stats_spawned_bullets_total += (uint64_t)volley->amount_bullets;
	note_volley_spawned(volley, spawner_id);
	return volley;
}

BulletVolley2D *BulletFactory2D::spawn_volley_span(const Ref<BulletVolleyData2D> &spawn_data, const Transform2D *transforms, int count, const Vector2 &new_inherited_velocity_offset, uint64_t spawner_id, const Color *colors, int64_t mask_override) {
	// Same order as the script path: request + data fields, transforms, then
	// the invisibility heads-up.
	if (!validate_spawn_request("spawn_volley", spawn_data, new_inherited_velocity_offset, MAX(count, 0))) {
		return nullptr;
	}
	if (!validate_spawn_transform_span(transforms, count, "spawn_volley")) {
		return nullptr;
	}
	// Validated: from here on (attachment callbacks, user code) nothing is a
	// refusal of this request, so a shot's capture stops listening.
	SpawnReport2D::release_capture();
	warn_if_spawn_invisible(spawn_data, "spawn_volley");
	return spawn_volley_internal(spawn_data, new_inherited_velocity_offset, spawner_id, transforms, count, colors, mask_override);
}

bool BulletFactory2D::validate_owner_spawner_id(uint64_t spawner_id, const char *function_name) {
	// An owner id reroutes every signal of the volley and applies the
	// owner's time scale: it must name a live bullet spawner.
	if (spawner_id == 0 || Object::cast_to<BulletSpawner2D>(ObjectDB::get_instance(ObjectID(spawner_id))) != nullptr) {
		return true;
	}
	UtilityFunctions::push_error(String(function_name) + ": spawner_id must be 0 (factory-owned) or the instance id of a live BulletSpawner2D, nothing spawned.");
	return false;
}

BulletVolley2D *BulletFactory2D::spawn_volley(const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &new_inherited_velocity_offset, uint64_t spawner_id) {
	if (!validate_spawn_request("spawn_volley", spawn_data, new_inherited_velocity_offset)) {
		return nullptr;
	}
	if (!validate_owner_spawner_id(spawner_id, "spawn_volley")) {
		return nullptr;
	}

	return spawn_volley_internal(spawn_data, new_inherited_velocity_offset, spawner_id);
}

void BulletFactory2D::populate_bullets_pool(const Ref<VolleyPoolKey2D> &key, const Ref<BulletVolleyData2D> &spawn_data, int instance_count) {
	if (is_factory_busy) {
		UtilityFunctions::push_error("BulletFactory2D is busy. Ignoring populate_bullets_pool request.");
		return;
	}

	if (!is_ready) {
		if (refused_in_editor("populate_bullets_pool")) {
			return;
		}
		UtilityFunctions::push_error("populate_bullets_pool: BulletFactory2D is not in the scene tree yet. Add it first, then populate.");
		return;
	}

	if (is_tearing_down) {
		UtilityFunctions::push_error("populate_bullets_pool: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}

	if (reject_when_iterating("populate_bullets_pool")) {
		return;
	}

	if (spawn_data.is_valid()) {
		WarmUpList2D list; // hears what was edited in its look, too
		list.add(spawn_data);
		if (!warm_up_all(list, true)) {
			return;
		}
	}

	// From here on every return is state-safe: the guard pauses processing,
	// powers the debuggers down, and restores everything on scope exit.
	FactoryOperationGuard op(this);

	if (key.is_null()) {
		UtilityFunctions::push_error("populate_bullets_pool requires an explicit VolleyPoolKey2D (amount_bullets + shape). Null is not allowed.");
		return;
	}

	if (instance_count <= 0) {
		UtilityFunctions::push_error("Error. You can't populate the bullets pool with instance_count <= 0");
		return;
	}
	if (instance_count > pattern_max_bullets()) {
		UtilityFunctions::push_error("BulletFactory2D.populate_bullets_pool: instance_count must be <= " + String::num_int64(pattern_max_bullets()) + ", ignoring the request.");
		return;
	}

	if (spawn_data.is_null() || spawn_data->transforms.size() == 0) {
		UtilityFunctions::push_error("Error when trying to pool bullets. No transforms were provided in the spawn data. Ignoring the request");
		return;
	}

	if (!validate_spawn_data(spawn_data, "populate_bullets_pool")) {
		return;
	}

	// The bucket is always amount_bullets per multimesh + effective shape. Validate the explicit
	// key against the data-derived key (same quiet fallback logic as spawn_volley_internal).
	// instance_count is orthogonal: how many multimesh instances to pre-create in that bucket.
	const PoolKey requested = key->to_internal();
	const PhysicsServer2D::ShapeType effective = CollisionShapeHelper2D::get_effective_type(spawn_data->collision_shape, false);
	// A colors key with plain data pre-warms colored volleys (what a spawner's
	// Bullet Colors mode fires); data drawing colors needs a colors key.
	const PoolKey expected{ (int)spawn_data->transforms.size(), effective, requested.colors, spawn_data->look.is_valid() };
	if (spawn_data->wants_bullet_colors() && !requested.colors) {
		UtilityFunctions::push_error("populate_bullets_pool key mismatch: the spawn data draws per-bullet colors but the key has use_bullet_colors off. No instances were created.");
		return;
	}
	if (requested.look != expected.look) {
		UtilityFunctions::push_error(expected.look ? "populate_bullets_pool key mismatch: the spawn data has a look but the key has use_look off. No instances were created." : "populate_bullets_pool key mismatch: the key has use_look on but the spawn data has no look. No instances were created.");
		return;
	}
	if (!(requested == expected)) {
		UtilityFunctions::push_error(vformat("populate_bullets_pool key mismatch: key is (amount_bullets=%d, shape=%d) but spawn data derives (amount_bullets=%d, shape=%d). No instances were created.", requested.amount_bullets, (int)requested.shape_type, expected.amount_bullets, (int)expected.shape_type));
		return;
	}

	populate_pool_bucket(requested, spawn_data, instance_count);
	// Debuggers rebuild from the new pool state when the guard restores them.
}

void BulletFactory2D::populate_attachments_pool(const Ref<PackedScene> attachment_scene, int amount_instances) {
	if (amount_instances <= 0 || attachment_scene.is_null()) {
		UtilityFunctions::push_error("Invalid parameters for populate_attachments_pool.");
		return;
	}
	if (amount_instances > pattern_max_bullets()) {
		UtilityFunctions::push_error("BulletFactory2D.populate_attachments_pool: amount_instances must be <= " + String::num_int64(pattern_max_bullets()) + ", ignoring the request.");
		return;
	}

	heal_owned_children();
	if (bullet_attachments_container.get() == nullptr) {
		UtilityFunctions::push_error("populate_attachments_pool: factory is not ready yet (no attachments container).");
		return;
	}

	if (is_factory_busy) {
		UtilityFunctions::push_error("BulletFactory2D is busy. Ignoring populate_attachments_pool request.");
		return;
	}

	if (is_tearing_down) {
		UtilityFunctions::push_error("populate_attachments_pool: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}

	if (reject_when_iterating("populate_attachments_pool")) {
		return;
	}

	// The scene's own state answers an empty or foreign scene without
	// instantiating it (an empty one is an engine error).
	const AttachmentSceneCheck2D scene_check = check_attachment_scene2d(attachment_scene);
	if (scene_check == AttachmentSceneCheck2D::EMPTY) {
		UtilityFunctions::push_error("PackedScene is empty (no nodes). Nothing was pooled.");
		return;
	}
	if (scene_check == AttachmentSceneCheck2D::FOREIGN) {
		UtilityFunctions::push_error("PackedScene does not contain a BulletAttachment2D. Nothing was pooled.");
		return;
	}

	FactoryOperationGuard op(this);

	// instantiate() runs the scene's _init (user code): it may free this
	// factory, so the watch is taken before the first one.
	const LifeWatch watch = watch_life();
	Node *inst = nullptr;
	run_user_code2d([&]() { inst = attachment_scene->instantiate(); });
	if (watch.died()) {
		if (inst != nullptr && !inst->is_queued_for_deletion()) {
			inst->queue_free(); // never joined the tree, nothing owns it
		}
		return;
	}
	BulletAttachment2D *first_attachment = Object::cast_to<BulletAttachment2D>(inst);

	// Validate by instantiation (a PackedScene's contents are unknowable any
	// other way). The key is only remembered AFTER this check, so an invalid
	// scene is never recognized and every retry re-validates loudly.
	const uint32_t pooling_key = BulletAttachmentObjectPool2D::make_pooling_key_for_scene(attachment_scene);
	const bool key_recognized = bullet_attachments_pool.is_key_recognized(pooling_key);

	if (!first_attachment) {
		if (key_recognized) {
			UtilityFunctions::push_error("populate_attachments_pool: scene stopped producing BulletAttachment2D (it validated before). Nothing was pooled.");
		} else {
			UtilityFunctions::push_error("PackedScene does not contain a BulletAttachment2D. Nothing was pooled.");
		}

		if (inst) {
			inst->queue_free();
		}
		return;
	}
	bullet_attachments_pool.note_scene(pooling_key, attachment_scene);

	// on_spawn_in_pool is user code too: it may free the attachment or this factory.
	auto setup_attachment = [&](BulletAttachment2D *a, uint32_t key) -> bool {
		a->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
		// Stamp the source scene like the attach path does: the pop guard
		// verifies identity against it, and pre-pooled stock without a stamp
		// would never match (fresh instantiate every attach instead).
		a->source_scene = attachment_scene;
		const uint64_t a_id = a->get_instance_id();
		a->call_on_spawn_in_pool();
		const bool a_alive = ObjectDB::get_instance(ObjectID(a_id)) != nullptr;
		if (watch.died()) {
			if (a_alive && !a->is_queued_for_deletion()) {
				a->queue_free(); // never joined the tree, nothing owns it
			}
			return false;
		}
		if (!a_alive) {
			return true; // it freed itself: nothing to pool
		}
		Node *container = bullet_attachments_container.get();
		if (container == nullptr) {
			heal_owned_children(); // the callback above freed it
			container = bullet_attachments_container.get();
		}
		if (container == nullptr) {
			a->queue_free(); // teardown: nothing can own it
			return false;
		}
		run_user_code2d([&]() { container->add_child(a); });
		bullet_attachments_pool.push(a, key);
		return true;
	};

	if (!setup_attachment(first_attachment, pooling_key)) {
		return;
	}

	for (int i = 1; i < amount_instances; ++i) {
		Node *later_inst = nullptr;
		run_user_code2d([&]() { later_inst = attachment_scene->instantiate(); });
		if (watch.died()) {
			if (later_inst != nullptr && !later_inst->is_queued_for_deletion()) {
				later_inst->queue_free();
			}
			return;
		}
		BulletAttachment2D *a = Object::cast_to<BulletAttachment2D>(later_inst);
		if (a == nullptr) {
			UtilityFunctions::push_error("PackedScene stopped producing BulletAttachment2D during populate_attachments_pool. Keeping what was created so far.");
			if (later_inst) {
				later_inst->queue_free();
			}
			break;
		}
		if (!setup_attachment(a, pooling_key)) {
			return;
		}
	}
}

// ---- volley_spawned -------------------------------------------------------

void BulletFactory2D::note_volley_spawned(const BulletVolley2D *volley, uint64_t spawner_id) {
	// A record only (no user code): a handler that is not connected yet would
	// not see it anyway, and an unconnected factory keeps no list.
	if (volley == nullptr || !has_connections(CachedStringNames2D::get().volley_spawned)) {
		return;
	}
	SpawnAnnouncement2D note;
	note.volley_id = volley->get_instance_id();
	note.spawner_id = spawner_id;
	note.life_id = volley->get_life_id();
	pending_spawn_announcements.push_back(note);
}

bool BulletFactory2D::announce_spawned_volleys(const bool &alive) {
	if (pending_spawn_announcements.empty()) {
		return true;
	}
	// The batch is a local: a handler may free this factory (no member is
	// touched afterwards) or spawn again (announced at the next sweep, never
	// in this loop).
	std::vector<SpawnAnnouncement2D> batch;
	batch.swap(pending_spawn_announcements);
	const StringName &signal_name = CachedStringNames2D::get().volley_spawned;
	for (size_t next = 0; next < batch.size(); ++next) {
		const SpawnAnnouncement2D &note = batch[next];
		// Only the life that was spawned, still going: a volley cleared,
		// pooled, reused or freed before this sweep is skipped.
		BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(note.volley_id)));
		// Parked counts as ended too (cleared with auto pooling off).
		if (volley == nullptr || volley->is_queued_for_deletion() || !volley->is_volley_active() || volley->get_life_id() != note.life_id) {
			continue;
		}
		// A spawner freed since is reported as null.
		Object *spawner = note.spawner_id != 0 ? ObjectDB::get_instance(ObjectID(note.spawner_id)) : nullptr;
		const Variant spawner_arg = (spawner != nullptr && !spawner->is_queued_for_deletion()) ? Variant(spawner) : Variant();
		note_user_code();
		emit_on2d(this, signal_name, volley, spawner_arg);
		if (!sweep_may_continue(alive)) {
			return false; // freed (touch nothing) or queued: nothing more is announced
		}
		if (sweep_paused()) {
			// The rest waits for the resume, ahead of anything spawned since
			// (like the split and emitter flushes carry theirs).
			batch.erase(batch.begin(), batch.begin() + (ptrdiff_t)(next + 1));
			batch.insert(batch.end(), pending_spawn_announcements.begin(), pending_spawn_announcements.end());
			pending_spawn_announcements.swap(batch);
			return false;
		}
	}
	return true;
}

} // namespace BlastBullets2D
