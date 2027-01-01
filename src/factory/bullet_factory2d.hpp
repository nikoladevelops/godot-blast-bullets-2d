#pragma once

#include "combat/combat_queue2d.hpp"
#include "combat/status_carrier2d.hpp"
#include "core/camera_shake2d.hpp"
#include "core/canvas_draw_item2d.hpp"
#include "core/fx_shard2d.hpp"
#include "core/live_object2d.hpp"
#include "core/native_callbacks2d.hpp"
#include "core/structural_gate2d.hpp"

#include "core/variant_enum_cast2d.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include <algorithm>
#include <array>
#include <map>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance2d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <utility>

#include "attachments/bullet_attachment_object_pool2d.hpp"
#include "combat/status_shells2d.hpp"
#include "core/collision_shape_helper2d.hpp"
#include "core/emit_guard2d.hpp"
#include "core/graze_targets2d.hpp"
#include "core/owned_node2d.hpp"
#include "data/bullet_pickup_data2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "data/effect_layer_data2d.hpp"
#include "data/laser_data2d.hpp"
#include "data/laser_modifiers2d.hpp"
#include "debugger/debugger_settings2d.hpp"
#include "debugger/laser_debug_layer2d.hpp"
#include "factory/bullet_crowd2d.hpp"
#include "factory/clash_solver2d.hpp"
#include "factory/collision_cull2d.hpp"
#include "factory/emit_queue2d.hpp"
#include "factory/flock_solver2d.hpp"
#include "factory/graze_detector2d.hpp"
#include "factory/living_list2d.hpp"
#include "factory/sound_mixer2d.hpp"
#include "factory/split_queue2d.hpp"
#include "factory/sweep_query2d.hpp"
#include "factory/target_shapes2d.hpp"
#include "factory/warm_up2d.hpp"
#include "formation/formation_state2d.hpp"
#include "godot_cpp/core/math.hpp"
#include "godot_cpp/variant/dictionary.hpp"
#include "godot_cpp/variant/packed_float32_array.hpp"
#include "godot_cpp/variant/packed_vector2_array.hpp"
#include "godot_cpp/variant/utility_functions.hpp"
#include "godot_cpp/variant/vector2.hpp"
#include "look/look_renderer2d.hpp"
#include "pooling/volley_pool2d.hpp"
#include "sprite/frame_texture_cache2d.hpp"
#include "ysort/y_sort_stage2d.hpp"
#include "zone/zone_look2d.hpp"

namespace BlastBullets2D {
using namespace godot;

// Using forward declaration to avoid circular dependencies
class BulletVolleyData2D;
class BulletVolleyDebugger2D;
enum class BulletMarkKind2D : uint8_t;
struct Hitbox2D;
class BulletVolley2D;
class LaserVolley2D;
class BulletClash2D;
class BulletHurtbox2D;
class BulletActor2D;
class BulletZone2D;

// Validates spawn data before any pool pop or memnew happens, so a bad resource can
// never leave a half-set-up multimesh behind. Returns false with an error when invalid.
// Shared by the factory spawn entries (via validate_spawn_request) and the pool
// pre-population path.
bool validate_spawn_data(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name);
// The per-transform half of validate_spawn_data (finite, invertible), for
// entry points that check the fields themselves (BulletVolley2D.enable_volley).
bool validate_spawn_data_transforms(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name);
// Split pieces (native span path): data fields for a volley of bullet_count,
// a raw transform span, and the invisible-bullets heads-up.
bool validate_spawn_data_fields(const Ref<BulletVolleyData2D> &spawn_data, int bullet_count, const char *caller_name);
bool validate_spawn_transform_span(const Transform2D *transforms, int count, const char *caller_name);
void warn_if_spawn_invisible(const Ref<BulletVolleyData2D> &spawn_data, const char *caller_name);

// Creates bullets with different behavior
class BulletFactory2D : public Node2D {
	GDCLASS(BulletFactory2D, Node2D)

public:
	// The destructor body runs before the members (and their Refs) drop: a
	// script Resource among them (the default flock) whose PREDELETE frees
	// this factory again is refused (PREDELETE checks `destroying`), never
	// deleted twice.
	~BulletFactory2D() { destroying = true; }
	bool destroying = false;

private:
	// FactoryOperationGuard (shared/factory_operation_guard2d.hpp) drives the
	// busy/processing/debugger state machine for structural ops. It needs the
	// private setters, so it is a friend instead of going through Godot binds.
	friend class FactoryOperationGuard;
	friend class BulletVolley2D; // note_volley_spawned from enable_volley
	friend class LaserVolley2D; // a life begins: its number, its place in living_lasers
	friend class BulletCrowd2D; // reads the volleys it counts
	friend class CollisionCull2D; // reads (and wakes) the volleys it culls

public:
	// Refuses a release-build free() while this node emits (core/emit_guard2d.hpp).
	EmitGuardState2D emit_guard;

	// Whether the factory is currently busy doing something important and it can't handle any other requests
	bool get_is_factory_busy() const;

	// Internal re-entrancy guard for BulletVolley2D teardown: a multimesh's disable
	// sweep fires user script callbacks, and a handler calling reset()/free_*/populate
	// there could force_delete the multimesh mid-sweep (use-after-free). While the
	// internal busy flag is held, those operations reject with the standard busy error.
	void _set_internal_operation_busy(bool value) { is_factory_busy = value; }

	// The engine callbacks run from _notification (READY, PHYSICS_PROCESS,
	// PROCESS), never as virtual overrides: a game's script may define its
	// own _ready / _physics_process / _process and both run
	// (core/native_callbacks2d.hpp).

	// Spawns one volley (one bullet per spawn_data.transforms entry), reusing a
	// pooled volley of the same bucket when one exists. Returns the live
	// volley (null when the request was refused, with the error already
	// reported). Ignore the return for fire-and-forget bullets.
	// spawner_id pre-stamps signal ownership before activation (configure-then-attach):
	// BulletSpawner2D passes its instance id; direct factory users leave 0 (factory-owned).
	BulletVolley2D *spawn_volley(const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &new_inherited_velocity_offset = Vector2(0, 0), uint64_t spawner_id = 0);
	// Script-given owner ids: 0 or a live BulletSpawner2D (one error, else).
	static bool validate_owner_spawner_id(uint64_t spawner_id, const char *function_name);

	// C++-only fast path (BulletSpawner2D): transforms come from a native
	// buffer (no TypedArray, no Variant per bullet). Same validation as the
	// script path: every transform finite and invertible, data fields sane.
	// colors (count entries, finite): per-bullet colors for this volley only
	// (a colored volley even when the data has none; the spawner's Bullet
	// Colors group, split children wearing their parent's color).
	BulletVolley2D *spawn_volley_span(const Ref<BulletVolleyData2D> &spawn_data, const Transform2D *transforms, int count, const Vector2 &new_inherited_velocity_offset = Vector2(0, 0), uint64_t spawner_id = 0, const Color *colors = nullptr, int64_t mask_override = -1);

