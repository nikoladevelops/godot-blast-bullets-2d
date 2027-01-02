#pragma once

#include "core/emit_guard2d.hpp"
#include "core/texture_settings2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include "data/graze_zone2d.hpp"
#include "data/laser_data2d.hpp"
#include "data/laser_modifiers2d.hpp"
#include "data/laser_sound_data2d.hpp"
#include "debugger/laser_debug_layer2d.hpp"
#include "factory/clash_config2d.hpp"
#include "factory/clash_solver2d.hpp"
#include "factory/warm_up2d.hpp"
#include "sprite/sprite_anim2d.hpp"
#include "zone/zone_look2d.hpp"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;
class GrazeDetector2D;
class PatternSpawner2D;
class LaserSpawner2D;

// One laser shot: a beam per pattern slot, created, ticked, drawn and pooled
// by BulletFactory2D (bullet_factory2d_lasers.cpp). Its signals fire on its
// owner LaserSpawner2D while that lives (each on the factory while nothing is
// connected to it there: core/signal_route2d.hpp), else on the factory (never both).
// Lasers read their LaserData2D every tick: edits reach lasers firing now.
struct LaserMesh2D;
class LightningArc2D;
struct LaserBodyStrip2D;
class YSortStage2D;

class LaserVolley2D : public Node2D {
	GDCLASS(LaserVolley2D, Node2D)
	friend class BulletFactory2D;

public:
	// The destructor body runs before the members (and their Refs) drop: a
	// script Resource among them whose PREDELETE frees this node again is
	// refused (PREDELETE checks `destroying`), never deleted twice.
	~LaserVolley2D() { destroying = true; }
	bool destroying = false;
	// Refuses a release-build free() while this node runs its own
	// visibility_changed handlers (core/emit_guard2d.hpp), like the volley.
	EmitGuardState2D emit_guard;

	// Serialized ids: never renumber.
	enum LaserPhase : int {
		PHASE_CHARGING = 0, // the warning line: no hits
		PHASE_GROWING = 1, // width 0 -> full (hits with hit_while_growing)
		PHASE_ACTIVE = 2, // full width, hits
		PHASE_FADING = 3, // width full -> 0, no hits
		PHASE_FINISHED = 4 // gone (the laser is pooled right after)
	};

	// A target the beam is touching this tick (nearest first).
	struct Contact {
		uint64_t id = 0;
		Vector2 position; // the target projected onto the beam
		real_t distance = 0.0; // along the beam from its muzzle
		double next_hit = 0.0; // laser clock of the next repeated hit
		double started = 0.0; // laser clock of the pierce start (its animation)
		bool seen = false;
		// Last tick's position of this contact (the draw lerps from it);
		// false for a contact that started this tick.
		Vector2 prev_position;
		bool has_prev = false;
	};

	// A target on a line a laser tests.
	struct LaserTarget2D {
		uint64_t id = 0;
		Vector2 pos; // projected onto the line
		real_t dist = 0.0; // along the line
	};
	static bool nearer_target(const LaserTarget2D &x, const LaserTarget2D &y) { return x.dist < y.dist || (x.dist == y.dist && x.id < y.id); }

	// A target the beam jumped to, and where it stood.
	struct ChainLink2D {
		uint64_t id = 0;
		Vector2 at;
	};

	// Where a beam pointed, and how far.
	struct BeamPose2D {
		Vector2 muzzle;
		real_t aim = 0.0;
		real_t sweep = 0.0;
		real_t sweep_dir = 1.0;
		real_t reach = 0.0;
	};

