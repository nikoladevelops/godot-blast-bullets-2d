// BulletSpawner2D (split from bullet_spawner2d.cpp, same class):
// Pattern generation and the bake cache: raw generation per source,
// motion classification (RIGID/TRANSLATION/NONE), cached re-posing, the
// native span collect used by shoot_once and the cache verifier.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/emit_guard2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "core/warn_once2d.hpp"
#include "patterns/pattern_frame_scale2d.hpp"
#include "patterns/pattern_pose2d.hpp"
#include "patterns/patterns_internal.hpp"
#include <algorithm>
#include <map>
#include <string>
#include <unordered_set>

using namespace godot;

namespace BlastBullets2D {

// The WarnOnce2D code of "nobody to aim at in group ...", keyed by the name.
static constexpr uint32_t kAimGroupSeen = 34;

bool PatternSpawner2D::supports_outline_layout(PatternSource source) {
	return pattern_shape_supports_outline2d((int)source);
}

PackedVector2Array PatternSpawner2D::sample_path2d_polyline(bool quiet) const {
	Node *node = get_helper_path2d_node();
	if (node == nullptr) {
		if (!quiet)
			UtilityFunctions::push_error((String(get_class()) + "::collect_spawn_transforms: Path2D mode has no node assigned (helper_path2d_path)."));
		return PackedVector2Array();
	}
	Path2D *path = Object::cast_to<Path2D>(node);
	if (path == nullptr) {
		if (!quiet)
			UtilityFunctions::push_error((String(get_class()) + ": Path2D mode needs a Path2D node."));
		return PackedVector2Array();
	}
	Ref<Curve2D> curve = path->get_curve();
	if (curve.is_null()) {
		if (!quiet)
			UtilityFunctions::push_warning((String(get_class()) + ": Path2D mode curve has no Curve2D."));
		return PackedVector2Array();
	}
	PackedVector2Array pts = curve->get_baked_points();
	if (pts.is_empty()) {
		pts = curve->tessellate();
	}
	for (int i = 0; i < pts.size(); ++i) {
		if (!pts[i].is_finite()) {
			if (!quiet)
				UtilityFunctions::push_warning((String(get_class()) + ": Path2D curve contains non-finite points; volley skipped."));
			return PackedVector2Array();
		}
	}
	if (pts.size() < 2) {
		if (!quiet)
			UtilityFunctions::push_warning((String(get_class()) + ": Path2D curve needs at least 2 baked points."));
		return PackedVector2Array();
	}
	// Follow Generator (default): the curve SHAPE is copied onto the
	// generator, resettled with its bounding-box center at the origin. Raw
	// baked points carry wherever they were drawn in path-local space, so
	// without this the volley would inherit the Path2D's old local offset
	// instead of blooming around the generator. Only the shape survives;
	// the node's own transform is ignored outright. Tree membership is
	// irrelevant on this path.
	if (helper_path2d_space == PATH2D_SPACE_FOLLOW_GENERATOR) {
		return recenter_polyline2d(pts);
	}
	// At Path2D (legacy): express the curve in the generator's space, which
	// lands the volley where the node sits in the world. A degenerate link
	// (including a singular generator whose inverse is garbage) falls back
	// to raw points instead of NaN.
	Node2D *base = get_effective_generator();
	Node2D *path_2d = Object::cast_to<Node2D>(node);
	if (base != nullptr && path_2d != nullptr && path_2d != base && is_inside_tree() && path_2d->is_inside_tree() && BulletVolley2D::is_transform_invertible_safe(base->get_global_transform())) {
		const Transform2D base_inv = base->get_global_transform().affine_inverse();
		const Transform2D node_global = path_2d->get_global_transform();
		if (base_inv.is_finite() && node_global.is_finite()) {
			const Transform2D to_marker = base_inv * node_global;
			if (to_marker.is_finite()) {
				for (int i = 0; i < pts.size(); ++i) {
					pts[i] = to_marker.xform(pts[i]);
				}
			}
		}
	}
	return pts;
}

static_assert((int)PatternSpawner2D::PATH2D_DISTRIBUTION_FIXED_SPACING == (int)BulletPatterns2D::POLYLINE_DISTRIBUTION_FIXED_SPACING && (int)PatternSpawner2D::PATH2D_DISTRIBUTION_EVEN == (int)BulletPatterns2D::POLYLINE_DISTRIBUTION_EVEN, "Path2D distribution ids mirror the polyline layout");
static_assert((int)PatternSpawner2D::PATH2D_OVERFLOW_CLAMP == (int)BulletPatterns2D::POLYLINE_OVERFLOW_CLAMP && (int)PatternSpawner2D::PATH2D_OVERFLOW_WRAP == (int)BulletPatterns2D::POLYLINE_OVERFLOW_WRAP && (int)PatternSpawner2D::PATH2D_OVERFLOW_SHRINK_TO_FIT == (int)BulletPatterns2D::POLYLINE_OVERFLOW_SHRINK_TO_FIT, "Path2D overflow ids mirror the polyline layout");
static_assert((int)PatternSpawner2D::PATH2D_ANCHOR_START == (int)BulletPatterns2D::POLYLINE_ANCHOR_START && (int)PatternSpawner2D::PATH2D_ANCHOR_CENTER == (int)BulletPatterns2D::POLYLINE_ANCHOR_CENTER && (int)PatternSpawner2D::PATH2D_ANCHOR_END == (int)BulletPatterns2D::POLYLINE_ANCHOR_END, "Path2D anchor ids mirror the polyline layout");
static_assert((int)PatternSpawner2D::PATH2D_FACING_ALONG_PATH == (int)BulletPatterns2D::POLYLINE_FACING_ALONG_PATH && (int)PatternSpawner2D::PATH2D_FACING_NORMAL_P90 == (int)BulletPatterns2D::POLYLINE_FACING_NORMAL_P90 && (int)PatternSpawner2D::PATH2D_FACING_NORMAL_M90 == (int)BulletPatterns2D::POLYLINE_FACING_NORMAL_M90, "Path2D facing ids mirror the polyline layout");

// Predictive lead shared by the aimed volley and its preview cone: blends
// the live position toward where the target will be after prediction_time at
// its current velocity (CharacterBody2D-style get_velocity; anything else
// aims live). Both paths must agree or the preview cone would point
// somewhere the volley never flies.
Vector2 PatternSpawner2D::predict_target_pos(Node2D *target) const {
	Vector2 aim_pos = target->get_global_transform().get_origin();
	if (helper_aimed_prediction > 0.0 && helper_aimed_prediction_time > 0.0 && aim_velocity_snapshot_valid && target->get_instance_id() == aim_velocity_snapshot_id) {
		aim_pos += aim_velocity_snapshot * (real_t)(helper_aimed_prediction_time * helper_aimed_prediction);
	}
	return aim_pos;
}

bool PatternSpawner2D::snapshot_aim_velocity() const {
	aim_velocity_snapshot_valid = false;
	if (pattern_source != PATTERN_FROM_HELPER_AIMED || !(helper_aimed_prediction > 0.0 && helper_aimed_prediction_time > 0.0)) {
		return true;
	}
	Node2D *target = resolve_aimed_target();
	if (target == nullptr || !target->has_method("get_velocity")) {
		return true;
	}
	aim_velocity_snapshot_id = target->get_instance_id();
	PatternSpawner2D *self = const_cast<PatternSpawner2D *>(this); // the guard state is bookkeeping
	Variant v;
	guarded_user_call2d(self, emit_guard, [&]() { v = target->call("get_velocity"); });
	if (shot_owner_dying()) {
		return false;
	}
	if (v.get_type() == Variant::VECTOR2) {
		const Vector2 vel = v;
		if (vel.is_finite()) {
			aim_velocity_snapshot = vel;
			aim_velocity_snapshot_valid = true;
		}
	}
	return true;
}

// Corridor aim resolution shared by the corridor volley and its preview
// wall: prefers the live aimed target (like the Aimed case), falls back to
// the static aim direction when no target is assigned. Callers validate the
// fallback themselves, exactly as before.
Vector2 PatternSpawner2D::resolve_corridor_aim(const Vector2 &fallback, const Vector2 &origin) const {
	if (Node2D *target = resolve_aimed_target()) {
		const Vector2 to_target = target->get_global_transform().get_origin() - origin;
		if (to_target.is_finite() && to_target.length_squared() > 0.0) {
			return to_target.normalized();
		}
	}
	return fallback;
}

void PatternSpawner2D::warn_nobody_to_aim_at() const {
	WarnOnce2D::warn((uint64_t)String(helper_aimed_target_group).hash(), kAimGroupSeen, 0, 0, String(get_class()) + ": nobody to aim at in group \"" + String(helper_aimed_target_group) + "\" (helper_aimed_target_group), aimed shots are skipped until a Node2D joins it (reported once per group).");
}

TypedArray<Transform2D> PatternSpawner2D::collect_spawn_transforms() const {
	return collect_spawn_transforms_impl(false);
}

PatternSlots2D PatternSpawner2D::generate_raw_pattern(Node2D *base, const Transform2D &marker, real_t mirror_sign, bool quiet) const {
	// Resolve the scene-tree inputs the source reads, then hand generation
	// to the patterns module (pattern_dispatch2d.cpp).
	PatternInputs2D in;
	in.source = (int)pattern_source;
	in.marker = marker;
	in.mirror_sign = mirror_sign;
	in.quiet = quiet;
	in.muted = shot_reports_muted;
	in.warn_owner_id = get_instance_id();
	in.owner_class = get_class();
	std::vector<Transform2D> children;
	PackedVector2Array path_pts;
	// shoot_from: the markers move with the pose, as if the generator stood
	// there (identity for a normal shot).
	const bool reposed = shot_pose_active && BulletVolley2D::is_transform_invertible_safe(base->get_global_transform());
	const Transform2D repose = reposed ? shot_pose * base->get_global_transform().affine_inverse() : Transform2D();
	switch (pattern_source) {
		case PATTERN_FROM_CHILDREN:
			for (int i = 0; i < base->get_child_count(); ++i) {
				Node2D *as_2d = Object::cast_to<Node2D>(base->get_child(i));
				// A node tagged as a preview (PREVIEW_META_KEY) is never a
				// spawn marker (the plugin's own previews are canvas items).
				if (as_2d != nullptr && !as_2d->has_meta(PREVIEW_META_KEY)) {
					children.push_back(reposed ? repose * as_2d->get_global_transform() : as_2d->get_global_transform());
				}
			}
			in.children = &children;
			break;
		case PATTERN_FROM_HELPER_AIMED:
			aim_group_empty = false;
			if (Node2D *target = resolve_aimed_target()) {
				if (!quiet && !helper_aimed_target_group.is_empty()) {
					// A group that had a member is no typo: never warned about.
					WarnOnce2D::first((uint64_t)String(helper_aimed_target_group).hash(), kAimGroupSeen);
				}
				in.has_aim_target = true;
				in.aim_position = predict_target_pos(target);
				if (aim_unmap.active) {
					in.aim_position = pattern_unmap_point2d(in.aim_position, marker.get_origin(), aim_unmap.map); // faces it after the node scale
				}
			} else if ((turret_id || actor_id) && helper_aimed_target_group.is_empty() && helper_aimed_target_path.is_empty()) {
				const Variant aim = get_turret_target();
				if (aim.get_type() != Variant::VECTOR2) {
					aim_group_empty = true;
					return PatternSlots2D();
				}
				in.has_aim_target = true;
				in.aim_position = aim;
				if (aim_unmap.active) {
					in.aim_position = pattern_unmap_point2d(in.aim_position, marker.get_origin(), aim_unmap.map);
				}
			} else if (!helper_aimed_target_group.is_empty()) {
				// Nobody in the group is a moment of the game (the player just
				// died), not a mistake: no bullets, no error.
				aim_group_empty = true;
				if (!quiet) {
					warn_nobody_to_aim_at();
				}
				return PatternSlots2D();
			}
			break;
		case PATTERN_FROM_HELPER_CORRIDOR:
			// Corridor is aimed by design (AIMED_TRAP preset flows through
			// here): prefer the live target, fall back to the static aim
			// direction (preview still shows the wall outside the tree).
			in.corridor_aim = resolve_corridor_aim(helper_corridor_aim_direction, marker.get_origin());
			if (aim_unmap.active) {
				in.corridor_aim = pattern_unmap_direction2d(in.corridor_aim, aim_unmap.map);
			}
			break;
		case PATTERN_FROM_HELPER_PATH2D:
			path_pts = sample_path2d_polyline(quiet || shot_reports_muted);
			in.path_points = &path_pts;
			break;
		default:
			break;
	}
	// The preview's generation says nothing (a legal knob state the generator
	// refuses draws no preview; the shot reports it). Only the generator
	// runs in the scope: the scene inputs above (user code) keep their reports.
	const PatternQuietScope2D quiet_scope(quiet);
	if (shot_modifiers.changes_pattern()) {
		PatternKnobs2D knobs = *this;
		shot_modifiers.apply_to_pattern(knobs);
		return knobs.generate_raw(in);
	}
	return generate_raw(in);
}

bool PatternSpawner2D::take_shot_modifiers(const ShotModifierSum2D &sum) {
	const bool looks_different = !sum.same_pattern(shot_modifiers);
	shot_modifiers = sum;
	if (cadence.fire_rate != sum.fire_rate_scale) {
		cadence.fire_rate = sum.fire_rate_scale;
		cadence.clamp_wait_to_settings(); // a faster trigger never waits out the old, longer interval
	}
	return looks_different;
}

// ---- Pattern bake cache ----------------------------------------------------

void PatternSpawner2D::mark_pattern_dirty() {
	++pattern_version;
}

void PatternSpawner2D::on_pattern_changed() {
	mark_pattern_dirty();
	if (pattern_batch_depth > 0) {
		pattern_batch_dirty = true;
		return;
	}
	rebuild_preview();
}

void PatternSpawner2D::begin_pattern_batch() {
	++pattern_batch_depth;
}

void PatternSpawner2D::end_pattern_batch() {
	if (pattern_batch_depth > 0 && --pattern_batch_depth == 0 && pattern_batch_dirty) {
		pattern_batch_dirty = false;
		rebuild_preview();
	}
}

// Own properties a pattern-list entry or preset may touch: helper_*, spin_*,
// pattern_source (+ the payload key for entries: spawn_data for bullets). Read from ClassDB so new knobs
// are covered without a hand-kept list: the spawner's class and its plugin
// bases (the walk stops at the engine's Node2D).
static void collect_pattern_state_property_names(const StringName &cls, const String &payload, bool reset_only, std::vector<StringName> &r_names) {
	r_names.clear();
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	TypedArray<Dictionary> props;
	for (StringName c = cls; !c.is_empty() && c != Node2D::get_class_static(); c = class_db->get_parent_class(c)) {
		props.append_array(class_db->class_get_property_list(c, true));
	}
	for (int i = 0; i < props.size(); ++i) {
		const Dictionary p = props[i];
		const String name = p.get("name", String());
		const int usage = (int)p.get("usage", 0);
		if ((usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) != 0) {
			continue;
		}
		const bool knob = name.begins_with("helper_") || name.begins_with("spin_") || name == "pattern_source";
		if (!knob && !(!payload.is_empty() && name == payload)) {
			continue;
		}
		if (reset_only) {
			// Presets keep wiring (node paths, user arrays) and the Transform
			// subgroup (skip indices; the scales/offset are not helper_*).
			const int type = (int)p.get("type", 0);
			if (type != Variant::INT && type != Variant::FLOAT && type != Variant::BOOL && type != Variant::VECTOR2) {
				continue;
			}
		}
		r_names.push_back(StringName(name));
	}
}

// Every PATTERN_KNOB row: their values are snapshotted as a native
// PatternKnobs2D copy, never by name.
static bool is_pattern_table_knob(const StringName &name) {
	static const std::unordered_set<std::string> knobs = {
#define PATTERN_SUBGROUP(TITLE, PREFIX)
#define PATTERN_PROPERTY(VTYPE, NAME, HINT, HINT_STRING, SETTER, GETTER)
#define PATTERN_KNOB(PTYPE, CTYPE, VTYPE, NAME, C1, A1, B1, M1, C2, A2, B2, M2, NOTIFY, HINT, HINT_STRING) #NAME,
#include "patterns/pattern_knob_table2d.inc"
#undef PATTERN_SUBGROUP
#undef PATTERN_PROPERTY
#undef PATTERN_KNOB
	};
	return knobs.count(String(name).utf8().get_data()) != 0;
}

// The class property lists never change after registration: walk ClassDB
// once per (class, payload, mode). The walk cost ~0.5 ms per call (455
// properties on a BulletSpawner2D), twice per override shot.
// with_table_knobs = false leaves out the PATTERN_KNOB rows.
static const std::vector<StringName> &pattern_state_property_names(const StringName &cls, const String &payload, bool reset_only, bool with_table_knobs) {
	static std::map<std::string, std::vector<StringName>> cache;
	const std::string key = (String(cls) + "|" + payload + "|" + (reset_only ? "1" : "0") + (with_table_knobs ? "1" : "0")).utf8().get_data();
	auto it = cache.find(key);
	if (it != cache.end()) {
		return it->second;
	}
	std::vector<StringName> names;
	collect_pattern_state_property_names(cls, payload, reset_only, names);
	if (!with_table_knobs) {
		names.erase(std::remove_if(names.begin(), names.end(), is_pattern_table_knob), names.end());
	}
	return cache.emplace(key, std::move(names)).first->second;
}

// Fills `out` in place: a snapshot is never move-assigned (the pinned
// godot-cpp builds a moved Dictionary over the old one without destroying
// it: every pattern-list entry and shoot_once_with leaked one, and with it
// whatever it held).
void PatternSpawner2D::snapshot_pattern_state(PatternStateSnapshot2D &out) const {
	out.knobs = *this;
	out.others.clear();
	for (const StringName &name : pattern_state_property_names(get_class(), String(payload_key()), false, false)) {
		out.others[name] = get(name);
	}
}

bool PatternSpawner2D::restore_pattern_state(const PatternStateSnapshot2D &saved, const PatternStateSnapshot2D &applied) {
	const uint64_t self_id = get_instance_id();
	begin_pattern_batch();
	// A knob goes back when the entry changed it and it still differs (a
	// handler that set it back already did the job).
#define PATTERN_SUBGROUP(TITLE, PREFIX)
#define PATTERN_PROPERTY(VTYPE, NAME, HINT, HINT_STRING, SETTER, GETTER)
#define PATTERN_KNOB(PTYPE, CTYPE, VTYPE, NAME, C1, A1, B1, M1, C2, A2, B2, M2, NOTIFY, HINT, HINT_STRING) \
	if (!(applied.knobs.NAME == saved.knobs.NAME) && !(NAME == saved.knobs.NAME)) {                        \
		set_##NAME(static_cast<CTYPE>(saved.knobs.NAME));                                                  \
	}
#include "patterns/pattern_knob_table2d.inc"
#undef PATTERN_SUBGROUP
#undef PATTERN_PROPERTY
#undef PATTERN_KNOB
	const Array keys = saved.others.keys();
	for (int i = 0; i < keys.size(); ++i) {
		const StringName name = keys[i];
		const Variant before = saved.others[name];
		if (applied.others[name] != before && get(name) != before) {
			// The setter drops what a shot handler put there: its last Ref
			// may run a script that frees this spawner. Inside the user-code
			// scope that free is queued, and a queued spawner is gone from
			// here on (the twin of apply_settings / restore_settings).
			run_user_code2d([&]() { set(name, before); });
			if (user_code_freed2d(this, self_id)) {
				return false;
			}
		}
	}
	end_pattern_batch();
	return true;
}

void PatternSpawner2D::reset_pattern_knobs_to_defaults() {
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	begin_pattern_batch();
	for (const StringName &name : pattern_state_property_names(get_class(), String(), true, true)) {
		const Variant def = class_db->class_get_property_default_value(get_class(), name);
		if (def.get_type() != Variant::NIL && get(name) != def) {
			set(name, def);
		}
	}
	end_pattern_batch();
}

// Sources whose raw transforms read state OTHER than the marker + the
// spawner's own properties (child nodes, a target, a Path2D curve, a user
// array that can be mutated in place) are always regenerated: the registry
// flags them (reads_external_state). Everything else is classified by
// probing (PatternBakeCache2D::classify).
static bool pattern_source_reads_external_state(int source) {
	return pattern_shape_reads_external_state2d(source);
}

void PatternSpawner2D::resolve_raw_pattern(Node2D *base, const Transform2D &marker, real_t mirror_sign, bool quiet, std::vector<Transform2D> &r_raw) const {
	const bool cache_on = pattern_cache_mode == PATTERN_CACHE_AUTO && !pattern_cache_bypass;
	// The mirror picks the bake (a mirrored telegraph aim shares the mirrored
	// shot's): a channel never mixes windings.
	const int channel = mirror_sign < 0.0 ? PatternBakeCache2D::CHANNEL_MIRRORED_SHOT : (quiet ? PatternBakeCache2D::CHANNEL_PREVIEW : PatternBakeCache2D::CHANNEL_SHOT);
	const PatternBakeCache2D::Generator generate = [this, base, mirror_sign](const Transform2D &m, bool q, std::vector<Transform2D> &r_out) {
		// Native end to end: no Variant per bullet between the generator
		// and the bake cache.
		r_out = generate_raw_pattern(base, m, mirror_sign, q);
	};
	pattern_cache.resolve(channel, pattern_cache_version2d(pattern_version), cache_on, pattern_source_reads_external_state(pattern_source), marker, quiet, generate, r_raw, String((String(get_class()) + ": pattern cache mismatch (pattern_source ")) + itos(pattern_source));
}

bool PatternSpawner2D::preview_survives_marker_move(const Transform2D &old_marker, const Transform2D &new_marker) const {
	return pattern_cache.survives_marker_move(pattern_cache_version2d(pattern_version), pattern_cache_mode == PATTERN_CACHE_AUTO, old_marker, new_marker);
}

PatternSpawner2D::PatternCacheMode PatternSpawner2D::get_pattern_cache_mode() const {
	return static_cast<PatternCacheMode>(pattern_cache_mode);
}

void PatternSpawner2D::set_pattern_cache_mode(PatternCacheMode value) {
	if (value < PATTERN_CACHE_AUTO || value > PATTERN_CACHE_OFF) {
		UtilityFunctions::push_error((String(get_class()) + ": pattern_cache_mode must be 0 (Auto) or 1 (Off), keeping the old value."));
		return;
	}
	pattern_cache_mode = value;
	mark_pattern_dirty();
}

Dictionary PatternSpawner2D::debug_get_pattern_cache_info() const {
	Dictionary d;
	d["hits"] = (int64_t)pattern_cache.hits;
	d["misses"] = (int64_t)pattern_cache.misses;
	d["bakes"] = (int64_t)pattern_cache.bakes;
	d["version"] = (int64_t)pattern_version;
	d["shot_class"] = pattern_cache.motion_class(PatternBakeCache2D::CHANNEL_SHOT, pattern_cache_version2d(pattern_version));
	d["preview_class"] = pattern_cache.motion_class(PatternBakeCache2D::CHANNEL_PREVIEW, pattern_cache_version2d(pattern_version));
	return d;
}

TypedArray<Transform2D> PatternSpawner2D::debug_collect_spawn_transforms_uncached() const {
	pattern_cache_bypass = true;
	const TypedArray<Transform2D> out = collect_spawn_transforms_impl(false);
	pattern_cache_bypass = false;
	return out;
}

void PatternSpawner2D::debug_set_pattern_cache_verify(bool enabled) {
	PatternBakeCache2D::verify = enabled;
}

bool PatternSpawner2D::debug_get_pattern_cache_verify() {
	return PatternBakeCache2D::verify;
}

bool PatternSpawner2D::split_node_scale(const Transform2D &frame, Transform2D &r_unscaled, Transform2D &r_map) const {
	return pattern_split_frame_scale2d((int)pattern_source, frame, r_unscaled, r_map);
}

void PatternSpawner2D::collect_spawn_transforms_native(bool quiet, std::vector<Transform2D> &r_out, bool suppress_spin) const {
	r_out.clear();
	// The one user-code point of a collect, before any node is resolved.
	if (!snapshot_aim_velocity()) {
		return; // its script freed this spawner
	}
	Node2D *base = get_effective_generator();
	if (base == nullptr || !base->is_inside_tree()) {
		// Outside the tree there is no valid global transform; report loudly
		// for real shots, stay silent for the preview.
		if (!quiet && !shot_reports_muted) {
			UtilityFunctions::push_error((String(get_class()) + "::collect_spawn_transforms: spawner is outside the scene tree."));
		}
		return;
	}
	// The generator's transform, or the shoot_from pose for that one shot.
	// Its scale scales the whole pattern (split_node_scale): the generators
	// and the bake cache see the unscaled frame, the raw slots take the map.
	const Transform2D frame = shot_marker();
	if (quiet && !frame.is_finite()) {
		// The preview draws nothing for a broken generator transform, like the
		// shot fires nothing; only a shot reports it (its dirty check never
		// settles on NaN, so the preview would report once per frame).
		return;
	}
	Transform2D marker = frame;
	Transform2D node_map;
	const bool node_scaled = split_node_scale(frame, marker, node_map);
	const Vector2 base_origin = marker.get_origin();
	// Burst mirror sign, applied to the generators' WINDING (angle_step) as
	// well as the emitter spin below. -1 reverses a spiral/multispiral/
	// counter-spiral so the arms sweep the other way, which is what
	// "mirror" actually promises; the previous code only negated the spin, so
	// a mirrored spiral wound identically and merely pointed the opposite
	// way. Always 1 outside a mirrored burst shot, so every other path is
	// bit-identical to before. The preview gizmo never mirrors (it draws the
	// pattern, not one shot of a burst; a rebuild during a mirrored shot
	// would otherwise freeze the mirrored winding into it).
	const bool mirrored_shot = cadence.burst_alternate_mirror && cadence.burst_mirror_next && !suppress_spin;
	const real_t mirror_sign = mirrored_shot ? (real_t)-1.0 : (real_t)1.0;
	std::vector<Transform2D> raw;
	{
		// Aims are mapped into the unscaled frame for this generation only
		// (restored after: user code inside may run a nested collect).
		const AimUnmapScope2D aim_scope(aim_unmap, node_scaled, node_map);
		resolve_raw_pattern(base, marker, mirror_sign, quiet, raw);
	}
	if (node_scaled) {
		pattern_apply_frame_map2d(raw, base_origin, node_map);
	}
	// Spin first, then scale: both pivot around the generator origin, so a
	// spinning emitter orbits positions and turns facings together while the
	// scale pass keeps working exactly as before (identity at 1.0).
	// Burst mirror flips chirality every other burst volley (fan/spiral
	// rhythm without scripting): negate the spin contribution for this
	// volley only — the stored spin_angle_deg keeps advancing untouched.
	// preview_suppress_spin is set while snapshotting the gizmo so the
	// geometry is stored unspun and the layer can apply the angle at draw
	// time instead (see PatternPreviewDraw2D::set_pose). Without this, an
	// advancing spin angle changed the geometry every frame and forced a
	// full 10k-element rebuild per frame.
	real_t spin_radians = 0.0;
	if (!suppress_spin) {
		spin_radians = Math::deg_to_rad((real_t)(spin.angle_deg + (shot_pose_active ? shot_pose_extra_spin_deg : 0.0)));
		if (mirrored_shot) {
			spin_radians = -spin_radians;
		}
	}
	// Finite-guarded: a corrupted scale degrades to identity instead of
	// NaN-poisoning the whole volley (setters reject non-finite values, this
	// covers hand-built state).
	const real_t pattern_factor = Math::is_finite(pattern_scale) ? (real_t)pattern_scale : 1.0f;
	const real_t local_factor = Math::is_finite(transforms_scale) ? (real_t)transforms_scale : 1.0f;
	// Spin + pattern scale folded into one matrix (PatternPose2D): one trig
	// pair per volley, exact for mirrored/sheared bases. Trivial or
	// degenerate inputs leave the slot raw: trivial is already correct, and
	// degenerate inputs stay visible to the downstream finite guards (which
	// fail loud) instead of being silently rewritten.
	bool spin_scale_ok = false;
	const Transform2D spin_scale_mx = PatternPose2D::make_spin_scale_matrix(base_origin, spin_radians, pattern_factor, spin_scale_ok);
	const bool use_spin_scale_mx = spin_scale_ok && !PatternPose2D::spin_is_trivial(spin_radians, pattern_factor);
	// Negative space (post spin/scale so indexes match the preview): carve
	// dodge doors or bullet text out of any helper layout. Same contract as
	// BulletPatterns2D::helper_apply_skip_indices (OOB ignored, warned once).
	const int raw_count = (int)raw.size();
	bool any_skip = false;
	if (!helper_skip_indices.is_empty() && pattern_source >= PATTERN_FROM_HELPER_GRID) {
		bool out_of_range = false;
		any_skip = PatternPose2D::build_skip_mask(helper_skip_indices, raw_count, skip_mask_scratch, out_of_range);
		// Once per (pattern version, bullet count), never from the preview:
		// the shot path would otherwise warn every volley.
		if (out_of_range && !quiet) {
			WarnOnce2D::warn(get_instance_id(), kWarnSkipIndexOutOfRange, (int64_t)pattern_version, raw_count,
					(String(get_class()) + ": helper_skip_indices holds an index outside 0..") + itos(raw_count - 1) + "; it is ignored.");
		}
	}
	PatternPose2D::pose(raw, spin_scale_mx, use_spin_scale_mx, any_skip ? &skip_mask_scratch : nullptr, local_factor, r_out);
	arrange_slots(base_origin, r_out);
}

TypedArray<Transform2D> PatternSpawner2D::collect_spawn_transforms_impl(bool quiet, bool suppress_spin) const {
	// Script-facing form: one boxing pass at the very end (the shot path uses
	// collect_spawn_transforms_native directly and never boxes).
	collect_spawn_transforms_native(quiet, collect_scratch, suppress_spin);
	TypedArray<Transform2D> transforms;
	transforms.resize((int)collect_scratch.size());
	for (int i = 0; i < (int)collect_scratch.size(); ++i) {
		transforms[i] = collect_scratch[i];
	}
	return transforms;
}

} // namespace BlastBullets2D