	// ---- Lasers (bullet_factory2d_lasers.cpp) ----
	// One LaserVolley2D per call: a beam per transform (its origin is the
	// muzzle, its x axis the direction), following `anchor` while
	// LaserData2D.follow_spawner is on. Factory-owned: its signals fire here.
	LaserVolley2D *spawn_laser(const Ref<LaserData2D> &data, const TypedArray<Transform2D> &transforms, Node2D *anchor = nullptr, const char *caller = "spawn_laser");
	// Script entries of the methods taking an object (bound): the Variant is
	// read by id, a freed or wrong object is refused (core/live_object2d.hpp).
	LaserVolley2D *spawn_laser_script(const Ref<LaserData2D> &data, const TypedArray<Transform2D> &transforms, const Variant &anchor);
	// One beam from `from` exactly to `to`, each a point or a Node2D it stays
	// on. No data: get_default_strike(), a harmless flash of lightning.
	LaserVolley2D *strike_lightning(const Variant &from, const Variant &to, const Ref<LaserData2D> &data = Ref<LaserData2D>(), const Color &color = Color(0.0f, 0.0f, 0.0f, 0.0f), double width_scale = 1.0);
	Ref<LaserData2D> get_default_strike();
	void free_volley_deferred_script(const Variant &volley);
	static void debug_free_like_release_script(const Variant &object);
	Ref<VolleyPoolKey2D> debug_get_pool_bucket_script(const Variant &volley);
	// C++ path (LaserSpawner2D): native transforms, the owner spawner, the
	// anchor and its frame at fire time. Validated like spawn_laser.
	// anchor_offset: a world shift already in `transforms` that a following
	// laser keeps apart from its anchor-local slots (the spawn offset).
	LaserVolley2D *spawn_laser_span(const Ref<LaserData2D> &data, const Transform2D *transforms, int count, uint64_t owner_id, uint64_t anchor_id, const Transform2D &anchor_frame, const char *caller, const Vector2 &anchor_offset = Vector2(), bool anchor_frame_pending = false, const Vector2 &inherited_velocity = Vector2(), const LaserTuning2D &tuning = LaserTuning2D(), int64_t mask_override = -1);
	Array get_active_lasers() const;
	int get_active_laser_count() const;
	// Ends every firing laser (fading, or at once). Safe from handlers.
	// Returns how many it ended.
	int clear_active_lasers(bool fade = true, int64_t can_hit_mask = 0);
	// Ends every laser whose live body touches the area (edges included,
	// negative rects normalized). No user code: safe inside handlers.
	int end_lasers_in_circle(const Vector2 &center, real_t radius, bool fade = true, int64_t can_hit_mask = 0);
	// Read-only twins of end_lasers_in_*: the listed lasers whose body touches the area.
	TypedArray<LaserVolley2D> get_lasers_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask = 0) const;
	TypedArray<LaserVolley2D> get_lasers_in_rect(const Rect2 &rect, int64_t can_hit_mask = 0) const;
	int end_lasers_in_rect(const Rect2 &rect, bool fade = true, int64_t can_hit_mask = 0);
	int end_lasers_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, bool fade, int64_t can_hit_mask);
	// Pre-warms `amount` pooled lasers of `beam_count` beams (no first-shot
	// allocation); frees pooled lasers (every bucket, or one beam count).
	// Idle only: their _deferred twins queue from anywhere.
	int populate_lasers_pool(int beam_count, int amount);
	void populate_lasers_pool_deferred(int beam_count, int amount);
	int free_lasers_pool(int beam_count = -1);
	void free_lasers_pool_deferred(int beam_count = -1);
	int debug_get_laser_pool_amount() const;
	// The lasers `owner_id` fired (never finished/pooled/queued). firing_only
	// (the default) also skips a fading laser: it can no longer hit, so it
	// does not count against max_live_lasers or appear as a live laser.
	// Pass false for ownership work that must still reach a fading beam
	// (teleport carry, orphan policies).
	void collect_lasers_owned_by(uint64_t owner_id, std::vector<LaserVolley2D *> &r_out, bool firing_only = true) const;
	// A laser the factory lists, counts and ticks: active, not queued for deletion.
	static bool laser_listed(const LaserVolley2D *laser);
	// Factory time scale x the owner spawner's fired time factor.
	double laser_time_factor(const LaserVolley2D &laser) const;
	// LaserVolley2D hooks: a freed laser leaves the lists; a finished one pools.
	void laser_forget(LaserVolley2D *laser);
	void laser_finished_now(LaserVolley2D *laser);

	// Resets the factory. Null key frees everything (all bullets, pools, and the full
	// attachment pool). Exact key frees only that bucket; unrelated pooled attachments
	// are preserved (only attachments owned by the freed multis are released).
	void reset(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());

	// Frees all active bullets (null key = all buckets, else exact PoolKey match)
	void free_active_bullets(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());

	// Clears all live bullets with dismissal visuals (null key = all buckets,
	// else exact PoolKey match). Unlike free_active_bullets() (silent
	// deletion) this runs each volley's clear_all_bullets(), so EFFECT_ON_CLEAR
	// layers fire and the emptied volleys park in the pool instead of being
	// freed. Returns how many bullets were cleared. reset()/free_* stay
	// silent teardown and never fire effect layers.
	int clear_active_bullets(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>(), int64_t can_hit_mask = 0);

	// ---- Bullet world: time scale, despawn bounds, area clears/counts
	// (bullet_factory2d_world.cpp) ----
	// Speed of the bullet world: every volley tick, effect and bullet timer
	// advances by delta * time_scale (1 = real time, 0 = frozen but still
	// processing). Spawners using this factory run on it too, times their own
	// time_scale (BulletSpawner2D::get_process_time_scale).
	double get_time_scale() const { return time_scale; }
	// time_scale x the owner spawner scale (while it lives and opted in): the
	// clock one volley (and its attachments, hum voices) runs on. Non-finite -> 0.
	double volley_time_factor(const BulletVolley2D &volley) const;
	// Most bullet time one volley tick covers: any finite time_scale is
	// accepted, but 1e300 x delta would turn every pose into INF. Above the
	// cap bullet time slows down instead of exploding.
	static constexpr double MAX_VOLLEY_TICK_DELTA = 10.0;
	// delta x volley_time_factor, capped at MAX_VOLLEY_TICK_DELTA.
	// Shot timing of a TIMED shot (a spawner's cadence, an emitter): the extra
	// real seconds (+ or -) the first tick of what it spawned gets, so its
	// bullets move exactly from when the shot was due (`overshoot_sec` ago).
	// This frame's sweep ticks a spawn made before it in a physics frame (that
	// tick ends now); a spawn after it, or in an idle frame, waits for the
	// next sweep, which ends one step after the last one (the interpolation
	// fraction says how much of that step already passed). Streams then sit
	// exactly speed x interval apart however shots and ticks interleave.
	// Manual and script spawns keep their full first tick (deterministic for
	// code that steps the factory itself).
	double first_tick_lead(double overshoot_sec) const;
	// The engine physics frame whose sweep is the shot's first tick (this one
	// before its sweep, else the next). A first tick in any other frame (the
	// world was paused meanwhile) takes a plain full step.
	uint64_t first_tick_due_frame() const;
	static double capped_volley_delta(double delta, double time_factor) {
		const double scaled = delta * time_factor;
		return scaled < MAX_VOLLEY_TICK_DELTA ? scaled : MAX_VOLLEY_TICK_DELTA;
	}
	// A first tick's delta: the tick plus its shot's lead (first_tick_lead).
	// A positive lead (the shot was due before this tick) passed under the
	// factor in force when the shot fired (`lead_factor`), the tick under
	// `time_factor`: a time-scale change in between (a hit-stop) keeps the
	// stream spacing. A negative lead is part of this tick.
	static double first_tick_delta(double delta, double lead, double lead_factor, double time_factor) {
		if (lead > 0.0 && lead_factor >= 0.0 && lead_factor != time_factor) {
			const double sum = capped_volley_delta(delta, time_factor) + capped_volley_delta(lead, lead_factor);
			return sum < MAX_VOLLEY_TICK_DELTA ? sum : MAX_VOLLEY_TICK_DELTA;
		}
		return capped_volley_delta(Math::max(0.0, delta + lead), time_factor);
	}
	void set_time_scale(double value);
	// A moment of slow motion (bullet_factory2d_world.cpp): the bullet world
	// (and every spawner on it) runs at `scale` for `duration_sec` of real
	// time, then the time_scale it had comes back. Overlaps keep the longest
	// and the strongest; a script write of time_scale takes over.
	void hit_stop(double duration_sec, double scale = 0.0);
	void cancel_hit_stop();
	bool is_hit_stopping() const { return hit_stop_left > 0.0; }
	double get_hit_stop_time_left() const { return hit_stop_left; }
	void advance_hit_stop(double real_delta);
	// Slow motion for one side: everything that can hit the layers of
	// `can_hit_mask` runs at `scale` on top of every other scale: bullets and
	// lasers (whoever owns them, new ones from their first tick) and the
	// clocks of the spawners that fire them. 1 removes the entry.
	void set_time_scale_for_mask(int64_t can_hit_mask, double scale);
	double get_time_scale_for_mask(int64_t can_hit_mask) const; // that entry's, 1 when none
	void clear_time_scales_for_masks() { mask_time_scales.clear(); }
	bool has_mask_time_scales() const { return !mask_time_scales.empty(); }
	// The product of the entries `collision_mask` can hit.
	double mask_time_factor(int64_t collision_mask) const;
	// Bullets outside the rect (global space) and not heading back in are
	// silently disabled each tick while enabled.
	bool get_despawn_bounds_enabled() const { return despawn_bounds_enabled; }
	void set_despawn_bounds_enabled(bool value);
	Rect2 get_despawn_bounds_rect() const { return despawn_bounds_rect; }
	void set_despawn_bounds_rect(const Rect2 &value);
	// Preview of the rectangle (a translucent layer, always in the editor,
	// at runtime only with the during_runtime flag). Needs the bounds on.
	Color get_despawn_bounds_color() const { return despawn_bounds_color; }
	void set_despawn_bounds_color(const Color &value);
	bool get_despawn_bounds_preview() const { return despawn_bounds_preview; }
	void set_despawn_bounds_preview(bool value);
	bool get_despawn_bounds_preview_during_runtime() const { return despawn_bounds_preview_during_runtime; }
	void set_despawn_bounds_preview_during_runtime(bool value);
	// Where the despawn-bounds preview draws among the game's canvas items.
	int get_despawn_bounds_preview_z_index() const { return despawn_bounds_preview_z_index; }
	void set_despawn_bounds_preview_z_index(int value);
	// What the laser overlay draws: {visible, draws, color, z_index, boxes:
	// [{laser, beam, transform, extents}]}.
	Dictionary debug_get_laser_debug_boxes() const;
	bool despawn_bounds_preview_active() const;
	void refresh_despawn_bounds_preview();
	Dictionary debug_get_despawn_bounds_preview() const;
	// Clears every live bullet of every active volley inside the area (On
	// Clear effects and sounds like clear_active_bullets), then emits
	// bullets_cleared once per volley. Allowed from physics handlers (not
	// structural). Returns how many bullets were cleared.
	int clear_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask = 0);
	int clear_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask = 0);
	int count_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask = 0) const;
	// The live bullets inside the area (edge-inclusive like the clears, rect
	// normalized), one Dictionary per volley that has any: {"volley",
	// "bullet_indexes" (PackedInt32Array), "positions" (PackedVector2Array)},
	// in factory order. Volleys queued for deletion are skipped. Read-only:
	// safe anywhere, O(live bullets) per call.
	TypedArray<Dictionary> get_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask = 0) const;
	TypedArray<Dictionary> get_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask = 0) const;
	PackedVector2Array get_bullet_positions_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask = 0) const;
	Dictionary get_nearest_bullet(const Vector2 &position, real_t max_distance, int64_t can_hit_mask = 0) const;
	// Every ACTIVE volley (not pooled or queued for deletion; parked ones
	// only with include_parked), in factory order (the sweep's order).
	TypedArray<BulletVolley2D> get_active_volleys(bool include_parked = false) const;

	// ---- Pickups (bullet_factory2d_pickups.cpp) ----
	// Turns live bullets into one pickup volley per call (split by the pattern
	// limit): they leave their volleys, burst out, are pulled to `target` (a
	// Node2D, a Vector2, a group name = nearest member per bullet, or null =
	// the mouse) and are collected on arrival (signal pickup_collected). Not
	// structural: allowed from physics handlers, refused while a sweep runs
	// (use the deferred twin there). Bad input converts nothing.
	Array convert_all_bullets_to_pickups(const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask = 0);
	Array convert_bullets_in_circle_to_pickups(const Vector2 &center, real_t radius, const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask = 0);
	Array convert_bullets_in_rect_to_pickups(const Rect2 &rect, const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask = 0);
	void convert_all_bullets_to_pickups_deferred(const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask = 0);
	// Pickups without bullets (a chest, a dead enemy): the ones a conversion of
	// bullets with these poses and this velocity would give.
	Array spawn_pickups(const Ref<BulletPickupData2D> &pickup, const TypedArray<Transform2D> &transforms, const Variant &target, const Vector2 &velocity = Vector2());
	// Pickups nobody pulls yet. An empty group: all of them.
	int get_lying_pickup_count(const StringName &merge_group = StringName()) const;
	TypedArray<Dictionary> get_lying_pickups_in_circle(const Vector2 &center, real_t radius, const StringName &merge_group = StringName()) const;
	// More than `most` lie: the farthest from `target` become one pickup worth
	// as much as they were, so that `most - room` are left. Null: nothing merged.
	BulletVolley2D *merge_lying_pickups(const StringName &merge_group, int64_t most, const Ref<BulletPickupData2D> &into, const Variant &target, int64_t room = 0, const Callable &combine = Callable());
	void spawn_pickups_deferred(const Ref<BulletPickupData2D> &pickup, const TypedArray<Transform2D> &transforms, const Variant &target, const Vector2 &velocity = Vector2());
	// Pre-warms the pool for pickup volleys of `bullet_count` bullets
	// (instance_count volleys, like populate_bullets_pool). The pool is keyed
	// by bullet count, so a game that converts waves of a known size can
	// build them at load time. Structural (idle frames only).
	void populate_pickup_pool(const Ref<BulletPickupData2D> &pickup, int bullet_count, int instance_count);
	void populate_pickup_pool_deferred(const Ref<BulletPickupData2D> &pickup, int bullet_count, int instance_count);
	struct PickupSelection {
		enum Kind { ALL,
			OWNER,
			CIRCLE,
			RECT,
			VOLLEY,
			PICKED };
		Kind kind = ALL;
		uint64_t owner_spawner_id = 0;
		Vector2 center;
		real_t radius = 0.0;
		Rect2 rect;
		BulletVolley2D *volley = nullptr; // VOLLEY: used immediately, never kept
		const PackedInt32Array *indexes = nullptr; // VOLLEY: empty = every live bullet
		std::vector<std::pair<BulletVolley2D *, std::vector<int>>> picked; // PICKED: used immediately, never kept
		int64_t can_hit_mask = 0; // ALL / CIRCLE / RECT: only volleys whose collision_mask shares a bit (0 = all)
	};
	struct PickupTarget;
	struct PickupRun;
	struct PickupBatch;
	bool resolve_pickup_target(const String &fn, const char *tail, const Variant &target, PickupTarget &out) const;
	Array convert_to_pickups_impl(const char *function_name, const Ref<BulletPickupData2D> &pickup, const Variant &target, const PickupSelection &selection, int *r_converted = nullptr);
	int count_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask = 0) const;
	// can_hit_mask of the area calls: 0 = everything, else what a collision_mask
	// must share a bit with (bullets and lasers alike). Checked once per call.
	static bool can_hit_mask_valid(const String &function_name, int64_t can_hit_mask, const char *tail = ".");
	static bool can_hit(int64_t can_hit_mask, int64_t collision_mask) { return can_hit_mask == 0 || (collision_mask & can_hit_mask) != 0; }

	void free_disabled_bullets(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());

	// OBJECT POOLING RELATED

	// Pre-creates disabled volleys for one exact pool bucket.
	// The key is required and must match the bucket derived from spawn_data
	// (key.amount_bullets must equal spawn_data.transforms.size(), plus effective shape).
	// instance_count = how many volleys to pre-create in that bucket. Mismatch aborts.
	void populate_bullets_pool(const Ref<VolleyPoolKey2D> &key, const Ref<BulletVolleyData2D> &spawn_data, int instance_count);

	// Frees pooled (disabled) volleys. Null key frees every bucket, an exact key only that bucket.
	void free_bullets_pool(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());

	// Populates the bullet attachments pool. The packed scene has to contain a BulletAttachment2D.
	// Pooling is keyed by the scene itself (see BulletAttachmentObjectPool2D::make_pooling_key_for_scene),
	// so every loader of the same scene shares one bucket - no ids needed.
	void populate_attachments_pool(const Ref<PackedScene> attachment_scene, int amount_instances);

	// Frees the whole bullet attachments pool.
	void free_attachments_pool();

	// Frees only the pooled attachments that came from the given scene.
	void free_attachments_pool_for_scene(const Ref<PackedScene> &attachment_scene);

	// ---- Deferred structural wrappers (safe from any callback) ----
	// Structural ops reject inside physics frames / sweeps (see
	// reject_when_iterating). These validate cheaply now and run the real op
	// deferred, so collision / lifetime / timer / spawner-signal handlers can
	// call them without call_deferred boilerplate. No-ops with an error when
	// the factory is tearing down.
	void reset_deferred(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());
	void free_active_bullets_deferred(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());
	void clear_active_bullets_deferred(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>(), int64_t can_hit_mask = 0);
	void free_disabled_bullets_deferred(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());
	void free_bullets_pool_deferred(const Ref<VolleyPoolKey2D> &key = Ref<VolleyPoolKey2D>());
	void populate_bullets_pool_deferred(const Ref<VolleyPoolKey2D> &key, const Ref<BulletVolleyData2D> &spawn_data, int instance_count);
	void free_attachments_pool_deferred();
	void populate_attachments_pool_deferred(const Ref<PackedScene> &attachment_scene, int amount_instances);
	void free_attachments_pool_for_scene_deferred(const Ref<PackedScene> &attachment_scene);
	// Safe single-volley free from any callback. Never calls free()/force_delete
	// synchronously; uses queue_free() which is always safe mid-sweep.
	// Use this instead of free() on a volley inside signal handlers.
	void free_volley_deferred(Node *volley);

	// Runs queued *_deferred structural calls on the next idle frame (see
	// queue_structural_call in the .cpp). Bound for the not-in-tree fallback.
	void _flush_structural_calls();

	// Starts the factory now when it is used before its READY notification
	// (a spawn from a script _ready, which runs first). Called lazily from
	// every spawn/populate entry via validate_spawn_request(). Returns is_ready.
	bool ensure_factory_initialized();

	//

	// BULLET ATTACHMENT RELATED

	// Holds all disabled BulletAttachment2D
	BulletAttachmentObjectPool2D bullet_attachments_pool;

	// Contains all BulletAttachment2D in the scene tree. Like every helper
	// child below, an ordinary node a script may free: read through get()
	// (heal_owned_children() recreates it).
	OwnedNode2D<Node> bullet_attachments_container;

	//

	// SPRITE EFFECT (ONE-SHOT) MANAGER
	//
	// Fire-and-forget visuals (spawn flashes, hit sparks, destroy/bounce
	// effects) render here so they outlive their volley: a destroy
	// explosion keeps playing after its bullet (and volley) is pooled.
	// One bake per (volley, layer) with per-frame shard nodes (children of
	// the container below); slots form a ring per bake, oldest recycled.
	// Trail layers never register here (they follow bullets on the volley
	// itself). Bakes die on volley teardown, data reseed, manual clear, or
	// factory reset - never on pool push, so in-flight effects survive it.
	struct FXOneShotSlot {
		bool active = false;
		Transform2D fixed;
		Vector2 place; // where it was thrown, before the layer's own offset
		float y_sort_offset = 0.0f;
		double birth = 0.0;
		// Sweep the slot fired in: the sweep's delta covers time BEFORE the
		// birth, so the birth sweep must not age the newborn (it already shows
		// frame zero). Fires on the tick path (before this sweep's aging ran)
		// additionally rebase birth forward by the sweep's delta at the next
		// aging: without it the clock still advances under the newborn and the
		// effect dies one sweep early. Fires after this sweep's aging (timers,
		// idle code) need no rebase: the next delta is fully post-birth.
		uint64_t birth_sweep = 0;
		bool birth_needs_rebase = false;
		double duration = 0.0;
		double start_age = 0.0;
		int last_shard = -1;
		// Last written instance tint (multimesh color readback is as
		// unreliable headless as transform readback: debug reads this).
		Color tint = Color(1, 1, 1, 1);
		// This play's own tint (spawn_layer_effect): the ramp and the fades
		// multiply it.
		Color modulate = Color(1, 1, 1, 1);
		// The spin (radians) the shown pose adds to `fixed`.
		float spin = 0.0f;
		// Last written rotation in radians (base pose plus spin at the
		// slot's age): debug mirror for spin verification.
		float last_angle = 0.0f;
		// The shards those two writes went to (debug: they must be the one
		// the slot shows, last_shard).
		int tint_shard = -1;
		int angle_shard = -1;
	};
	struct FXOneShotBake {
		// Move-only (it owns its shards' canvas items).
		FXOneShotBake() = default;
		FXOneShotBake(const FXOneShotBake &) = delete;
		FXOneShotBake &operator=(const FXOneShotBake &) = delete;
		FXOneShotBake(FXOneShotBake &&) = default;
		FXOneShotBake &operator=(FXOneShotBake &&) = default;
		uint64_t volley_id = 0;
		int layer_index = -1;
		Ref<EffectLayerData2D> layer;
		// Layer content generation at bake time; a mismatch means the user
		// edited the layer since (manual hatch path re-bakes on it).
		uint64_t layer_version = 0;
		// The baked animation (frames, seconds, end boundaries, total).
		SpriteAnim2D anim;
		// The shards (canvas items, core/fx_shard2d.hpp): owned here.
		std::vector<std::unique_ptr<FXShard2D>> shards;
		// Parallel to shards: each shard's MultiMesh, cached so the per-slot
		// writes every frame read a raw pointer (no Ref churn).
		std::vector<Ref<MultiMesh>> shard_multimeshes;
		std::vector<FXOneShotSlot> slots;
		int ring_cursor = 0;
		int active_count = 0;

		// A shard whose owner node a script freed (the effects container):
		// cold paths only (one ObjectDB lookup each).
		bool any_shard_lost() const {
			for (const std::unique_ptr<FXShard2D> &shard : shards) {
				if (shard == nullptr || shard->lost()) {
					return true;
				}
			}
			return false;
		}
		// Appends a shard and caches its MultiMesh.
		void add_shard(std::unique_ptr<FXShard2D> shard) {
			shard_multimeshes.push_back(shard != nullptr ? shard->get_multimesh() : Ref<MultiMesh>());
			shards.push_back(std::move(shard));
		}
		// Raw pointer on purpose (no Ref churn on the per-slot path); the
		// shard keeps its MultiMesh, so the pointer stays valid.
		_ALWAYS_INLINE_ MultiMesh *shard_multimesh(int shard_index) const {
			if (shard_index >= 0 && shard_index < (int)shard_multimeshes.size() && shard_multimeshes[shard_index].is_valid()) {
				return shard_multimeshes[shard_index].ptr();
			}
			const FXShard2D *shard = shards[shard_index].get();
			return shard != nullptr ? shard->multimesh.ptr() : nullptr;
		}
	};

	std::vector<FXOneShotBake> fx_bakes;
	// Manual-hatch bakes (spawn_layer_effect): owned by the factory itself,
	// keyed separately so volley teardown never touches them. One bake per
	// distinct layer so mixed manual effects coexist instead of rebaking
	// each other away; every size and tint of a layer shares its bake.
	std::vector<FXOneShotBake> fx_manual_bakes;
	// spawn_layer_effect's body; `caller` names the hatch in its errors.
	int fx_spawn_manual(const Ref<EffectLayerData2D> &layer, const Transform2D &at, const char *caller, bool *r_unplayable = nullptr, float scale = 1.0f, const Color &modulate = Color(1, 1, 1, 1), double y_sort_offset = 0.0);
	// Fires into a manual bake, growing its ring first when it is full.
	int fx_fire_manual(FXOneShotBake &bake, const Transform2D &at, float scale, const Color &modulate, double y_sort_offset);
	void fx_grow_manual_ring(FXOneShotBake &bake);
	// Laser effect layers that could not play, by instance id: the bake
	// version that failed (fx_play_laser_effect tries again after an edit).
	std::unordered_map<uint64_t, uint64_t> fx_failed_laser_layers;
	double fx_clock = 0.0;
	// Sweep of the last age_fx_effects run, and the delta it advanced with:
	// newborn slots fired before this sweep's aging rebase their birth by it.
	uint64_t fx_aged_sweep = 0;
	double fx_last_delta = 0.0;
	// Reusable per-tick scratch for the shard-occupancy pass in age_fx_bake:
	// allocating it fresh per bake per tick was heap churn on every physics
	// frame. Sized per use via assign (no preservation needed).
	std::vector<int> fx_occupancy_scratch;

	// Structural calls queued by the *_deferred wrappers, flushed together on
	// the next SceneTree process_frame (idle, outside the physics step).
	// Plain C++ calls, never method-name Callables: Object::callp locks the
	// target for the call, so a free() of this factory from user code inside
	// a deferred reset would be refused (unlike the same reset called
	// directly); the flush checks liveness after each call instead.
	std::vector<std::function<void()>> pending_structural_calls;
	bool structural_flush_connected = false;
	void queue_structural_call(std::function<void()> call);

	// Textures made from SpriteFrames frames (sprite/frame_texture_cache2d.hpp),
	// shared by this factory's volleys, effect layers and lasers. A full
	// reset() clears it so edited art re-bakes.
	FrameTextureCache2D frame_cache;

	// Contains all one-shot effect shard nodes in the scene tree.
	OwnedNode2D<Node2D> sprite_effects_container;

	// Shared shard helpers (volleys reuse these for trail shards): per-frame
	// canvas item (under `parent`) drawing one baked texture, sized from
	// that texture. with_colors enables the per-instance color array (ramp
	// sampling needs it); instances start white so untinted layers render
	// untouched.
	static Vector2 fx_quad_size_for_texture(const Ref<Texture2D> &tex);
	static std::unique_ptr<FXShard2D> fx_create_shard(CanvasItem *parent, const Ref<Texture2D> &tex, const Vector2 &quad_size, const Ref<Material> &mat, const Color &col, int z, bool z_rel, int vis, int light, int instance_count, bool with_colors, bool fill = true); // fill = false: the caller gives the whole buffer before it shows the shard

	void fx_ensure_effects_container();
	// Frees one bake's shard nodes (zeroed first so this frame never renders
	// stale) and drops the record.
	void fx_erase_bake(FXOneShotBake &bake);
	// Erases every bake of one volley, optionally a single layer index
	// (-1 erases all of the volley's layers).
	void fx_unregister_volley_bake(uint64_t volley_id, int layer_index);
	// Registers (or re-registers) one one-shot layer bake for a volley.
	// amount_bullets sizes the ring when the layer leaves max_instances on
	// auto (0). False when the layer is inert (disabled, trail trigger,
	// null, frames missing, zero playable time): warn-once happens inside.
	bool fx_register_volley_bake(uint64_t volley_id, int layer_index, const Ref<EffectLayerData2D> &layer, int amount_bullets);
	// Every one-shot bake of `volley_id` still has its shard nodes (a script
	// may free them, or the whole effects container). Cold: a reuse check.
	bool fx_volley_bakes_intact(uint64_t volley_id) const;
	// Erases every bake of one volley (teardown, data reseed). In-flight
	// visuals of that volley stop; other volleys are untouched.
	void fx_unregister_volley(uint64_t volley_id);
	// Erases every bake (factory reset/teardown).
	void fx_unregister_all_bakes();
	// Fires one slot of a registered bake at a global pose. Silent no-op
	// when the bake is missing (volley reseeded without effects).
	void fx_fire(uint64_t volley_id, int layer_index, const Transform2D &at, double y_sort_offset);
	// Ages every active slot (called from _physics_process, so pausing the
	// factory freezes effects exactly like bullets).
	void age_fx_effects(double delta);
	// Single-bake aging shared by the volley bakes and the manual bake.
	void age_fx_bake(FXOneShotBake &bake);
	// Shared fire path for volley triggers and the manual hatch.
	int fx_fire_into_bake(FXOneShotBake &bake, const Transform2D &at, float scale, const Color &modulate, double y_sort_offset);
	int get_active_effect_count() const;
	// Manual one-shot hatch: plays any layer once at a pose, owned by the
	// factory (survives volleys). Returns the slot index, or -1 when inert.
	int spawn_layer_effect(const Ref<EffectLayerData2D> &layer, const Transform2D &at, double scale = 1.0, const Color &modulate = Color(1, 1, 1, 1));

	// ---- Looks (factory/bullet_factory2d_look.cpp) ----
	double get_look_detail() const { return look_detail; }
	void set_look_detail(double value);
	double look_detail = 1.0;
	std::unique_ptr<LookRenderer2D> looks; // made with the first look
	// Hears what a script changed in place in a look or burst (its `changed`
	// handlers run now, and only now). False: that ended the factory. Comes
	// first in everything that dresses bullets, so nothing half built is ever
	// in front of user code.
	bool look_listen(const Ref<BulletLook2D> &look);
	bool look_listen(const std::function<void()> &refresh);
	// The look as this factory draws it (no user code).
	std::shared_ptr<LookStage2D> look_stage_for(const Ref<BulletLook2D> &look, double art);
	LookRenderer2D &look_renderer();
	bool look_add_ghost(LookGhosts2D &ghosts, const LookGhost2D &ghost, const Resource &named); // `named`: see debugger_first_draw; runs no user code
	double look_step_sec() const; // the bullet world's last tick
	void look_paths_changed();
	void look_upload_paths();
	bool paths_upload_queued = false;
	bool play_burst(const Ref<LookBurst2D> &burst, const Vector2 &position, double rotation = 0.0, const Vector2 &size = Vector2(32, 32), const Vector2 &velocity = Vector2(), const Color &color = Color(1, 1, 1, 1), int z_index = 0);
	// play_burst after its checks (user code inside).
	bool throw_burst(const Ref<LookBurst2D> &burst, const Transform2D &pose, const Vector2 &size, const Vector2 &velocity, const Color &color, int z_index, double y_sort_offset);
	bool look_sweep_begins(double delta, const bool &alive); // false: the sweep stops
	void look_sweep_ends();
	void drop_looks();
	Dictionary debug_get_look_stats() const;

	// ---- Combat (factory/bullet_factory2d_combat.cpp) ----
	// The factory a node's bullets world has (null without one); `r_known_id`
	// is its cache.
	static BulletFactory2D *find_for(const CanvasItem &node, uint64_t &r_known_id);
	// An explosion where nobody else plays it. collision_mask 0: whoever is
	// near, unless the explosion names layers itself.
	bool explode(const Ref<BulletExplosion2D> &explosion, const Vector2 &position, double rotation = 0.0, double scale = 1.0, const Color &color = Color(1, 1, 1, 1), int64_t collision_mask = 0, const Variant &source = Variant(), const Variant &custom_data = Variant());
	// explode after its checks: draws it now (user code: resource signals),
	// the rest of it comes with the next sweep.
	bool set_off(const ExplosionCall2D &call);
	// While an explosion does its work (in `exploded`, `explosion_hit` and
	// whatever its damage calls): who set it off and what it carries. Null
	// outside of it.
	Object *get_explosion_source() const;
	Variant get_explosion_custom_data() const { return exploding != nullptr ? exploding->custom_data : Variant(); }
	// The hurtboxes somebody could hit within `radius` (to the nearest point of
	// their shapes), nearest first; collision_mask 0: on any layer. Plain math
	// over the living ones, no physics query: a new or moved one counts at once.
	TypedArray<BulletHurtbox2D> get_hurtboxes_in_circle(const Vector2 &center, double radius, int64_t collision_mask = 0) const;
	// `except`: this one, or whoever has it below, is left out.
	BulletHurtbox2D *get_nearest_hurtbox(const Vector2 &position, int64_t collision_mask = 0, double max_distance = INFINITY, const Variant &except = Variant()) const;
	void play_sound_later(const Ref<BulletSoundData2D> &sound, const Vector2 &position, double delay_sec, float volume_offset_db = 0.0f, const SoundListenerSpec2D &listener = SoundListenerSpec2D(), int volley_amount = 1);
	// A status for any node that draws. A BulletHurtbox2D takes it itself;
	// another node looks the part and slows the guns below it, its damage
	// comes as status_damage.
	bool give_status(const Variant &target, const Ref<BulletStatus2D> &status, double duration_sec = -1.0, double strength = 1.0, const Variant &source = Variant());
	int give_status_in_circle(const Vector2 &center, real_t radius, const Ref<BulletStatus2D> &status, int64_t can_hit_mask = 0, double duration_sec = -1.0, double strength = 1.0, const Variant &source = Variant());
	bool clear_status(const Variant &target, const StringName &status_name); // empty: all
	TypedArray<BulletStatus2D> get_statuses(const Variant &target) const;
	// Shakes the viewport's Camera2D.
	bool shake_camera(double strength_px, double duration_sec);
	double get_camera_shake_scale() const { return camera_shake_scale; }
	void set_camera_shake_scale(double value);
	Dictionary debug_get_combat_stats() const;
	struct BlastTarget2D {
		uint64_t id = 0;
		double away = 0.0; // px from the middle to its nearest shape
	};
	// Every body and every area that can be hit within `radius`, nearest first.
	std::vector<BlastTarget2D> find_targets_in_circle(const Vector2 &center, double radius, uint32_t mask);

	Vector2 crowd_motion(const BulletActor2D &actor, const Vector2 &motion, double delta);