	struct Beam {
		// The fire pose: global, or local to the anchor frame while following.
		Transform2D slot;
		real_t aim = 0.0; // pattern / tracked direction (radians)
		real_t sweep = 0.0; // sweep offset (radians)
		real_t sweep_dir = 1.0;
		real_t reach = 0.0; // how far it extended (px)
		real_t lock_length = -1.0; // Lock On: the length at the last tracking tick (< 0: none yet)
		Vector2 muzzle;
		real_t angle = 0.0; // aim + sweep: where it points now
		real_t length_now = 0.0; // drawn and damaging length
		std::vector<Vector2> points; // muzzle .. end, reflections in between
		std::vector<Vector2> impacts; // wall points (reflections and the stop)
		std::vector<double> impact_since; // laser clock each impact appeared (its animation)
		std::vector<uint64_t> impact_ids; // the wall (collider id) of each impact, aligned with impacts
		std::vector<uint64_t> impact_since_ids; // the wall each impact_since entry started on
		bool blocked = false;
		bool wall_reported = false; // laser_wall_hit sent for this block
		uint64_t wall_reported_id = 0; // the wall (collider id) that report named
		// The end sits on a target it hits (measured after this tick's
		// contacts: a box of the half width around the end touches one of
		// them). See tip_hitting().
		bool tip_on_target = false;
		Vector2 wall_point;
		Vector2 wall_normal;
		std::vector<Contact> contacts;
		// laser_volley2d_chain.cpp: where its last hits ended it (px along it,
		// < 0: nowhere), the targets it jumps along (the first one included)
		// and how far past the first one it got.
		real_t cut_at = -1.0;
		std::vector<ChainLink2D> chain;
		real_t chain_reach = 0.0;
		// Last tick's geometry (the interpolation pass lerps from it).
		Vector2 prev_muzzle;
		real_t prev_angle = 0.0;
		real_t prev_length = 0.0;
		std::vector<Vector2> prev_points;
		std::vector<Vector2> prev_impacts;
		bool snap_history = false; // a script jumped it (set_beam_angle): the next tick draws no sweep
		// TRACK / LOCK_ON target: a node by id, or a point.
		uint64_t target_id = 0;
		Vector2 target_point;
		bool has_target = false;
		bool target_is_point = false;
		// Bolts and curvy lasers: the head and its heading; curvy keeps the
		// path its head flew (newest last).
		Vector2 head;
		real_t heading = 0.0;
		bool launched = false;
		bool pinned = false; // stopped by a wall it could not reflect off
		// Gone for this life (a bolt or curvy laser that used up pierce_limit,
		// hit a wall, or left the despawn bounds): never drawn or hit again.
		bool spent = false;
		int pierced_total = 0; // distinct targets it started piercing this life
		std::vector<uint64_t> pierced_ids; // those targets (a re-entry is not a new one)
		int bounces_used = 0; // reflections this head made (bolts and curvy lasers)
		// Bolts and curvy heads: the shot's inherited velocity (px/s), taken
		// at launch and bounced with the head at every reflection.
		Vector2 drift;
		double wave_clock = 0.0;
		std::vector<Vector2> trail;
		// The newest trail point is the head itself (not a wall point): while
		// the newest segment is under a pixel, a move shifts that point instead
		// of adding one, so a slow head keeps at most one point per pixel flown
		// (it kept one per tick: a bolt at 1 px/s piled up 36000 of them).
		bool head_extendable = false;
		// What this tick passed (laser_volley2d_sweep.cpp): a head's flight
		// when it is longer than its body (else empty), a beam's lines between
		// its last pose and this one (the first pass_count of them).
		std::vector<Vector2> way;
		std::vector<std::vector<Vector2>> passes;
		int pass_count = 0;
		real_t pass_gap = 1.0; // px between two of them at the far end
		real_t pass_width = 1.0; // the width they were laid out for
		uint64_t tested_at = UINT64_MAX; // tick_count of its last hit test
		uint64_t aimed_at = 0; // what its aim was on (0: nothing, 1: a point, else a node)
		bool jumped = false; // it did not turn to where it points now
		bool leaving = false; // a head past the despawn bounds: this tick is its last
		// The line it is tested on, and every line it is: as many passes as it
		// takes not to miss something `size` px wide.
		const std::vector<Vector2> &tested() const { return way.empty() ? points : way; }
		template <typename Line>
		void each_line(const Line &line, real_t size = 0.0) const {
			each_line_in_time([&](const std::vector<Vector2> &points, double, double) { line(points); }, size);
		}
		// The same with the part of the tick (0..1) each line stands for: it
		// was there at the end of it.
		template <typename Line>
		void each_line_in_time(const Line &line, real_t size = 0.0) const {
			const int stride = (int)Math::clamp((pass_width + size) / pass_gap, (real_t)1.0, (real_t)1024.0);
			const double part = 1.0 / (double)(pass_count + 1);
			line(tested(), (double)(pass_count / stride * stride) * part, 1.0);
			for (int i = stride - 1; i < pass_count; i += stride) {
				line(passes[(size_t)i], (double)(i + 1 - stride) * part, (double)(i + 1) * part);
			}
		}
	};

	// Everything the draw places on a beam at `fraction`: the polyline and
	// the pierce / wall-impact marks (position, facing, animation age).
	struct DrawMark2D {
		Vector2 position;
		real_t angle = 0.0;
		double since = 0.0;
	};
	struct BeamDrawFrame2D {
		std::vector<Vector2> points;
		std::vector<DrawMark2D> pierces;
		std::vector<DrawMark2D> impacts;
	};
	// One point look drawn this frame: its slot (LaserData2D::LookSlot), pose,
	// frame and tint (the laser's modulate times the look's).
	struct LookMark2D {
		int slot = 0;
		Transform2D pose;
		Vector2 at; // the point of the beam it belongs to
		Texture2D *texture = nullptr;
		Color color;
	};