private:
	struct CrowdMember {
		uint64_t id;
		Vector2 position;
		double radius;
		Vector2 push{};
		Vector2 change{};
		double travel = 0;
		double weight = 0;
		size_t cell = SIZE_MAX;
		int x = 0, y = 0;
		size_t next = SIZE_MAX;
		bool expanded = false;
	};
	struct CrowdContact {
		size_t i, j;
		Vector2 normal;
		double depth, share_a, share_b;
	};
	struct CrowdCell {
		int x, y;
		size_t next, first, count;
		Vector2 center;
	};
	std::vector<CrowdCell> crowd_cells;
	std::vector<CrowdContact> crowd_contacts;
	std::vector<CrowdMember> crowd;
	std::vector<size_t> crowd_heads;
	uint64_t crowd_frame = UINT64_MAX;
	void prepare_crowd();
	void expand_packed_cells(double width);
	void relax_contacts(int passes);

	static constexpr int MAX_BLAST_HITS = 64; // per query: more are asked again
	struct WornStatuses2D {
		uint64_t node_id = 0;
		std::unique_ptr<StatusCarrier2D> carrier;
	};
	struct CombatStats2D {
		int explosions = 0;
		int targets_hit = 0;
	};
	CombatQueue2D combat;
	const ExplosionCall2D *exploding = nullptr; // the one that does its work right now
	struct NearHurtbox2D {
		BulletHurtbox2D *hurtbox = nullptr;
		double away = 0.0; // px to its nearest shape
		double middle = 0.0; // px to where it stands: who comes first on a tie
		uint64_t id = 0;
		bool operator<(const NearHurtbox2D &other) const { return away != other.away ? away < other.away : (middle != other.middle ? middle < other.middle : id < other.id); }
	};
	mutable std::vector<NearHurtbox2D> near_hurtboxes; // scratch
	// Calls `take` for each that can be hit within `reach` (which it may shrink).
	template <typename F>
	void each_hurtbox_near(const Vector2 &at, uint32_t mask, double &reach, const F &take) const;
	std::vector<WornStatuses2D> worn_statuses;
	CombatStats2D combat_stats;
	CameraShake2D camera_shake;
	double camera_shake_scale = 1.0;
	// False: the sweep stops (user code ended the factory).
	bool flush_combat(double delta, const bool &alive);
	bool explode_now(const ExplosionCall2D &call, const bool &alive);
	void push_bullets(const Vector2 &center, double radius, double speed, int64_t can_hit_mask);
	// Single circle picker for give_status_in_circle and BulletExplosion2D.BULLETS_GET_STATUSES.
	int give_statuses_in_circle_picked(const Vector2 &center, real_t radius, std::vector<Ref<BulletStatus2D>> &to_give, int64_t can_hit_mask, double duration_sec, double strength, uint64_t source_id, const bool *alive);
	// Drops local Ref<BulletStatus2D> holders under the factory's emit_guard so
	// a last Ref's scripted NOTIFICATION_PREDELETE never frees this factory mid-sweep.
	struct GuardedStatusDrop2D {
		BulletFactory2D *factory = nullptr;
		std::shared_ptr<bool> life;
		std::vector<Ref<BulletStatus2D>> *vec = nullptr;
		Ref<BulletStatus2D> *one = nullptr;
		~GuardedStatusDrop2D() {
			auto drop = [&]() {
				if (vec != nullptr) {
					vec->clear();
				}
				if (one != nullptr) {
					one->unref();
				}
			};
			if (factory != nullptr && life != nullptr && *life) {
				guarded_user_call2d(factory, factory->emit_guard, drop);
			} else {
				drop();
			}
		}
		GuardedStatusDrop2D(const GuardedStatusDrop2D &) = delete;
		GuardedStatusDrop2D &operator=(const GuardedStatusDrop2D &) = delete;
	};
	bool tick_worn_statuses(double delta, const bool &alive);
	WornStatuses2D *worn_by(uint64_t node_id);
	static void strip(WornStatuses2D &worn);
	void drop_combat();
	void advance_camera_shake();