	// ---- Script API ----
	int get_beam_count() const { return (int)beams.size(); }
	LaserPhase get_phase() const { return phase; }
	double get_phase_time() const { return phase_time; }
	int64_t gun_mask = -1;
	int64_t hit_mask() const { return gun_mask >= 0 ? gun_mask : data->get_collision_mask(); }
	Ref<LaserData2D> get_laser_data() const { return data; }
	int get_life_id() const { return (int)life_id; }
	// What the shot handed to this laser (its spawner's motion times the
	// inherit factor, or an emitter bullet's velocity): bolts and curvy heads
	// drift with it, beams ignore it.
	Vector2 get_inherited_velocity() const { return inherited_velocity; }
	// This laser's own clock factor (1 = normal, 0 = frozen), multiplied into
	// the factory's and its owner spawner's (laser_time_factor). Every life
	// starts at 1.
	double get_time_scale() const { return own_time_scale; }
	void set_time_scale(double value);
	double own_time_scale = 1.0;
	// This laser's own size and arc color, so that one data serves many: the
	// width it hits, grazes and draws with is the data's times width_scale (the
	// warning line is not); an alpha of 0 = the color of LaserData2D.lightning.
	double get_width_scale() const { return own_width_scale; }
	void set_width_scale(double value);
	Color get_lightning_color() const { return own_lightning_color; }
	void set_lightning_color(const Color &value);
	// What it deals is the data's damage times this and its modifiers' share.
	double get_damage_scale() const { return own_damage_scale; }
	void set_damage_scale(double value);
	double get_damage_factor() const;
	double own_width_scale = 1.0;
	double own_damage_scale = 1.0;
	Color own_lightning_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
	// The upgrades this laser was fired with (its spawner's modifiers) or got
	// since: replaces them all, for the rest of this life. The data is read
	// through them and stays as it is.
	void set_modifiers(const Array &modifiers);
	LaserTuning2D tuning;
	void forget_own_settings(); // every life starts with the defaults
	double get_full_width() const; // fully grown
	// Every beam ends exactly at its target, however far, and stays there when
	// the target is gone (BulletFactory2D.strike_lightning).
	bool strikes = false;
	// Beam 0 goes to `at`, or to the node `target_id` that stands there.
	void strike_at(const Vector2 &at, uint64_t target_id);
	bool is_laser_active() const { return active; }
	bool is_pooled() const { return pooled; }
	// The live LaserSpawner2D that fired this laser (or adopted it), else
	// null: factory lasers, detached ones, a freed or queued spawner, pooled
	// lasers.
	LaserSpawner2D *get_owner_spawner() const;
	// Makes this laser factory-owned (its signals reach the factory, its
	// clock drops the spawner's time scale, the spawner's max_live_lasers,
	// retargets and orphan policy no longer see it). It keeps riding its
	// anchor (set_anchor(null) leaves it). False (no change) when it already
	// is factory-owned; refused on a pooled or never-fired laser.
	bool detach_from_spawner();
	// Keeps aiming every beam at the target of `targets` (a BulletTargets2D)
	// nearest to its muzzle, picked again every retarget_interval seconds
	// (0 = every tick) of the laser's own clock; null stops tracking (the
	// beams keep their last targets). While it tracks, its spawner's
	// retargets leave it alone. False (nothing changed) after one error.
	bool track(const Variant &targets, double retarget_interval = 0.0);
	bool is_tracking() const { return track_detector != nullptr; }
	// Clashes (see clash_config): `clash` arms this laser's beams as a clash
	// body (null leaves); readouts.
	bool clash_join(const Ref<BulletClash2D> &clash);
	void clash_leave();
	Ref<BulletClash2D> get_clash() const;
	bool is_clashing() const { return clash_rules() != nullptr; }
	bool can_clash() const; // armed, and its beams hit now
	// Hands every beam that can hit to the clash pass.
	void clash_meet(ClashSolver2D &solver);
	Vector2 get_beam_start(int beam_index) const;
	Vector2 get_beam_end(int beam_index) const;
	// A beam a followed sound voice may ride (in range, laser active, not
	// spent), and the point it rides (the muzzle, else the tip).
	bool beam_sounds(int beam_index) const { return active && beam_index >= 0 && beam_index < (int)beams.size() && !beams[beam_index].spent; }
	Vector2 beam_point(int beam_index, bool muzzle) const { return muzzle ? get_beam_start(beam_index) : get_beam_end(beam_index); }
	PackedVector2Array get_beam_points(int beam_index) const;
	real_t get_beam_length(int beam_index) const;
	real_t get_beam_angle(int beam_index) const;
	bool is_beam_blocked(int beam_index) const;
	// Script readouts: the hits now, a beam's target and whether it is used up.
	bool is_hitting() const { return active && hitting_phase(); }
	TypedArray<Dictionary> get_beam_contacts(int beam_index) const;
	Variant get_beam_target(int beam_index) const;
	bool is_beam_spent(int beam_index) const;
	int get_beam_pierced_total(int beam_index) const;
	bool touches_circle(const Vector2 &center, real_t radius) const;
	bool touches_rect(const Rect2 &rect) const;
	Array sound_get_effects() const;
	StringName sound_get_listener_group() const { return sound_listener_group; }
	// The beam's end is hitting: stopped by a wall (outside the charge) or
	// on a target the beam hits now (LaserSpriteLook2D.show_when).
	// Measured in the tick only while wanted (a tip look with show_when, or
	// once a script asked); asked between ticks it measures at once.
	bool is_beam_tip_hitting(int beam_index);
	bool tip_hitting(const Beam &b) const { return (b.blocked && phase != PHASE_CHARGING) || (tips_measured_at == tick_count && b.tip_on_target && !b.contacts.empty()); }
	Vector2 get_beam_wall_point(int beam_index) const;
	Vector2 get_beam_wall_normal(int beam_index) const;
	Array get_pierced_targets(int beam_index) const;
	int get_hit_order(int beam_index, const Variant &target) const;
	// The width drawn now (phase-scaled; the warning width while charging).
	real_t get_current_width() const;
	// Turns beam i so it points along `radians` now (PATTERN aim).
	void set_beam_angle(int beam_index, real_t radians);
	// TRACK / LOCK_ON targets: beam i chases targets[i % size] (a Node2D or a
	// Vector2). Empty clears every target.
	void set_targets(const Array &targets);
	void set_beam_target(int beam_index, const Variant &target);
	// Muzzles follow `anchor` (null = stay where they are now).
	void set_anchor(Node2D *anchor);
	// Script entry (bound): the Variant is read by id, a freed node is refused.
	void set_anchor_script(const Variant &anchor);
	// Game data for this laser (damage, team...), readable in every laser
	// signal; cleared when the laser is pooled.
	Variant get_custom_data() const { return custom_data; }
	void set_custom_data(const Variant &value);
	// Whether a live beam's body (half its current width included) touches
	// the circle or the (normalized) rect, edges included.
	bool touches_area(bool circle, const Vector2 &center, real_t radius, const Rect2 &rect) const;
	bool touches_zone(const ZoneLook2D &look) const; // anywhere on its way since the last pass
	// Armed exactly like this already (apply_to_live_lasers leaves it alone).
	bool graze_armed_alike(const Array &zones, const std::shared_ptr<GrazeDetector2D> &detector) const;
	bool sound_armed_alike(const Array &entries, const std::shared_ptr<GrazeDetector2D> &listeners, float volume_db) const;
	// A laser made to wait in the pool before its first shot (populate).
	void enter_pool_unfired(BulletFactory2D *factory);
	// Its spawner teleported by `jump`: beams riding it (and heads not yet
	// launched) move with it, and with `carry` every beam does (muzzle,
	// path, head, trail, impacts). A moved beam's draw history restarts, so
	// the jump is never drawn as travel. No physics queries (a teleport may
	// run inside a physics callback): walls and contacts update next tick.
	void shift_with_owner(const Vector2 &jump, bool carry);
	// A parent of its spawner jumped: the next tick finds the new place and draws no way there.
	void note_owner_jump();
	bool rides_its_owner() const;
	Node2D *get_anchor() const;
	// Fade out now (fade) or finish at once.
	void end_laser(bool fade = true);
	double get_active_time_left() const;
	void set_active_time_left(double seconds);
	// What the next draw uses: per beam {points, width, color, warning,
	// body, muzzle, tip, pierces, impacts} at `fraction` (-1 = the
	// interpolation fraction now, 1 = this tick).
	Array debug_get_draw_state(double fraction = -1.0) const;
	// The bodies as _draw hands them to the renderer (one triangle array):
	// points, uvs, colors, indices.
	Dictionary debug_get_body_mesh(double fraction = -1.0) const;
	// The point looks as _draw hands them to their canvas items: per mark
	// {slot, transform, texture, color}, in draw order.
	Array debug_get_look_draws(double fraction = -1.0) const;
	// The canvas item of every look slot: {created, z_index, z_as_relative,
	// material, visible} (visible = a look is assigned and visible).
	Array debug_get_look_layers() const;
	// The arcs drawn at `fraction` ({} without lightning): {glow, arcs,
	// texture, material}, each mesh {points, uvs, colors, indices}.
	Dictionary debug_get_lightning(double fraction = -1.0) const;
	// The strips of its body_look ({} without one): {points, uvs, colors,
	// indices, material}.
	Dictionary debug_get_body_look(double fraction = -1.0) const;
	String debug_check_invariants() const;