public:
	// ---- Warm-up (factory/bullet_factory2d_warm_up.cpp) ----
	DrawWarmUp2D draw_warm_up;
	std::set<std::pair<uint64_t, uint64_t>> warmed_frames; // SpriteFrames, animation and whiteness
	std::set<uint64_t> warmed_gifts; // what warm_up_new has seen
	std::array<bool, (size_t)DrawnAs2D::KINDS> warmed_flash = {}; // the shader of a hurt flash, per kind of body
	// A status and a body may arrive in either order. Remember ids, never the game's resources.
	std::map<DrawnAs2D, uint64_t> status_bodies;
	std::set<uint64_t> warmed_surfaces;
	uint64_t warmed_picture = 0; // the one of them that grows, see LookLibrary2D::status_shader
	void warm_up_surface(const Ref<Shader> &shader, bool at_once);
	void warm_up_body(DrawnAs2D body, const Ref<Mesh> &mesh, bool flash);
	// Makes ready what the first bullets or beams of `resource` need, so the
	// game does not stutter at their first shot. The spawners do it themselves.
	bool warm_up(const Ref<Resource> &resource);
	// User code inside; false: that ended the factory. `at_once`: see DrawWarmUp2D.
	bool warm_up_all(const WarmUpList2D &list, bool at_once);
	// What nodes give or leave behind (statuses, explosions): each resource once
	// until a reset. User code inside: the asking node may be gone after it.
	void warm_up_new(const std::vector<Ref<Resource>> &resources);
	int debug_get_warm_up_asked() const { return (int)warmed_gifts.size(); }
	// While a level begins its spawners come in all together: one long frame
	// is better there than many.
	bool level_begins() const { return sweep_counter < 10; }
	void step_draw_warm_up();
	int debug_get_warm_up_draws() const { return draw_warm_up.count(); }
	// The laser effect hatch (LaserVolley2D::fire_event): plays `layer` once
	// at `at` through the same manual bakes, silently skipping a missing,
	// disabled or trail layer; a layer that cannot play reports once per edit
	// (its bake version), never once per event. False when nothing played.
	bool fx_play_laser_effect(const Ref<EffectLayerData2D> &layer, const Transform2D &at, double y_sort_offset);
	// Laser effects are queued while a laser ticks (spawning a shard adds a
	// node: SceneTree.node_added and the parent's child_entered_tree run user
	// code) and played right after that laser's tick, so a laser's event code
	// never runs user code between resolving a target and emitting it.
	struct PendingLaserEffect2D {
		Ref<EffectLayerData2D> layer;
		Ref<LookBurst2D> burst;
		double burst_size = 32.0;
		Color burst_color = Color(1, 1, 1, 1);
		int z_index = 0;
		Transform2D at;
		int event = 0;
		uint64_t laser_id = 0;
		int life_id = 0;
		int beam = 0;
		double y_sort_offset = 0.0;
	};
	std::vector<PendingLaserEffect2D> pending_laser_effects;
	double laser_clock_sec = 0.0;
	double laser_clock_step = 0.0;
	void queue_laser_effect(PendingLaserEffect2D &&effect) { pending_laser_effects.push_back(std::move(effect)); }
	// The time LaserBodyLook2D's pictures show: bullet time, going on while any
	// laser is in the world. `fraction`: between the last sweep and this one.
	double laser_picture_sec(double fraction) const { return laser_clock_sec - (1.0 - Math::clamp(fraction, 0.0, 1.0)) * laser_clock_step; }
	// Plays the queued laser effects (user code inside). False: this factory
	// was freed by it.
	bool flush_laser_effects();
	// The laser effect log rows ({trigger, laser, life, beam, position,
	// frame}, volley 0 and bullet -1) share the effect log.
	void debug_log_laser_effect(int trigger, uint64_t laser_id, int life_id, int beam_index, const Vector2 &position);
	// Stops every active visual (volley bakes keep their configs, the manual
	// bake is dropped entirely).
	void clear_sprite_effects();
	Dictionary debug_get_effect_state() const;
	// The frame cache's counters: {entries, builds, hits, sheet_reads, unreadable}.
	Dictionary debug_get_frame_cache_stats() const { return frame_cache.debug_stats(); }
	// What a mesh draw shows for `texture` (whiten: its whitened copy), through
	// the frame cache. Null when its pixels cannot be read.
	Ref<Texture2D> debug_read_frame(const Ref<Texture2D> &texture, bool whiten);
	// Trigger log for tests: every volley one-shot trigger that actually
	// fired (layer matched) is recorded as {trigger, volley, life, bullet,
	// position, frame} while enabled. Off by default: one bool check per
	// fire. Bounded (oldest dropped past 4096 entries).
	bool debug_effect_log_enabled = false;
	Array debug_effect_log;
	void debug_set_effect_log_enabled(bool enabled);
	Array debug_get_effect_log() const { return debug_effect_log.duplicate(); }
	void debug_clear_effect_log() { debug_effect_log.clear(); }
	void debug_log_effect(int trigger, uint64_t volley_id, int life_id, int bullet_index, const Vector2 &position);
	// Bullet event log for tests (the feature-mix ledger): every bullet state
	// change of every volley while enabled, as {kind, cause, volley, life,
	// bullet, epoch, frame}. kind "life": a new active life enabled every
	// bullet (bullet = amount, cause and epoch unused); "wake": enable_bullet;
	// "disable": cause hit, lifetime, despawn, clear, split, split_manual (a
	// manual split, leaving like a clear), pickup, collect or manual (a
	// script's disable_bullet). Off by default: one bool check
	// per state change. Bounded: past 65536 entries the oldest are dropped
	// and counted (debug_get_bullet_event_log_dropped).
	bool debug_bullet_event_log_enabled = false;
	Array debug_bullet_event_log;
	int64_t debug_bullet_event_log_dropped = 0;
	void debug_set_bullet_event_log_enabled(bool enabled);
	Array debug_get_bullet_event_log() const { return debug_bullet_event_log.duplicate(); }
	void debug_clear_bullet_event_log() { debug_bullet_event_log.clear(); }
	int64_t debug_get_bullet_event_log_dropped() const { return debug_bullet_event_log_dropped; }
	void debug_log_bullet_event(const char *kind, const char *cause, uint64_t volley_id, int life_id, int bullet_index, uint64_t epoch);

	//

	// PHYSICS INTERPOLATION
	//
	// Bullets are drawn between their last two physics poses each rendered
	// frame (smooth on high-refresh displays). SERIALIZED ids: never renumber.
	enum PhysicsInterpolation : int {
		INTERPOLATION_OFF = 0,
		INTERPOLATION_ON = 1,
		// Follows SceneTree.physics_interpolation (the project setting, or a
		// script toggling it at runtime): checked every physics frame.
		INTERPOLATION_FOLLOW_PROJECT = 2
	};
	PhysicsInterpolation physics_interpolation = INTERPOLATION_FOLLOW_PROJECT;
	// Whether a volley reused from the pool moves in front of its siblings, as
	// a new one is (Godot renumbers every volley node for it, every frame).
	bool newest_volleys_on_top = true;
	bool get_newest_volleys_on_top() const { return newest_volleys_on_top; }
	void set_newest_volleys_on_top(bool value) { newest_volleys_on_top = value; }

	// ---- Y-Sorting (bullet_factory2d_ysort.cpp) ----
	// Bullets drawn among the children of a y-sorted node, in rows
	// (ysort/y_sort_stage2d.hpp). Off, a volley tests one flag per upload.
	bool y_sort_bullets = false;
	NodePath y_sort_root; // empty: the nearest node above that sorts
	double y_sort_step = 8.0; // px per row
	bool get_y_sort_bullets() const { return y_sort_bullets; }
	void set_y_sort_bullets(bool value);
	NodePath get_y_sort_root() const { return y_sort_root; }
	void set_y_sort_root(const NodePath &value);
	double get_y_sort_step() const { return y_sort_step; }
	void set_y_sort_step(double value);
	Dictionary debug_get_y_sort_stats();
	TypedArray<Dictionary> debug_get_y_sort_rows();
	bool is_y_sorting = false; // switched on, and there is a node to sort in
	uint64_t y_sort_root_id = 0;
	bool y_sort_changed = false; // the rows are older than the bullets
	bool y_sort_warned = false;
	Transform2D y_sort_drawn_from; // where the sorted node stood
	uint64_t y_sort_drawings = 0;
	void y_sort_before_frame();
	// ---- Colors in an HDR 2D viewport (bullet_factory2d_colors.cpp) ----
	bool linear_colors = false; // what a MultiMesh of ours is told now
	void follow_color_space();
	std::unique_ptr<YSortStage2D> y_sort_stage;
	CanvasItem *find_y_sort_root();
	CanvasItem *live_y_sort_root() const;
	void follow_y_sort_root();
	void warn_without_y_sort_root();
	void touch_y_sort();
	void draw_y_sorted();
	void draw_y_sorted_effects(const FXOneShotBake &bake, const Color &tint, const TextureSettings2D &settings);
	std::vector<float> y_sort_effect_floats; // scratch
	std::vector<float> y_sort_effect_places;
	std::vector<float> y_sort_effect_offsets;
	std::vector<int> y_sort_effect_slots;
	void drop_y_sort();
	void drop_y_sort_stage();
	std::vector<YSortLook2D> y_sort_farewells;
	void keep_y_sort_farewells();
	void say_y_sort_farewells();
	// The effective state the volleys read (hot paths): physics_interpolation
	// resolved by resolve_physics_interpolation().
	bool use_physics_interpolation = false;
	double last_drawn_fraction = 1.0; // of the last render pass
	PhysicsInterpolation get_physics_interpolation() const { return physics_interpolation; }
	void set_physics_interpolation(PhysicsInterpolation value);
	bool is_physics_interpolation_active() const { return use_physics_interpolation; }
	// How far between the last two ticks bullets are drawn in this frame. The
	// render pass sleeps while the factory or the tree is paused: the picture
	// keeps the fraction of its last pass.
	double get_drawn_fraction() const;
	// Applies the mode now when allowed (ready, not busy, not tearing down;
	// otherwise the next physics frame does), seeding the previous poses when
	// it turns on and waking or sleeping the render pass.
	void resolve_physics_interpolation();
	bool godot_interpolation_enabled() const;

	//

	// OTHER

	// The physics space where the bullet multimeshes are interacting with the world
	RID physics_space;
	// The space came from the factory's World2D (not set_physics_space): a
	// factory moved into another world follows it, and every volley's area
	// moves at the next sweep start (outside the physics query flush).
	bool physics_space_from_world = false;
	bool physics_space_moved = false;
	void follow_world_physics_space();
	RID get_physics_space() const;
	void set_physics_space(RID new_space_rid);

	void teleport_shift_all_bullets(const Vector2 &shift_amount);

	// True once NOTIFICATION_PREDELETE started. Teardown paths use this to avoid
	// touching half-destroyed state (e.g. re-pooling attachments into a dying pool).
	bool get_is_tearing_down() const { return is_tearing_down; }
	// See alive_flag: copy it before user code runs, test it after.
	std::shared_ptr<bool> life_token() const { return alive_flag; }
	// Watches this factory across user code: died() turns true once user code
	// freed it after the watch began. A watch begun during teardown never
	// trips (the teardown frame owns the factory until it returns).
	// died(): the factory was deleted during the operation, or freed inside
	// user code (refused and queued: the runtime model) or queue_freed during
	// it. The life flag is read first: a deleted factory is never touched.
	struct LifeWatch {
		std::shared_ptr<bool> life;
		const Node *owner = nullptr;
		bool started_alive = false;
		bool started_queued = false;
		LifeWatch(const std::shared_ptr<bool> &p_life, const Node *p_owner) :
				life(p_life), owner(p_owner), started_alive(*p_life), started_queued(p_owner->is_queued_for_deletion()) {}
		bool died() const { return started_alive && (!*life || (!started_queued && owner->is_queued_for_deletion())); }
	};
	LifeWatch watch_life() const { return LifeWatch(alive_flag, this); }
	size_t spawn_pickup_batch(const Ref<BulletPickupData2D> &pickup, const PickupBatch &batch, const PickupTarget &target, const LifeWatch &watch, Array &r_volleys);
	// A volley and its instance id read while it was alive (see the sweep
	// snapshot below): validated through ObjectDB after user code ran.
	struct VolleyIterationEntry {
		uint64_t id = 0;
		BulletVolley2D *volley = nullptr;
	};

	// Volleys whose shape / monitorable writes landed inside the physics
	// server's query flush (core/physics_flush2d.hpp): applied at the start
	// of the next sweep, or by a deferred call (a paused factory does not
	// sweep). Both run after the flush and before the physics step.
	void queue_physics_sync(BulletVolley2D *volley);
	void flush_physics_sync();
	void on_scene_physics_frame();
	void on_scene_process_frame();
	std::vector<VolleyIterationEntry> physics_sync_queue;
	bool physics_sync_call_queued = false;

	// ---- The debugger (factory/bullet_factory2d_debugger.cpp) ----