	// ---- C++ (factory) ----
	// The single new-life path: beams at `slots` (count), following
	// `anchor_id` (0 = none) from `anchor_frame`. No user code.
	// anchor_frame_pending: the anchor is outside the tree (no frame yet),
	// the slots are global poses until it enters.
	void begin_life(BulletFactory2D *factory, const Ref<LaserData2D> &data, const Transform2D *slots, int count, uint64_t owner_id, uint64_t anchor_id, const Transform2D &anchor_frame, const Vector2 &anchor_offset = Vector2(), bool anchor_frame_pending = false, const Vector2 &inherited_velocity = Vector2(), const LaserTuning2D &tuning = LaserTuning2D());
	// Drops everything a life brought (targets, owner, contacts, looks).
	void release_life();
	// One factory step. Signals run live inside (user code): the laser
	// re-checks itself and its factory after each one.
	void tick(double delta);
	// Interpolation pass (factory _process) and the redraw after a tick.
	void request_redraw();
	// BulletFactory2D's Y-Sorting: the factory draws the beams, cut into rows,
	// and this laser's own canvas items stay hidden.
	bool y_sorted = false;
	uint64_t life_number = 0; // like a volley's: the newer life over the older one
	int living_place = -1; // LivingList2D's own
	void set_y_sorted(bool value);
	void draw_y_sorted(YSortStage2D &stage, const Transform2D &from_canvas) const;