#define PROPERTY_FIELD(name) debugger_settings.name
#define PROPERTY_TABLE "debugger/debugger_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	bool get_is_debugger_enabled() const;
	void set_is_debugger_enabled(bool value);
	int64_t get_debugger_max_providers() const { return debugger_settings.debugger_max_providers; }
	void set_debugger_max_providers(int64_t value);
	// The card of this bullet, whatever becomes of it; a null volley: of none.
	void debug_follow_bullet(const Variant &volley, int bullet_index);
	// What it draws besides the hitboxes: {marks, motion, targets, card, stats}.
	Dictionary debug_get_debugger_layers() const;
	// Whether the debugger wants to hear what happens to bullets (asked at
	// every hit: one flag).
	bool debugger_listens() const { return debugger_hears_bullets; }
	void debugger_mark(uint64_t volley_id, int bullet_index, const Hitbox2D &where, BulletMarkKind2D kind, const String &what);
	// Something draws with `material` from now on. Its first frame without a
	// warm-up becomes a hint of the debugger ("First frame using Fireball took
	// 47 ms..."). `named`: what the hint calls it. Nothing in a release build.
	// Any kind of Ref: turning one into a Ref<Material> asks the engine, and a
	// burst comes by here with every bullet.
	template <typename M>
	void debugger_first_draw(const Ref<M> &material, DrawnAs2D as, const Resource *named) {
#ifdef DEBUG_ENABLED
		if (debugger_hears_bullets) {
			debugger_note_draw(material, as, named);
		}
#endif
	}
	PackedStringArray debug_get_warm_up_hints() const;
	// A bullet leaves and its cause (see debug_log_bullet_event): for the
	// event log and the debugger. Ask bullet_leaves_heard() first.
	bool bullet_leaves_heard() const { return debugger_hears_bullets || debug_bullet_event_log_enabled; }
	void debug_bullet_leaves(const BulletVolley2D &volley, int bullet_index, uint64_t epoch, const char *cause);

	//

	// ADDITIONAL METHODS FOR DEBUGGING PURPOSES

	// Volley counts (not bullets): every tracked volley, the active ones,
	// and the pooled ones. Pool info maps each VolleyPoolKey2D bucket to
	// its pooled count.
	int debug_get_total_bullets_amount();
	int debug_get_active_volleys_amount();
	int debug_get_bullets_pool_amount();

	Dictionary debug_get_bullets_pool_info();

	int debug_get_total_attachments_amount();
	int debug_get_active_attachments_amount();
	int debug_get_attachments_pool_amount();

	Dictionary debug_get_attachments_pool_info();
	// Scenes the attachment pool remembers as validated (dead in-memory
	// scenes are forgotten).
	int debug_get_attachment_scene_memory_count() const { return bullet_attachments_pool.get_scene_memory_count(); }

	// ---- Stability / observability debug API (bound, const where possible) ----
	// Snapshot of factory lifecycle state. Keys: is_ready, is_busy,
	// is_iterating, is_tearing_down, processing, volleys_total,
	// volleys_pooled, attachments_pooled.
	Dictionary debug_get_factory_state();
	// Pool hit/miss counters for spawn reuse (pop hit vs allocate-new miss).
	// Keys: hits, misses.
	// Misses are normal on first spawn / key change; a 0% hit rate with a
	// pre-populated pool means the spawn key never matches (e.g. skip indices
	// shrank transforms after populate). Use debug_expected_pool_key() to compare.
	Dictionary debug_get_pool_hit_stats() const;
	void debug_reset_pool_stats();

	// ---- Profiling (cheap, always on) ----
	// Last completed physics tick + cumulative counters. Keys:
	//   physics_ticks, physics_tick_usec (last), peak_physics_tick_usec,
	//   render_usec (last interpolation pass, 0 when interpolation is off),
	//   volleys_ticked / bullets_ticked (last tick), collision_records_total,
	//   expired_bullets_total, spawned_bullets_total, pool_hits, pool_misses,
	//   active_bullets, active_volleys, pooled_volleys, parked_volleys, active_effects,
	//   active_attachments.
	// Counters are cumulative: sample twice and subtract for per-frame rates.
	Dictionary get_frame_stats() const;
	// Resets the peak tick time and every cumulative counter (not the pool).
	void reset_frame_stats();
	// Live bullets across every active volley (O(active volleys)).
	int get_active_bullet_count() const;
	// Registers BlastBullets2D/* custom monitors (editor Debugger -> Monitors)
	// on ready. One factory owns the monitors at a time (the first to enter
	// the tree); others skip silently. Runtime only, never in the editor.
	void set_register_performance_monitors(bool value);
	bool get_register_performance_monitors() const;
	// Non-mutating validation of spawn data. Returns {ok, error}. Never spawns,
	// never touches the pool. Use from crash-fuzz tests before spawn_*().
	static Dictionary debug_validate_spawn_data(const Ref<BulletVolleyData2D> &spawn_data);
	// Test seam: frees a Node the way an exported RELEASE game does. Godot
	// refuses free() on an object that is emitting a signal only in debug
	// builds (the lock check of Object::callp is DEBUG_ENABLED); this deletes
	// through the C++ path that skips it. Nodes only (a RefCounted would be
	// freed under its references).
	static void debug_free_like_release(Object *object);
	// True while the plugin runs user code it called (core/user_code_scope2d.hpp):
	// tests read it from every callback to prove each channel is covered.
	static bool debug_in_user_code_scope();
	// The collision debugger's meshes: {provider (volley id), visible, z_index, multimesh} each.
	Array debug_get_debugger_meshes() const;
	// THE structural table (core/structural_gate2d.hpp) as [class, method, has_deferred_twin] rows.
	static Array debug_get_structural_methods();
	// Interpolation status. Keys: factory_enabled, project_enabled_2d,
	// project_enabled_3d, mismatch (bool), hint. Mismatch = bullets look
	// steppy despite the factory flag, or vice versa.
	Dictionary debug_check_interpolation_status();
	// Live volley ids owned by a spawner (for teardown tests). Empty when none.
	PackedInt64Array debug_get_live_volley_ids(uint64_t owner_spawner_id);
	// Derives the exact pool bucket a spawn would use without spawning.
	// Returns null (with an error) when spawn_data has no transforms.
	// Compare with debug_get_bullets_pool_info() keys to diagnose 0% pool hits.
	static Ref<VolleyPoolKey2D> debug_expected_pool_key(const Ref<BulletVolleyData2D> &spawn_data);
	// Structural consistency check for tests: verifies vec/pool/sparse-set
	// agreement (no nulls, sparse ids match indexes, active ids in range,
	// pooled instances inactive). Returns {ok, error}. Never mutates.
	Dictionary debug_assert_no_dangling();
	// Runs one factory physics step with an explicit delta (hitch / zero
	// delta audits; the engine loop always steps at the fixed rate). Same
	// guards as the engine tick: false and nothing advances while the
	// factory is paused; refused (error) from inside a tick or for a
	// non-finite or negative delta.
	bool debug_advance_time(double delta);
	// Live pool bucket of one volley (for per-bucket free/reset assertions in
	// multi-spawner tests). Returns null with an error for null/outside nodes.
	Ref<VolleyPoolKey2D> debug_get_pool_bucket(BulletVolley2D *volley);

	// Live-bullet census attributed by spawner ownership. Sums
	// active_bullets_counter over every ACTIVE volley whose
	// owner_spawner_id matches.
	// Used by BulletSpawner2D's max_live_bullets fuse so the budget sees ALL
	// of a spawner's live bullets — not just the homing-tracked subset.
	// O(volleys); call sparingly (per-shot gates, not per-bullet ticks).
	int count_active_bullets_owned_by(uint64_t owner_spawner_id) const;
	// Every ACTIVE volley owned by a spawner, in factory order (census, not
	// the spawner's capped retarget list). O(volleys).
	Array get_active_volleys_owned_by(uint64_t owner_spawner_id) const;
	// Script listings. A volley is listed while it flies (not pooled, not
	// queued for deletion), a parked one (auto pooling off, every bullet out)
	// too with include_parked. `spawner` is a PatternSpawner2D (read by id) or
	// null for what the factory itself fired; a freed or wrong object lists
	// nothing with one error.
	TypedArray<BulletVolley2D> get_volleys_owned_by(const Variant &spawner, bool include_parked = false) const;
	TypedArray<LaserVolley2D> get_lasers_owned_by(const Variant &spawner) const;
	// The owner id `spawner` names (0 = the factory); false after an error.
	static bool listing_owner_id(const Variant &spawner, const char *fn, uint64_t &r_id);
	static bool volley_listed(const BulletVolley2D *volley, bool include_parked);
	int count_active_volleys_owned_by(uint64_t owner_spawner_id) const;
	// Every tracked volley (live or parked) a spawner owns.
	void collect_volleys_owned_by(uint64_t owner_spawner_id, std::vector<BulletVolley2D *> &r_volleys) const;
	// Clears every live bullet of one owner (fire_clear_effects: On Clear at
	// each pose), PARKED volleys of that owner go back to the pool. Not
	// structural: safe from handlers. Returns the bullets cleared.
	// split_cause: SPLIT_CAUSE_CLEAR lets the cleared bullets split (a
	// spawner clearing its own bullets); -1 never splits (orphan cleanup).
	int clear_bullets_owned_by(uint64_t owner_spawner_id, bool fire_clear_effects, int split_cause = SPLIT_CAUSE_CLEAR);
	// A spawner was freed: apply its orphaned_volleys policy to every volley
	// it owns (active and parked). keep_flying records the spawner path for
	// the orphan warnings; hand_to_factory makes them factory-owned.
	void apply_orphan_policy(uint64_t owner_spawner_id, int policy, const String &spawner_path);

	// ---- Graze targets (bullet_factory2d_graze.cpp, graze_detector2d.*) ----
	// The factory's graze detector: one target list per zone group, rescanned
	// at most once per physics step and only for the groups an armed volley
	// asks for (ids + positions: user code runs between the volleys of a
	// sweep, so volleys re-resolve every id). Factory volleys use it, and so
	// do spawners left at the default graze target settings (their volleys
	// share these lists). A spawner's death does not matter.
	GrazeDetector2D &get_graze_default_detector() { return graze_default_detector; }
	// Graze target lists only update while the factory runs (ready, in the
	// tree, not tearing down).
	bool graze_lists_usable() const { return is_ready && !is_tearing_down && is_inside_tree(); }
	// Factory time for graze rescans: the sum of every physics step's delta.
	double get_graze_clock() const { return graze_clock; }
	// Bumped right before the plugin hands control to user code inside a
	// sweep (every live signal / timer callback): graze target lists
	// re-validate when it moved, so a target an earlier handler freed is
	// never tested by a later volley of the same sweep. Every new emit or
	// callback site inside the tick MUST call note_user_code().
	uint64_t get_user_code_epoch() const { return user_code_epoch; }
	void note_user_code() { ++user_code_epoch; }
	void clear_graze_cache();
	// [{id, position}] exactly as the next volley tick of this sweep would
	// test them (refreshes a stale entry first).
	Array debug_get_graze_targets(const StringName &group);
	// {refreshes, events_total, cached_groups, live_detectors}.
	Dictionary debug_get_graze_stats() const;
	// Zones with more live targets than this test each bullet against the
	// targets near it in x only (default 8; 0 = always, a huge value =
	// never).
	// Process-wide, for tests and profiling. Returns the previous value.
	int debug_set_graze_slab_min_targets(int value);
	// Bumped by volleys per emitted graze event (never per bullet).
	uint64_t stats_graze_events_total = 0;

	// ---- Flocking (flock_solver2d.*, bullet_factory2d_flock.cpp) ----
	// The flock pass runs once per sweep, before any volley ticks, while at
	// least one volley holds a flock config (one integer test otherwise).
	const FlockSolver2D &get_flock_solver() const { return flock_solver; }
	// BulletVolley2D::flock_set_config is the ONLY caller (arm +1, disarm -1).
	void flock_note_armed(int delta) { flock_armed_volleys += delta; }
	// Clashes (bullet_factory2d_clash.cpp): armed volleys gate the pass.
	void clash_note_armed(int delta) { clash_armed_volleys += delta; }
	int get_clash_armed_volleys() const { return clash_armed_volleys; }
	// Contacts between bullets per clash pass at most (0 = no cap; default
	// 100000). n bullets on one spot touch n * n times: one warning, the rest of
	// that frame's are skipped.
	int get_clash_max_contacts() const { return clash_max_contacts; }
	void set_clash_max_contacts(int value);

	// Escorts (bullet_factory2d_escort.cpp): volleys whose bullets fly around
	// the bullets of another one.
	void escort_note_armed(int delta) { escort_armed_volleys += delta; }
	// Bullet statuses (bullet_volley2d_status.cpp): volleys whose bullets carry
	// at least one status.
	void status_note_armed(int delta);
	void draw_status_shells();
	void collect_status_shells(StatusShells2D &out);
	Array debug_get_status_shells();
	TypedArray<BulletVolley2D> escorts_of(const BulletVolley2D &leaders) const;
	// The last clash pass at a glance: {armed_volleys, bullets, pairs_tested,
	// contacts, full, bounces, destroyed, reports, pass_usec}.
	Dictionary debug_get_clash_stats() const;
	// The zones of the last sweep: {zones, bullets, pass_usec}.
	Dictionary debug_get_zone_stats() const;
	// Clash-aware bombs and shields: every armed bullet in the area whose
	// clash_mask holds clash.clash_layer reacts by its own response (Destroy,
	// Bounce out of the area, Report) once per call. Returns how many reacted.
	int clash_bullets_in_circle(const Vector2 &center, real_t radius, const Ref<BulletClash2D> &clash);
	int clash_bullets_in_rect(const Rect2 &rect, const Ref<BulletClash2D> &clash);
	int clash_bullets_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, const Ref<BulletClash2D> &clash);
	int get_flock_armed_volleys() const { return flock_armed_volleys; }
	// The flock an empty flock slot stands for (a spawner's Flocking group
	// with no BulletFlock2D, BulletVolley2D.flock_join(null)): one per
	// factory, made on first use with the default rules. Editing it tunes
	// every such flock of this factory.
	Ref<BulletFlock2D> get_default_flock();
	// {flocks, members, grid_members, neighbor_checks, capped_members, queried_members,
	// pass_usec} of the last pass, plus armed_volleys.
	Dictionary debug_get_flock_stats() const;

	// ---- Formations (src/formation/, bullet_factory2d_formation.cpp) ----
	// Makes this the factory whose bullets `state` holds; false while it still
	// holds bullets of another one.
	bool formation_bind(const std::shared_ptr<FormationState2D> &state);
	// Every member flies on (no signals, no user code) ...
	void formation_release_members(FormationState2D &state);
	// ... and the formation is no longer this factory's.
	void formation_unbind(FormationState2D &state);
	// Rebuilds the slot table from the live bullets: an API call reads and
	// changes what is true now, whatever happened since the last step.
	void formation_sync(FormationState2D &state);

	// ---- Zones (src/zone/, bullet_factory2d_zone.cpp) ----
	bool zone_is_here(const BulletZone2D &zone) const; // ready, in its world
	bool zone_may_take(const BulletZone2D &zone, const BulletVolley2D &volley) const;
	int zone_pulse(BulletZone2D &zone); // BulletZone2D.pulse(); user code
	int zone_count(const BulletZone2D &zone, const ZoneShape2D &shape) const;

	// ---- Splitting (split_queue2d.hpp, bullet_factory2d_split.cpp) ----
	// Volleys record the splits of dying bullets here (C++ only, no user
	// code); flush_splits spawns them once per sweep, after the timers and
	// before the sound flush. Requests recorded outside a sweep spawn on the
	// next one; reset/free_active_bullets/teardown drop them.
	void split_enqueue(SplitRequest2D &&request);
	// Children spawned per sweep at most (0 = no cap, the default). Splits
	// over the cap wait for the next sweep in order, never dropped; one
	// split larger than the cap still spawns when it comes first.
	int get_split_max_children_per_sweep() const { return split_max_children_per_sweep; }
	void set_split_max_children_per_sweep(int value);
	// Splits waiting at most (0 = no cap; default 100000): past it a new
	// split is dropped (the bullet dies or survives as if it never split),
	// counted in debug_get_split_stats().dropped_total, one warning per
	// overflow. Bounds exponential chains and carried-over backlogs.
	int get_split_max_pending() const { return split_max_pending; }
	void set_split_max_pending(int value);
	// False (and the drop counted) when the queue is full.
	bool split_has_room();
	// The waiting splits and emitter shots of one volley life now belong to
	// new_owner_id (0 = the factory): its owner changed while they waited.
	void reown_pending_requests(uint64_t volley_id, int life, uint64_t new_owner_id);
	int get_pending_split_count() const { return (int)pending_splits.size(); }
	// Every split ever recorded (monotonic: a manual split counts its own).
	uint64_t get_split_recorded_total() const { return split_recorded_total; }
	// {pending, flushed_last, children_last, carried_over_last, flushed_total, children_total, dropped_total, templates}.
	Dictionary debug_get_split_stats() const;

	// ---- Emitter bullets (emit_queue2d.hpp, bullet_factory2d_emitter.cpp) ----
	// Volleys record the shots of their emitter bullets here (C++ only, no
	// user code); flush_emits fires them through their template spawners once
	// per sweep, right after the splits. Reset/free_active_bullets/teardown
	// drop them.
	void emit_enqueue(EmitRequest2D &&request);
	// Shots fired per sweep at most (0 = no cap, the default): the rest wait
	// for the next sweep in order, never dropped.
	int get_emitter_max_shots_per_sweep() const { return emitter_max_shots_per_sweep; }
	void set_emitter_max_shots_per_sweep(int value);
	// Shots waiting at most (0 = no cap; default 100000): past it a new shot
	// is dropped, counted in debug_get_emitter_stats().dropped_total, one
	// warning per overflow. Bounds runaway chains (emitters of emitters).
	int get_emitter_max_pending() const { return emitter_max_pending; }
	void set_emitter_max_pending(int value);
	// False (and the drop counted) when the queue is full.
	bool emit_has_room();
	int get_pending_emit_count() const { return (int)pending_emits.size(); }
	// {pending, fired_last, carried_over_last, fired_total, recorded_total, dropped_total}.
	Dictionary debug_get_emitter_stats() const;

	// ---- Sound triggers (sound_mixer2d.*) ----
	// Fire-and-forget audio: trigger sites offer (volley, spawner, user) and
	// the mixer plays the sweep's winners at the end of _physics_process.
	// Channels are shared per sound resource across the whole factory.
	// Volley/spawner entry point (C++ only: the listener spec has no Variant
	// form): false = dropped (paused, editor, disabled, streamless, chance).
	// volley_amount carries the firing volley's size for the amount gates
	// (manual hatches count as one).
	// A laser offer names its laser and beam with follow_kind LASER_TIP /
	// LASER_MUZZLE (the point a following voice rides).
	bool sound_offer(const SoundMix2D *sound, const Vector2 &event_pos, float volume_offset_db, const SoundListenerSpec2D &listener, int volley_amount = 1, uint64_t follow_volley_id = 0, int follow_life_id = -1, int follow_bullet = -1, int follow_kind = SOUND_FOLLOW_BULLET);
	// User hatch: plays `sound` (a BulletSoundData2D or a LaserSoundData2D)
	// at the end of the next sweep (Godot listener, or the nearest member of
	// `listener_group`). False = refused (null, not a sound, disabled,
	// outside the tree, paused, editor).
	bool play_sound(const Ref<Resource> &sound, const Vector2 &global_position, const StringName &listener_group = StringName());
	// Stops every voice (channels kept). reset() also forgets the channels.
	void stop_sounds();
	int get_sound_max_voices() const;
	void set_sound_max_voices(int value);
	void debug_set_sound_log_enabled(bool enabled);
	// Offer log for tests (the feature-mix ledger): every sound_offer while
	// enabled, BEFORE audibility, limits and chance, as {trigger, volley,
	// life, bullet, frame} (spawner and manual offers: volley 0, bullet -1;
	// laser offers: volley 0, bullet -1, plus laser (its id) and beam).
	// Off by default: one bool check per offer. Bounded like the bullet
	// event log (oldest dropped past 65536 entries).
	bool debug_sound_offer_log_enabled = false;
	Array debug_sound_offer_log;
	void debug_set_sound_offer_log_enabled(bool enabled);
	Array debug_get_sound_offer_log() const { return debug_sound_offer_log.duplicate(); }
	void debug_clear_sound_offer_log() { debug_sound_offer_log.clear(); }
	// Test helper: reseeds the plugin's cosmetic generator (sound mix, effect
	// layer starts). Godot's global seed() does not reach these rolls.
	void debug_seed_cosmetic_rng(int64_t seed);
	Array debug_get_sound_log() const;
	void debug_clear_sound_log();
	Array debug_get_sound_voices() const;
	Dictionary debug_get_sound_stats() const;
	Dictionary debug_explain_sound(const Ref<Resource> &sound, const Vector2 &global_position, const StringName &listener_group, int volley_amount);
	// The sound mix of a script-given sound resource, or null after one
	// error naming `function_name`.
	static const SoundMix2D *script_sound_mix(const Ref<Resource> &sound, const char *function_name);
	void debug_stop_sound_voices();

	//

	void handle_manual_volley_deletion(BulletVolley2D &bullet_multi);

	// Re-registers a pooled multimesh that was woken via enable_bullet() outside spawn,
	// so the factory processes it again. No-op when already active or tearing down.
	void track_volley_active(BulletVolley2D &bullet_multi);

	// GDScript entry for the same: enable_bullet() wake from script can't pass a
	// C++ reference, so this validates the node first. Unbound C++ path stays.
	void reactivate_volley_for_script(const Variant &volley);

	void _notification(int p_what);
	virtual PackedStringArray _get_configuration_warnings() const override;
	// Every BulletFactory2D inside a SceneTree (ENTER_TREE / EXIT_TREE). The
	// target sources' "never a factory or anything inside one" rule
	// (node_in_bullet_factory2d) asks these instead of walking each
	// candidate's ancestors.
	static std::vector<BulletFactory2D *> factories_in_tree;

	// True while bullet state must not be structurally mutated: the factory is
	// actively iterating flight vectors (physics sweep, disable sweeps holding
	// the busy flag). Same-shape pool reuse (no RID alloc/free) is safe from
	// ordinary physics callbacks, so this is intentionally NARROWER than
	// is_in_physics_frame(): callers that only need "am I inside any physics
	// frame" check the engine directly. Single source of truth for spawn-safe
	// paths (enable_volley fast path), usable from multimesh-level
	// mutators. Not bound.
	bool is_bullets_iterating() const {
		return is_iterating_bullets;
	}

	// True while structural RID work (area_clear_shapes / free_rid / re-bucket)
	// is unsafe: either the factory is iterating, or any physics frame is
	// running (server flush locks apply). Structural paths (reset/free_* /
	// populate_*, shape-type changes) reject on this; the spawn fast path
	// does not. Not bound.
	// The runtime model's structural rule (core/structural_gate2d.hpp):
	// unsafe inside user code, inside the physics query flush, or while this
	// factory sweeps.
	bool is_structural_mutation_unsafe() const {
		return structural_unsafe2d(is_iterating_bullets);
	}

	// Public read of the pause flag for multimesh-level guards: physics
	// callbacks keep firing while paused (drain stopped), so producers must
	// drop instead of queue. Not bound.
	bool is_bullet_processing_paused() const {
		return !is_factory_processing_bullets;
	}

protected:
	// Responsible for exposing C++ methods/properties to Godot Engine
	static void _bind_methods();
	static void bind_debugger();

private:
	// Set when the factory enters the scene tree. Editor runs of getters/setters only
	// fill the cached values below; the real ones apply in _ready() once nodes exist.
	double time_scale = 1.0;
	struct MaskTimeScale2D {
		uint32_t can_hit_mask = 0;
		double scale = 1.0;
	};
	std::vector<MaskTimeScale2D> mask_time_scales; // set_time_scale_for_mask, one entry per mask
	double hit_stop_left = 0.0;
	double hit_stop_restore_scale = 1.0;
	bool pickup_conversion_running = false;
	bool despawn_bounds_enabled = false;
	// Godot's default viewport, so enabling without editing is sensible.
	Rect2 despawn_bounds_rect = Rect2(0, 0, 1152, 648);
	Color despawn_bounds_color = Color(1, 0, 0, 0.25f);
	bool despawn_bounds_preview = true;
	bool despawn_bounds_preview_during_runtime = false;
	int despawn_bounds_preview_z_index = 4000;
	// The despawn-bounds preview: a canvas item on this factory's canvas (no
	// node: core/canvas_draw_item2d.hpp) and the snapshot it draws.
	CanvasDrawItem2D despawn_preview_item;
	Rect2 despawn_preview_rect;
	bool despawn_preview_drawn = false;
	Color despawn_preview_color;
	// The collision debugger's laser overlay: a canvas item and its boxes.
	CanvasDrawItem2D laser_debug_item;
	std::vector<LaserDebugBox2D> laser_debug_boxes;
	Color laser_debug_color = Color(1, 1, 1, 1);
	// Frees both items (tree exit: the canvas may change; teardown).
	void free_world_draw_items();
	// After the laser tick: the boxes every active laser queried, while the
	// debugger is enabled (hidden and emptied otherwise). No user code.
	void refresh_laser_debug_layer();
	// Bullets a clear took out, for bullets_cleared.
	struct BulletsTaken2D {
		uint64_t volley_id = 0;
		BulletVolley2D *volley = nullptr;
		int life_id = 0; // the volley's life when they left: a reused volley is a different story
		std::vector<int> indexes;
		PackedVector2Array positions;
	};
	// Clears `indexes` (those still in the life `epochs` names, when given)
	// like every clear and records what it took. The caller holds the busy
	// latch, and tests its life watch after (attachment callbacks) ...
	int clear_picked_bullets(BulletVolley2D *volley, uint64_t volley_id, const std::vector<int> &indexes, const std::vector<uint64_t> *epochs, std::vector<BulletsTaken2D> &r_records);
	// ... then lets go of the latch and tells the game; false: factory gone.
	bool announce_cleared_bullets(const std::vector<BulletsTaken2D> &records);
	int clear_bullets_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, int64_t can_hit_mask);
	bool is_ready = false;

	// Set in NOTIFICATION_PREDELETE (parent notified before children are destroyed).
	// Teardown paths must not touch child pointers (debuggers/containers may be gone).
	bool is_tearing_down = false;

	// Cleared in NOTIFICATION_PREDELETE. User code (attachment callbacks,
	// timers) may free() this factory in the middle of one of its own
	// operations: an operation that runs user code holds a COPY of this
	// pointer (life_token()) and stops touching the factory once it reads
	// false. The bool outlives the factory; `this` does not.
	std::shared_ptr<bool> alive_flag = std::shared_ptr<bool>(new bool(true));
	// NOTIFICATION_PREDELETE progress: user code inside the teardown (an
	// attachment callback of a dying volley) that frees this factory again is
	// refused with cancel_free() instead of deleting it twice.
	enum PredeleteState : uint8_t {
		PREDELETE_NONE,
		PREDELETE_RUNNING,
		PREDELETE_DONE,
	};
	PredeleteState predelete_state = PREDELETE_NONE;
	bool refused_nested_free = false;

	// Whether the factory is currently busy doing stuff and no other functions should be executed during this time
	bool is_factory_busy = false;

	// Whether bullets are currently paused and should NOT move. Always use this instead of set_processing/ set_physics_processing.
	bool is_factory_processing_bullets = true;

	// True while _physics_process iterates bullet vectors. Shrinking operations
	// (free_*, reset) must not run then; they error out and suggest call_deferred.
	// Spawning only appends, so it stays allowed.
	bool is_iterating_bullets = false;
	// The whole sweep (ticks AND the post-tick passes: clashes, split and
	// emitter flushes): a handler there never starts a nested sweep.
	bool sweep_running = false;
	// Volleys that changed a single bullet's drawing during the sweep: each
	// uploads once when the sweep ends, whichever way it does.
	std::vector<uint64_t> volleys_to_upload;
	bool upload_after_sweep(uint64_t volley_id) {
		if (sweep_running) {
			volleys_to_upload.push_back(volley_id);
		}
		return sweep_running;
	}
	void upload_volleys();

	// Reusable per-frame iteration buffers (dense-index + the pointer that
	// occupied that index when the snapshot was taken). Avoid 2-4 heap
	// allocations every physics/render frame; only used on the main thread.
	// The pointer half is load-bearing: see tick_volleys.

	// One dense slot captured at the start of a frame's iteration: the index
	// plus whatever object occupied it THEN. The index alone is not enough:
	// a user calling free() from a collision handler triggers a swap-remove
	// that moves the last live volley into the freed index, and that index is
	// already in the snapshot - so the swapped-in volley would be simulated a
	// second time this frame (double-advancing its age, lifetime and curve
	// clock). Re-verifying the pointer makes that impossible.
	// Entries are resolved by instance id, never by slot: a free() from a
	// handler swap-removes the list, moving the last volley into the freed
	// slot (possibly one the sweep already passed), so a slot-based sweep
	// SKIPPED that volley for the frame. The id finds it wherever it moved;
	// the per-volley sweep stamps keep it to one tick (VolleyIterationEntry).
	std::vector<VolleyIterationEntry> iteration_scratch;
	// (pointer, id) of every tracked volley, ids read NOW: a loop that runs
	// user code (which may free any volley, or this factory) validates each
	// entry through ObjectDB before touching it, never by reading the id
	// from a pointer that may be freed.
	std::vector<VolleyIterationEntry> snapshot_volley_entries() const;
	// The same of the volleys in a life, the first fired in front: whoever
	// acts on bullets walks these (LivingList2D).
	std::vector<VolleyIterationEntry> snapshot_living_volleys() const;
	std::vector<VolleyIterationEntry> timer_iteration_scratch;
	// The formations with bullets of this factory (their nodes may be gone).
	std::vector<std::shared_ptr<FormationState2D>> formations;
	void run_formation_pass(double delta); // no user code

	// Zones. Before the volleys move: the fields, and where every bullet is.
	void prepare_zones(); // no user code
	uint64_t zone_passes = 0;
	// After they moved: every zone answers the bullets that met it (its
	// signals, attachment callbacks: user code). False: this factory is gone.
	bool run_zone_pass();
	bool any_zone_may_take(const std::vector<BulletZone2D *> &zones, const BulletVolley2D &volley) const;
	void measure_volleys_for_zones(const std::vector<BulletZone2D *> &zones, std::vector<ZoneVolley2D> &r_seen) const;
	struct ZoneStats2D {
		int zones = 0;
		int bullets = 0;
		uint64_t pass_usec = 0;
	};
	ZoneStats2D zone_stats;
	bool answer_zone(BulletZone2D &zone, const ZoneLook2D &look, const std::vector<ZoneVolley2D> &seen, bool pulse, int &r_answered);
	void zone_clear(BulletZone2D &zone, const ZoneLook2D &look, const std::vector<ZoneCatch2D> &catches, int &r_answered);
	void zone_reflect(BulletZone2D &zone, const ZoneShape2D &shape, const std::vector<ZoneCatch2D> &catches, bool pulse, int &r_answered);
	void zone_convert(BulletZone2D &zone, const std::vector<ZoneCatch2D> &catches, int &r_answered);
	// The volley that flies instead of `turned`; null when it is refused or gone.
	BulletVolley2D *replace_reflected_bullets(BulletZone2D &zone, const ZoneVolley2D &seen, const Ref<BulletVolleyData2D> &data, const std::vector<ZoneTouch2D> &turned, const std::vector<Transform2D> &poses);
	bool dispatch_formation_events(const bool &alive); // false: the sweep stops
	GrazeDetector2D graze_default_detector{ 0 };
	SoundMixer2D sound_mixer;
	// The plugin's own physics queries go through it (factory/bullet_crowd2d.hpp).
	BulletCrowd2D query_crowd;
	SweepQuery2D sweep_query; // shared by the volleys (bullet_volley2d_ccd.cpp)
	TargetShapes2D target_shapes_read;
	TargetShapes2D &target_shapes() {
		target_shapes_read.begin(sweep_counter, user_code_epoch);
		return target_shapes_read;
	}