	void _notification(int p_what);
	void _draw() override;

	// ---- Graze and sound (armed by the spawner's Graze / Sound groups) ----
	// Beams graze the detector's targets by their distance to the beam
	// (each zone's rings, plus half the width with count_bullet_size): one
	// visit state per beam and zone. laser_grazed / laser_graze_exited
	// bubble owner spawner -> factory, like bullet grazes.
	struct GrazeState {
		uint8_t rings = 0; // grazed this visit (Once: this life)
		bool inside = false;
		bool fired = false;
		int8_t deepest = -1;
		uint64_t anchor = 0;
	};
	void graze_arm(const Array &zones, const std::shared_ptr<GrazeDetector2D> &detector);
	// Sound triggers: On Hit (laser_hit), On Bounce (a wall stop), On Graze /
	// On Graze Exit, On Lifetime Over (finished), On Flight (the tip, every
	// hitting tick).
	void sound_arm(const Array &entries, const std::shared_ptr<GrazeDetector2D> &listeners, float volume_db);
	bool is_graze_armed() const { return !graze_zones.empty(); }
	// Script API (factory lasers, or an override until the next life):
	// up to 4 zones, grazed by the members of target_group (refused: empty
	// group, no zone, a pooled laser). graze_clear disarms.
	bool graze_set_zones(const Array &zones, const Variant &target_group);
	void graze_clear();
	Array get_graze_zones() const;
	// Sound entries for the laser triggers, heard by listener_group's
	// members (empty = Godot's listener). An empty array disarms.
	bool sound_set_effects(const Array &effects, const Variant &listener_group = Variant());
	bool is_sound_armed() const { // a valid entry armed (nulls keep their slots)
		for (const Ref<LaserSoundData2D> &entry : sound_effects) {
			if (entry.is_valid()) {
				return true;
			}
		}
		return false;
	}

	BulletFactory2D *factory = nullptr;
	std::shared_ptr<bool> factory_life;
	// Clashes (BulletClash2D): a beam is a clash body for bullets whose
	// clash_mask holds this laser's clash_layer (they bounce off it, are cut
	// or report). Armed by its spawner (shared config) or clash_join; the
	// factory's clash pass reads it; release_life drops it.
	std::shared_ptr<ClashConfig2D> clash_config;
	const BulletClash2D *clash_rules() const {
		return clash_config != nullptr && clash_config->enabled && clash_config->clash.is_valid() ? clash_config->clash.ptr() : nullptr;
	}
	// 0 = factory-owned (spawn_laser, Hand To Factory orphans, detached).
	uint64_t owner_spawner_id = 0;
	bool pattern_target_warned = false; // one warning per life: a target a Pattern aim never uses
	int pool_key = 0; // the beam count it is pooled under
	uint64_t sweep_tick_stamp = 0;
	// Extra real seconds for this life's first tick (BulletFactory2D::
	// first_tick_lead: the shot's timing); 0 afterwards.
	double first_tick_lead = 0.0;
	double first_tick_lead_factor = 1.0; // the time factor the lead passed under (at the shot)
	uint64_t first_tick_due_frame = 0;

protected:
	static void _bind_methods();

private:
	// NOTIFICATION_PREDELETE progress: a free of this laser from user code
	// inside its own visibility signal (or the factory teardown it triggers)
	// is refused with cancel_free() instead of deleting it twice under the
	// running emit.
	enum PredeleteState : uint8_t {
		PREDELETE_NONE,
		PREDELETE_RUNNING,
		PREDELETE_DONE,
	};
	PredeleteState predelete_state = PREDELETE_NONE;
	bool refused_nested_free = false;
	// The plugin deletes this laser itself (pool frees, teardown): its PREDELETE
	// never refuses that deletion, even inside user code.
	bool internal_deletion = false;