public:
	BulletCrowd2D &bullet_crowd() {
		query_crowd.refresh(*this);
		return query_crowd;
	}
	// Bullets with nothing to hit near them leave the physics broadphase
	// (factory/collision_cull2d.hpp).
	CollisionCull2D collision_cull;
	bool get_collision_culling_enabled() const { return collision_culling; }
	void set_collision_culling_enabled(bool value);
	int get_collision_culling_min_bullets() const { return collision_culling_min_bullets; }
	void set_collision_culling_min_bullets(int value);
	double get_collision_culling_margin() const { return collision_culling_margin; }
	void set_collision_culling_margin(double value);
	Dictionary debug_get_collision_culling_stats() const { return collision_cull.get_stats(*this); }
	// Culls also where it does not pay (tests).
	void debug_set_collision_culling_always(bool value) { collision_cull.always = value; }
	// Asks Godot again about every cell a culling map calls clear (tests).
	void debug_set_collision_culling_verify(bool value) { collision_cull.verify = value; }

private:
	// Every sleeping shape back in the space, and no map until the next sweep.
	void stop_collision_culling();
	bool collision_culling = true;
	int collision_culling_min_bullets = 1000;
	double collision_culling_margin = 64.0;
	FlockSolver2D flock_solver;
	int flock_armed_volleys = 0;
	// ---- Clashes (bullet_factory2d_clash.cpp).
	int clash_armed_volleys = 0;
	int clash_max_contacts = 100000;
	bool clash_full_warned = false;
	int escort_armed_volleys = 0;
	int status_armed_volleys = 0;
	std::unique_ptr<StatusShells2D> status_shells;
	// Reorders this sweep's snapshot: whoever escorts ticks after its leaders.
	void put_escorts_after_leaders();
	std::vector<std::pair<int, VolleyIterationEntry>> escort_order_scratch;
	struct ClashStats2D {
		int armed_volleys = 0;
		int bullets = 0;
		uint64_t pairs_tested = 0;
		int contacts = 0;
		bool full = false; // clash_max_contacts reached
		int bounces = 0;
		int destroyed = 0;
		int reports = 0;
		uint64_t pass_usec = 0;
	};
	ClashSolver2D clash_solver;
	ClashStats2D clash_stats;
	Ref<BulletFlock2D> default_flock; // get_default_flock (made on first use)
	Ref<LaserData2D> default_strike; // get_default_strike (made on first use)
	// Splitting: the recorded splits (swapped out by each flush, so splits
	// recorded during a flush wait for the next sweep) and reused scratch.
	std::vector<SplitRequest2D> pending_splits;
	std::vector<SplitRequest2D> split_flush_scratch;
	std::vector<Transform2D> split_pose_scratch;
	std::vector<Color> split_color_scratch; // the parent's color per child (a colored parent)
	std::vector<Vector2> split_direction_scratch;
	std::vector<real_t> split_speed_scratch;
	int split_max_children_per_sweep = 1024; // a mass split spreads over a few sweeps (~8 us per child volley)
	int split_max_pending = 100000;
	uint64_t split_dropped_total = 0;
	bool split_full_warned = false; // one warning per overflow
	uint64_t split_recorded_total = 0;
	bool split_flush_running = false;
	// The request the running flush is spawning (split_flush_scratch index).
	size_t split_flush_next = 0;
	int split_stats_flushed_last = 0;
	int split_stats_children_last = 0;
	int split_stats_carried_last = 0;
	uint64_t split_stats_flushed_total = 0;
	uint64_t split_stats_children_total = 0;
	// The spawn data children use: `source` itself when it has no per-bullet
	// arrays (the common case), else a copy without them (entry i of the
	// parent's arrays means nothing to child i; children receive their
	// parent's own values instead). Cached per source until it changes.
	std::unordered_map<uint64_t, Ref<BulletVolleyData2D>> split_templates;
	Ref<BulletVolleyData2D> split_child_template(const Ref<BulletVolleyData2D> &source);
	void split_source_changed(uint64_t source_id);
	// Spawns every pending split (bullet_factory2d_split.cpp). False when
	// user code inside freed this factory.
	bool flush_splits(const bool &alive);
	// Drops every pending split (reset, free_active_bullets, teardown).
	void drop_pending_splits();
	// Drops the cached child templates of spawn data that no longer exists
	// (nothing splits from it again; the copy kept its frames and shapes alive).
	void prune_dead_split_templates();
	void drop_split_requests_guarded(std::vector<SplitRequest2D> &dropped);
	// Moves the pending requests `pred` picks into `out` (kept order), never
	// destroying one here: a dropped Ref's PREDELETE is user code.
	template <typename Pred>
	void take_split_requests_if(std::vector<SplitRequest2D> &out, Pred pred) {
		std::vector<SplitRequest2D> kept;
		kept.reserve(pending_splits.size());
		for (SplitRequest2D &r : pending_splits) {
			if (pred(r)) {
				out.push_back(std::move(r));
			} else {
				kept.push_back(std::move(r));
			}
		}
		pending_splits.swap(kept); // `kept` now holds only moved-from (empty) requests
	}
	// Scoped reset/free: drops the splits whose PARENTS were in this pool
	// key's bucket (the rest of a running flush keeps spawning).
	void drop_pending_splits_for_key(const PoolKey &key);
	// A freed spawner's queued splits (pending, and the rest of a running
	// flush) follow its orphaned_volleys policy: Hand To Factory re-owns
	// them, Clear / Remove drop them, Keep Flying keeps them.
	void orphan_pending_splits(uint64_t owner_spawner_id, int policy);
	void drop_pending_splits_for(const PoolKey *key) {
		if (key == nullptr) {
			drop_pending_splits();
		} else {
			drop_pending_splits_for_key(*key);
		}
	}
	// Emitter shots (same shape as the split queue above).
	std::vector<EmitRequest2D> pending_emits;
	std::vector<EmitRequest2D> emit_flush_scratch;
	int emitter_max_shots_per_sweep = 0;
	int emitter_max_pending = 100000;
	bool emit_full_warned = false;
	bool emit_flush_running = false;
	size_t emit_flush_next = 0;
	uint64_t emit_recorded_total = 0;
	uint64_t emit_dropped_total = 0;
	uint64_t emit_fired_total = 0;
	int emit_stats_fired_last = 0;
	int emit_stats_carried_last = 0;
	// Fires every pending shot (bullet_factory2d_emitter.cpp). False when
	// user code inside freed this factory.
	bool flush_emits(const bool &alive);
	void drop_pending_emits();
	void drop_pending_emits_for(const PoolKey *key);
	// A freed spawner's queued shots follow its orphaned_volleys policy
	// (Clear / Remove drop them; the others keep firing).
	void orphan_pending_emits(uint64_t owner_spawner_id, int policy);
	uint64_t stats_last_flock_usec = 0;
	// Bullet time of the flock passes (BulletFlock2D.update_interval).
	double flock_clock = 0.0;
	// The flock pass over this sweep's snapshot (bullet_factory2d_flock.cpp).
	void run_flock_pass(double delta);
	// The clash pass (after the lasers ticked): false = stop the sweep (user code freed the factory).
	bool run_clash_pass(const bool &alive);
	void note_clash_ways(); // before the volleys move
	double graze_clock = 0.0;
	uint64_t user_code_epoch = 0;
	// _process runs for the interpolation pass (processing + interpolation)
	// only: the ONE place that decides.
	void update_process_state();
	// Advanced once per factory physics step (tick + timers + effects).
	uint64_t sweep_counter = 0;
	// The engine physics frame of the last sweep (first_tick_lead: was this
	// frame swept already?).
	uint64_t sweep_physics_frame = UINT64_MAX;
	// Bumped whenever a volley is destroyed (manual free, tracking removal).
	// A sweep whose epoch is unchanged knows every snapshot pointer is still
	// live, so the common path pays no ObjectDB lookup at all.
	uint64_t volley_free_epoch = 0;

public:
	uint64_t get_sweep_counter() const { return sweep_counter; }
	// The homing spawners that came to this factory (since its last full
	// reset), in order: each one's turn in the first round of retarget passes.
	uint32_t homing_spawners_seen = 0;
	uint32_t next_homing_turn() { return ++homing_spawners_seen; }

private:
	// Pool reuse counters. Incremented only on spawn pop/allocate
	// paths (never in the per-bullet tick), so zero hot-path cost.
	// Mutable so const debug getters can report without breaking constness.
	mutable uint64_t pool_hits = 0;
	mutable uint64_t pool_misses = 0;

	// FRAME STATS (get_frame_stats / custom Performance monitors). Written once
	// per tick or once per event (spawn, drained collision record, expiry),
	// never per bullet, so the cost is two get_ticks_usec() calls per physics
	// tick plus a few integer adds. Public so volleys can bump the event
	// counters without a call.
public:
	uint64_t stats_collision_records_total = 0;
	uint64_t stats_expired_bullets_total = 0;
	uint64_t stats_spawned_bullets_total = 0;

private:
	uint64_t stats_physics_ticks = 0;
	uint64_t stats_last_physics_tick_usec = 0;
	uint64_t stats_peak_physics_tick_usec = 0;
	uint64_t stats_last_render_usec = 0;
	int stats_tick_volleys = 0;
	int stats_tick_bullets = 0;
	int stats_last_tick_volleys = 0;
	int stats_last_tick_bullets = 0;
	// Editor Debugger -> Monitors integration (one factory owns the global
	// monitor ids at a time; see register_monitors()).
	bool register_performance_monitors = true;
	bool owns_performance_monitors = false;
	static uint64_t performance_monitors_owner_id;
	// After this owner unregistered on tree exit / free: the first other
	// factory in the tree that wants the monitors registers them.
	void hand_monitors_to_another_factory();
	void register_monitors();
	void unregister_monitors();
	Variant _monitor_active_bullets();
	Variant _monitor_active_volleys();
	Variant _monitor_pooled_volleys();
	Variant _monitor_parked_volleys();
	Variant _monitor_physics_tick_ms();
	Variant _monitor_peak_physics_tick_ms();
	Variant _monitor_render_ms();
	Variant _monitor_active_effects();
	Variant _monitor_active_attachments();
	// Once-only _ready-missing warning (lazy init when _ready ran without super).
	// The plugin's processing switches (the gate of its callbacks).
	NativeCallbacks2D callbacks;
	// Builds the containers, the debugger and the monitors (once).
	void native_ready();
	// Moves all bullets / handles bullet behavior. Never inlined into
	// _notification (measured: a sweep inlined there ran ~14% slower).
	_NO_INLINE_ void native_physics_process(double delta);
	// The interpolation pass.
	_NO_INLINE_ void native_process(double delta);

	// The structural gate of every BulletFactory2D structural method (THE
	// table and text: core/structural_gate2d.hpp). Game logic (spawning,
	// clears, conversions, homing, teleports, attachments, custom data) is
	// always legal; these refuse inside user code and the query flush.
	// Returns true when the caller must abort.
	bool reject_when_iterating(const char *caller_name) const {
		return structural_call_refused2d("BulletFactory2D", caller_name, is_iterating_bullets);
	}

	bool get_is_factory_processing_bullets() const;
	void set_is_factory_processing_bullets(bool is_processing_enabled);

	void reset_factory_state(const PoolKey *key = nullptr);

	// Single validation pipeline for every spawn entry point. Runs all
	// gates BEFORE any pool pop or memnew, so a rejected request can never
	// leave a half-set-up multimesh behind. Returns false (with an error
	// already reported) when the caller must abort. override_count >= 0 marks
	// a native span caller whose transforms were validated already.
	bool validate_spawn_request(const char *caller_name, const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &inherited_velocity_offset, int override_count = -1);
	bool refused_in_editor(const char *caller_name);
	bool editor_refusal_warned = false; // one editor-refusal warning per factory

	// VOLLEYS (every spawned BulletVolley2D, active or pooled)
	//
	// Ownership rule: all_volleys is the source of truth. volley_pool holds a
	// subset (disabled volleys only), living_volleys the ones in a life
	// (active and parked) in the order they were fired. Every volley stores
	// its own index in all_volleys as storage_index; the helpers below keep
	// the three in sync.

	std::vector<BulletVolley2D *> all_volleys;
	LivingList2D<BulletVolley2D> living_volleys;
	uint64_t lives_begun = 0; // volleys and lasers so far (their life_number)

	// Disabled volleys waiting for reuse, bucketed by PoolKey (amount + shape).
	VolleyPool volley_pool;

	// Parent node of every volley in the scene tree.
	OwnedNode2D<Node> volley_container;
	// Lasers: every tracked laser (firing and pooled), the pool by beam
	// count, the sweep snapshot, and a bump per freed laser.
	OwnedNode2D<Node> laser_container;
	std::vector<LaserVolley2D *> all_lasers;
	LivingList2D<LaserVolley2D> living_lasers; // fired and not pooled yet, in that order
	std::unordered_map<int, std::vector<LaserVolley2D *>> laser_pool;
	std::vector<std::pair<LaserVolley2D *, uint64_t>> laser_iteration_scratch;
	uint64_t laser_free_epoch = 0;
	void add_laser_container();
	bool tick_lasers(double delta, const bool &alive);
	// The sweep goes on after user code: this factory still exists AND was
	// not queued for deletion (a free refused under its emit guard queues it
	// and Godot already took it out of the tree: nothing may spawn anymore).
	bool sweep_may_continue(const bool &alive) const { return alive && !is_queued_for_deletion(); }
	// A handler paused the factory (a hit-stop): nothing after it runs in this
	// sweep. What it queued (splits, emitter shots) waits for the resume.
	bool sweep_paused() const { return !is_factory_processing_bullets; }
	// volley_spawned: every spawn path (script, spawner shot, split child,
	// pickup) only RECORDS the started life (no user code inside a spawn);
	// the next sweep announces them before any volley moves, fully armed.
	// Recorded only while something is connected.
	struct SpawnAnnouncement2D {
		uint64_t volley_id = 0;
		uint64_t spawner_id = 0;
		int life_id = 0;
	};
	std::vector<SpawnAnnouncement2D> pending_spawn_announcements;
	void note_volley_spawned(const BulletVolley2D *volley, uint64_t spawner_id);
	// False when a handler freed/queued this factory or paused it.
	bool announce_spawned_volleys(const bool &alive);
	void redraw_lasers();
	void free_all_lasers();
	void detach_lasers_for_teardown();
	String debug_check_lasers() const;

	// DEBUGGER RELATED

	// What was asked for: a debugger made anew (a script may free it) gets it again.
	bool debugger_wanted = false;
	bool debugger_hears_bullets = false;
	DebuggerSettings2D debugger_settings;
	OwnedNode2D<BulletVolleyDebugger2D> volley_debugger;
	// The debugger, while it can be used: ready, not being torn down, not freed.
	BulletVolleyDebugger2D *living_debugger() const;
	void on_setting_changed(bool gates); // a debugger property (its table calls this)

public:
	// Recreates the helper children (volley and attachment containers, the
	// debugger) a script freed; the debugger follows a new volley container.
	// No-op before ready and during teardown. Cheap when nothing is lost
	// (three ObjectDB lookups).
	void heal_owned_children();

private:
	// FACTORY CHILDREN

	// Adds the container that holds every volley as a child of the factory
	Node *make_bullet_container();
	Node *make_bullet_attachment_container();
	Node *make_debugger();
	void watch_volley_container(BulletVolleyDebugger2D &debugger);
#ifdef DEBUG_ENABLED
	void debugger_note_draw(const Ref<Material> &material, DrawnAs2D as, const Resource *named);
	void debugger_note_old_draws(); // what was drawn while it was closed is nothing new
#endif
	void add_bullet_containers();

	// Adds a single container as a child of the factory, where bullet attachments are always spawned
	void add_bullet_attachment_container();

	void add_debugger();

	// VOLLEY BOOKKEEPING (bodies in bullet_factory2d.cpp)

	// Pre-creates instance_count disabled volleys in the exact `key` bucket.
	// Callers validate key against spawn_data before invoking.
	void populate_pool_bucket(const PoolKey &key, const Ref<BulletVolleyData2D> &spawn_data, int instance_count);

	// Unlinks one volley from the pool (no-op when absent: pooling off or
	// never pooled) and frees it exactly once. force_delete() sets
	// marked_for_internal_deletion so _notification never re-enters
	// handle_manual_user_deletion while is_factory_busy.
	void unlink_and_delete_volley(BulletVolley2D *volley);

	// Re-indexes survivors after a removal: storage_index must equal the place
	// in all_volleys or the factory frees the wrong volley (crash).
	void reindex_volleys();
	// Takes every volley that matches out of the lists, still alive: the caller
	// deletes them. The survivors are indexed right before that runs user code.
	template <typename Matches>
	std::vector<VolleyIterationEntry> take_out_volleys(const Matches &matches);
	// Takes a volley about to be deleted out of the pool and the volley list
	// wherever user code left it (force_delete, after its tree removal).
	void forget_volley(BulletVolley2D *volley);

	// Frees disabled volleys (null key = every bucket) and drops the pool's
	// leftovers. Backs free_bullets_pool().
	void free_pooled_volleys(const PoolKey *key);

	// Frees every volley (null key) or every volley of one bucket, active or
	// not, and clears dangling pointers. Backs reset().
	void free_all_volleys(const PoolKey *key = nullptr);

	// Frees ACTIVE volleys only (null key = every bucket). The pool is
	// untouched: active volleys are never pooled. Backs free_active_bullets().
	void free_active_volleys(const PoolKey *key = nullptr);

	// Frees DISABLED volleys only (null key = every bucket). Backs
	// free_disabled_bullets().
	void free_disabled_volleys(const PoolKey *key = nullptr);

	// Swap-removes one volley from all_volleys + living_volleys. No pool touch:
	// callers must call volley_pool.try_remove_instance() FIRST with the
	// exact PoolKey, or the pool keeps a dangling pointer.
	void remove_volley_from_tracking(BulletVolley2D *target);

	// Spawns one volley: pool pop (same PoolKey) or a brand new instance.
	// spawner_id is stamped inside spawn()/enable_volley() BEFORE any
	// physics/tree activation (configure-then-attach): 0 = factory-owned.
	// transforms_ptr/transforms_count: native span path (no Variant boxing).
	// colors_ptr: transforms_count colors (span path only; see spawn_volley_span).
	BulletVolley2D *spawn_volley_internal(const Ref<BulletVolleyData2D> &spawn_data, const Vector2 &new_inherited_velocity_offset, uint64_t spawner_id = 0, const Transform2D *transforms_ptr = nullptr, int transforms_count = -1, const Color *colors_ptr = nullptr, int64_t mask_override = -1);

	// Copies the active volleys into iteration_scratch, the first fired in
	// front, so the sweeps below survive re-entrant frees.
	void snapshot_active_volleys();

	// Physics tick of every active volley: movement, animation, lifetime.
	// False when user code inside the sweep freed this factory (`alive` is
	// a copy of life_token(): `this` must not be touched any more).
	bool tick_volleys(double delta, const bool &alive);

	// Render-frame interpolation pass of every active volley.
	void interpolate_volleys();
};
} //namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFactory2D::PhysicsInterpolation);