	Ref<LaserData2D> data;
	std::vector<Beam> beams;
	LaserPhase phase = PHASE_CHARGING;
	double phase_time = 0.0;
	double clock = 0.0; // laser time since begin_life
	uint64_t tick_count = 0; // ticks run (this life and before)
	uint64_t tips_measured_at = UINT64_MAX; // tick_count when Beam::tip_on_target was measured
	bool tip_hits_wanted = false; // a script asked is_beam_tip_hitting this life
	double grow_started = 0.0; // clock of the GROWING start (body, muzzle, tip animations)
	// Last tick's width and step: the draw lerps the width and runs the tile
	// scroll on the interpolated clock.
	real_t prev_width = 0.0;
	double last_tick_delta = 0.0;
	// False from begin_life until the first tick's geometry pass: a target set
	// before then (a spawner right after the shot, set_targets, track()'s first
	// pick) re-poses its beam and restarts its draw history, so a Lock-On beam
	// is drawn at its target from the first frame instead of swinging there.
	bool geometry_ticked = false;
	double active_override = -1.0; // set_active_time_left (seconds of ACTIVE), -1 = the data's
	// end_laser changed the phase outside a tick: announced at the next tick
	// start (every signal fires inside the tick), or earlier in the same tick
	// when the phase is left or the laser finishes first.
	bool announce_phase = false;
	// Emits the pending end_laser phase (if any). False when user code took
	// the laser away.
	bool announce_pending_phase(uint64_t self_id, uint32_t life);
	bool active = false;
	bool pooled = false;
	uint32_t life_id = 0;
	uint64_t anchor_id = 0;
	bool following = false;
	// LaserData2D::follow_spawner as last seen (begin_life, then every tick):
	// an edit reaches a firing laser (sync_anchor_frame).
	bool follow_data_seen = false;
	// The anchor's frame and world muzzle offset for this tick
	// (sync_anchor_frame, once per tick); held while the anchor is out of the tree.
	Transform2D anchor_frame_now;
	Vector2 anchor_offset_now;
	bool anchor_holding = false;
	// Following an anchor that has no frame yet (outside the tree): the slots
	// are global poses until its first frame (sync_anchor_frame).
	bool anchor_frame_pending = false;
	// The looks last taken from the data (apply_looks): edits reach the laser
	// in flight, a script's own node settings stay until the data's change.
	Ref<Material> applied_material;
	int applied_z_index = 0;
	int applied_body_mode = 0;
	uint64_t applied_looks_serial = 0;
	// False when a dropped look's PREDELETE freed or queued this laser (or
	// freed the factory): stop touching it.
	bool apply_looks(const LaserData2D &d, bool force);
	// The factory's frame textures (null once the factory is gone).
	FrameTextureCache2D *live_frame_cache() const;
	// Baked looks (per life).
	// The LaserData2D animations, baked per shot under the shared SpriteFrames
	// rules (sprite/sprite_anim2d.hpp) and sampled on the laser's own clocks.
	SpriteAnim2D anim_body;
	// One point look (LaserData2D::LookSlot): its baked animation, the look
	// as applied, and the RenderingServer canvas item it draws on (a child of
	// the laser's own item: its own z order and material). The five items are
	// created together the first time a life has a look (slot order = draw
	// order at equal z) and freed with the node.
	struct LookLayer2D {
		SpriteAnim2D anim;
		Ref<LaserSpriteLook2D> look;
		RID item;
		// What the item was given (debug_get_look_layers reports it).
		int z_index = 0;
		bool z_as_relative = true;
		Ref<Material> material;
	};
	LookLayer2D look_layers[LaserData2D::LOOK_SLOT_COUNT];
	// LaserData2D::lightning as applied: its canvas item (under the looks, over
	// the body), what it is drawn with, and the seed of its rolls.
	struct LightningLayer2D {
		Ref<LaserLightning2D> look;
		Ref<Texture2D> texture;
		Ref<Material> material;
		RID item;
		uint64_t seed = 0;
		RID flares; // MultiMesh of the look's disc, made when first drawn
		Ref<ArrayMesh> flare_mesh; // what it has
		PackedFloat32Array flare_floats; // as many as it has room for
	};
	LightningLayer2D lightning_layer;
	void configure_lightning();
	// LaserData2D::body_look as applied: drawn instead of the plain body, below
	// the lightning. `place`: where in its picture this laser starts.
	struct BodyLookLayer2D {
		Ref<LaserBodyLook2D> look;
		Ref<Material> material;
		RID item;
		double place = 0.0;
	};
	BodyLookLayer2D body_layer;
	void configure_body_look();
	// Everything this laser draws with: fn(material, how, whose it is).
	template <typename F>
	void each_material(F &&fn) const {
		fn(applied_material, DrawnAs2D::BEAM, applied_material.ptr());
		fn(lightning_layer.material, DrawnAs2D::BEAM, lightning_layer.look.ptr());
		fn(body_layer.material, DrawnAs2D::BEAM, body_layer.look.ptr());
		for (const LookLayer2D &layer : look_layers) {
			fn(layer.material, DrawnAs2D::SPRITE, layer.material.ptr());
		}
	}
	void configure_canvas_item(const RID &item, const Ref<Material> &material) const;
	void configure_look_layers();
	void clear_look_layers();
	TextureSettings2D look_texture_settings() const;
	static TextureSettings2D lightning_texture_settings();
	real_t feather() const; // one screen pixel in the laser's own units
	void free_look_layers();
	std::vector<Ref<GrazeZone2D>> graze_zones;
	std::shared_ptr<GrazeDetector2D> graze_detector;
	StringName graze_target_group; // the factory's lists (graze_set_zones), when no detector
	std::vector<GrazeState> graze_state; // beams x zones
	// Bumped by every arming change: a dispatch stops when a handler re-armed
	// or cleared the zones (its queued events name the old ones).
	uint32_t graze_generation = 0;
	Variant custom_data;
	std::vector<Ref<LaserSoundData2D>> sound_effects;
	std::shared_ptr<GrazeDetector2D> sound_listeners;
	StringName sound_listener_group;
	float sound_volume_db = 0.0f;
	bool update_graze(uint64_t self_id, uint32_t life);
	// Offers every entry on `trigger` (LaserSoundData2D::LaserSoundTrigger)
	// at `pos`; a beam event names its beam (a following voice rides it, and
	// a beam-wide trigger plays at the tip or muzzle the entry picks). No user
	// code: the mixer plays after the sweep.
	void sound_fire(int trigger, const Vector2 &pos, int beam = -1, int ring = -1, int zone = -1);
	// Every laser event goes through here: its sounds (sound_fire), then the
	// data's one-shot effects on it (LaserEffectData2D). `event` is the shared
	// laser event id (LaserSoundTrigger = LaserEffectTrigger); `beam` -1 is a
	// laser-wide event (its effects play per beam: charge and fire at each
	// muzzle, finish and ended early at each tip). No user code.
	void fire_event(int event, const Vector2 &pos, int beam = -1, int ring = -1, int zone = -1);
	// Tells the debugger that a beam hit `target` here: a circle as wide as the beam.
	void mark_hit(const Vector2 &at, int beam_index, const Object &target) const;
	// The boxes this tick's contact queries tested (one per segment of every
	// unspent beam while the phase hits), for the debugger overlay.
	void append_debug_boxes(std::vector<LaserDebugBox2D> &r_boxes) const;
	void play_effects(int event, const Vector2 &pos, int beam);
	// The point of beam `beam` an entry's follow_point names.
	Vector2 sound_beam_point(const LaserSoundData2D &entry, int beam) const;
	// The laser-wide events of this life: On Charge announced once, and
	// whether end_laser cut it short (On Ended Early instead of On Finish).
	bool charge_announced = false;
	// track(): the shared detector, its interval and the time to the next pick.
	std::shared_ptr<GrazeDetector2D> track_detector;
	double track_interval = 0.0;
	double track_time_left = 0.0;
	bool track_fresh = false; // set by track: the first pick starts a full interval
	void retarget_tracked(double delta);
	Vector2 inherited_velocity;
	bool ended_early = false;
	// Physics queries (one shape, reused every tick).
	RID query_shape;
	RID chain_shape; // the circle around a target a beam jumps on from
	Ref<PhysicsShapeQueryParameters2D> shape_query;
	Ref<PhysicsRayQueryParameters2D> ray_query;
	// What the two queries ask for, set again only when it changes.
	uint32_t query_mask = 0;
	bool query_bodies = false;
	bool query_areas = false;
	uint32_t ray_mask = 0;
	void prepare_shape_query(uint32_t mask, bool bodies, bool areas);
	void prepare_ray_query(uint32_t mask);

	bool alive_after_user_code(uint64_t self_id, uint32_t life) const;
	// Bumps the factory's user-code epoch right before user code this laser
	// runs (graze target lists re-validate within the sweep, AGENTS.md 20.2).
	void note_user_code() const;
	// A pooled laser (or one never fired): pushes the stale-handle error for
	// `fn` and returns true.
	bool reject_stale_handle(const char *fn) const;
	Object *resolve_emitter() const;
	// `emitter` for `signal`, or the factory when the owner spawner has
	// nothing connected to it (core/signal_route2d.hpp).
	Object *route_emitter(Object *emitter, const StringName &signal) const;
	enum AnchorState {
		ANCHOR_FOLLOW, // in the tree: ride its frame
		ANCHOR_HOLD, // alive but out of the tree (a reparent): keep the last frame
		ANCHOR_LOST, // freed or dying: the follow ends
	};
	// The anchor's frame (a spawner: its shot frame) and the world muzzle
	// offset that rides on top of it (a spawner's spawn offset, never spun).
	AnchorState read_anchor(Transform2D &r_frame, Vector2 &r_offset) const;
	// Reads the anchor once for every beam of this tick. A lost anchor turns
	// EVERY beam's slot into its world pose and ends the follow; a held one
	// keeps the last frame and resumes without a slide.
	void sync_anchor_frame();
	// The beams keep their current pose and ride anchor `id` from now on
	// (0, or a lost anchor: they stay where they are). set_anchor's body.
	void rebind_anchor(uint64_t id);
	bool target_position(const Beam &b, Vector2 &r_pos) const;
	bool hitting_phase() const;
	// Measures Beam::tip_on_target for every beam (no user code).
	void measure_tip_contacts();
	double phase_length(LaserPhase p) const;
	// Advances the phase clock; emits laser_phase_changed per change. False
	// when user code took the laser away.
	bool advance_phases(double delta);
	void set_phase(LaserPhase p);
	void update_beam_geometry(Beam &b, double delta);
	void trace_walls(Beam &b, const Vector2 &from, real_t direction, real_t length);
	void cut_beam(Beam &b, real_t length);
	// The sweep offset after swinging inside +-half (dir: the way it swings).
	static void fold_sweep(real_t &sweep, real_t &dir, real_t half);
	// Fills b.passes: the lines between `was` and now, none for a jump or
	// while it moved no farther than it is wide.
	void lay_out_passes(Beam &b, const BeamPose2D &was, double delta);
	Beam pass_scratch;
	// How many targets end one line of a beam (0 = none does).
	int targets_per_line(const LaserData2D &d) const;
	bool locks_on() const;
	// Cuts the beam at its last target and adds the jumps to it and to
	// r_found. was_hitting: it hit last tick too.
	void end_at_targets(const LaserData2D &d, PhysicsDirectSpaceState2D *space, Beam &b, bool was_hitting, std::vector<LaserTarget2D> &r_found);
	void jump_on(const LaserData2D &d, PhysicsDirectSpaceState2D *space, Beam &b, std::vector<LaserTarget2D> &r_found);
	static void add_link(Beam &b, const ChainLink2D &link);
	// r_look: the circle that was right for the last jump.
	bool find_next_link(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, uint64_t followed_by, real_t &r_look, ChainLink2D &r_next);
	bool jump_is_free(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Vector2 &from, const Vector2 &to);
	// False when there may be more than it found.
	bool find_targets_around(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Vector2 &from, real_t range, int most, std::vector<LaserTarget2D> &r_near);
	HashSet<uint64_t> chain_ids; // who is part of the chain that jumps on now
	std::vector<LaserTarget2D> chain_near; // scratch: whom a jump may go to
	// A tick without hits: the end stays where the last ones put it.
	void keep_end(Beam &b);
	void keep_untested_ends();
	// Empties b.way while the body (`length` px) covers it; a leaving head
	// keeps what it flew over inside the bounds.
	void keep_way(Beam &b, real_t length, const Rect2 *bounds) const;
	// Targets on a line, nearest first, walls excluded (no user code; the
	// queries are set up by update_contacts).
	bool is_target(const LaserData2D &d, uint64_t id) const;
	void find_targets_on(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const std::vector<Vector2> &line, real_t half_width, std::vector<LaserTarget2D> &r_found);
	// Adds what the passes first..last meet, halving wherever a box around
	// them holds a target not found yet: empty space costs one query.
	void find_targets_between(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, int first, int last, real_t half_width, std::vector<LaserTarget2D> &r_found);
	bool passes_meet_nothing_new(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, int first, int last, real_t half_width, const std::vector<LaserTarget2D> &found);
	// Contacts (shape queries along the beam), pierce_limit cut, signals.
	bool update_contacts(int beam_index, uint64_t self_id, uint32_t life);
	// Ends the contacts of every beam (only_spent: of the spent ones).
	bool end_contacts(uint64_t self_id, uint32_t life, bool only_spent = false);
	// Bolts and curvy lasers: the head moves (tracks, waves, reflects or
	// pins at walls) and the body is the newest `length` px of its path.
	void step_head(Beam &b, double delta);
	// The beam's polyline at `fraction` between last tick and this one.
	// r_aligned: point k is this tick's point k (impacts can ride it).
	void interpolated_points(const Beam &b, double fraction, std::vector<Vector2> &r_points, bool *r_aligned = nullptr) const;
	void build_draw_frame(const Beam &b, double fraction, BeamDrawFrame2D &r_frame) const;
	real_t draw_width(double fraction) const;
	// Copies this tick's geometry into the history (a jump drawn as no travel).
	static void snap_beam_history(Beam &b);
	mutable std::vector<Vector2> interp_path_scratch; // main thread only
	// Every unspent beam's body strip (none while charging or at width 0) and,
	// when asked, what its point animations need.
	void build_body_mesh(double fraction, LaserMesh2D &r_mesh, std::vector<BeamDrawFrame2D> *r_frames) const;
	void build_warning_mesh(double fraction, LaserMesh2D &r_mesh) const;
	// The arcs of LaserData2D::lightning along the bodies of these frames.
	bool instances_flares(const std::vector<BeamDrawFrame2D> &frames) const;
	void draw_flares(const LightningArc2D &arc);
	void build_lightning(double fraction, const std::vector<BeamDrawFrame2D> &frames, LightningArc2D &r_arc) const;
	// The strips LaserData2D::body_look paints along these frames.
	void build_body_look(double fraction, const std::vector<BeamDrawFrame2D> &frames, LaserBodyStrip2D &r_strip) const;
	// This laser's clock at `fraction` between the last tick and this one.
	double draw_clock(double fraction) const { return clock - (1.0 - Math::clamp(fraction, 0.0, 1.0)) * last_tick_delta; }
	// The frame of a look slot `t` seconds into its clock (its speed_scale
	// applied); null without a look or frames.
	Texture2D *look_texture(int slot, double t) const;
	// Whether a look `t` seconds into its clock has not played through yet.
	bool look_still_playing(int slot, double t) const;
	// Every point look this frame, from the draw frames build_body_mesh made
	// (while charging, built here).
	void collect_look_marks(double fraction, const std::vector<BeamDrawFrame2D> &frames, std::vector<LookMark2D> &r_marks) const;
	double draw_fraction() const;
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserVolley2D::LaserPhase);
