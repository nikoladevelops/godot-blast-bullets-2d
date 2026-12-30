// BulletSpawner2D (split from bullet_spawner2d.cpp, same class):
// Bullet Patterns inspector surface: pattern_source, amount, transform
// knobs and every helper_<shape>_* accessor (validate -> store ->
// on_pattern_changed), plus apply_pattern_preset (batched raw writes).

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "patterns/pattern_knob_checks2d.hpp"

using namespace godot;

namespace BlastBullets2D {

double PatternSpawner2D::get_pattern_scale() const {
	return pattern_scale;
}

void PatternSpawner2D::set_pattern_scale(double value) {
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error((String(get_class()) + ": pattern_scale must be finite, keeping the old value."));
		return;
	}
	pattern_scale = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_transforms_scale() const {
	return transforms_scale;
}

void PatternSpawner2D::set_transforms_scale(double value) {
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error((String(get_class()) + ": transforms_scale must be finite, keeping the old value."));
		return;
	}
	transforms_scale = value;
	on_pattern_changed();
}

Vector2 PatternSpawner2D::get_spawn_position_offset() const {
	return spawn_position_offset;
}

void PatternSpawner2D::set_spawn_position_offset(const Vector2 &value) {
	if (!value.is_finite()) {
		UtilityFunctions::push_error((String(get_class()) + ": spawn_position_offset must be finite (NaN/Inf would poison bullet movement), keeping the old value."));
		return;
	}
	spawn_position_offset = value;
	// The preview draws the muzzle offset through the layer pose.
	set_preview_pose(spin.angle_deg);
}

PatternSpawner2D::SpawnOffsetSpace PatternSpawner2D::get_spawn_position_offset_space() const { return static_cast<SpawnOffsetSpace>(spawn_position_offset_space); }

void PatternSpawner2D::set_spawn_position_offset_space(SpawnOffsetSpace value) {
	if (value < SPAWN_OFFSET_GLOBAL || value > SPAWN_OFFSET_LOCAL) {
		UtilityFunctions::push_error((String(get_class()) + ": spawn_position_offset_space must be 0 (Global) or 1 (Local), keeping the old value."));
		return;
	}
	spawn_position_offset_space = value;
	set_preview_pose(spin.angle_deg);
}

PatternSpawner2D::PatternSource PatternSpawner2D::get_pattern_source() const {
	return pattern_source;
}

void PatternSpawner2D::set_pattern_source(PatternSource value) {
	if (value < PATTERN_FROM_CHILDREN || value >= PATTERN_FROM_LAST) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid pattern_source, keeping the old value."));
		return;
	}
	// Validate first: a rejected (or same-value) write is not a configuration
	// change and must not reset the auto-fire error latch.
	if (value == pattern_source) {
		return;
	}
	on_config_changed();
	pattern_source = value;
	// The visible helper_* option groups depend on this mode: refresh the
	// inspector immediately, otherwise the new mode's options stay hidden
	// until the selection is re-clicked (see _validate_property).
	notify_property_list_changed();
	update_preview_process_state();
	on_pattern_changed();
}

NodePath PatternSpawner2D::get_helper_aimed_target_path() const {
	return assigned_path_now(helper_aimed_target, helper_aimed_target_id, helper_aimed_target_path);
}

void PatternSpawner2D::set_helper_aimed_target_path(const NodePath &p_path) {
	if (!node_path_type_ok<Node2D>(this, p_path, "helper_aimed_target", "Node2D")) {
		return;
	}
	// A same-path write still re-resolves the cache but is not a
	// configuration change (it keeps the auto-fire error latch).
	if (p_path != helper_aimed_target_path) {
		on_config_changed();
	}
	helper_aimed_target_path = p_path;
	helper_aimed_target = nullptr;
	helper_aimed_target_id = 0;
	if (!helper_aimed_target_path.is_empty() && is_inside_tree()) {
		Node2D *resolved = resolve_node_path(this, helper_aimed_target_path, helper_aimed_target);
		helper_aimed_target_id = resolved != nullptr ? resolved->get_instance_id() : 0;
		if (resolved == nullptr)
			helper_aimed_target = nullptr;
	}
	on_pattern_changed();
}

Node2D *PatternSpawner2D::get_helper_aimed_target() const {
	return validate_cached_node(this, helper_aimed_target_path, helper_aimed_target, helper_aimed_target_id);
}

void PatternSpawner2D::set_helper_aimed_target(Node2D *target) {
	const NodeAssignment2D<Node2D> before(this, helper_aimed_target_path, helper_aimed_target, helper_aimed_target_id);
	assign_node_to_path(this, target, helper_aimed_target_path, helper_aimed_target);
	helper_aimed_target_id = target != nullptr ? target->get_instance_id() : 0;
	if (target == nullptr)
		helper_aimed_target = nullptr;
	if (before.changed_to(target, helper_aimed_target_path)) {
		on_config_changed();
	}
	on_pattern_changed();
}

StringName PatternSpawner2D::get_helper_aimed_target_group() const { return helper_aimed_target_group; }

void PatternSpawner2D::set_helper_aimed_target_group(const StringName &value) {
	if (value == helper_aimed_target_group) {
		return;
	}
	on_config_changed();
	helper_aimed_target_group = value;
	on_pattern_changed();
}

Node2D *PatternSpawner2D::resolve_aimed_target() const {
	if (Node2D *assigned = get_helper_aimed_target()) {
		return assigned;
	}
	if ((turret_id || actor_id) && helper_aimed_target_group.is_empty() && helper_aimed_target_path.is_empty()) {
		const Variant aim = get_turret_target();
		return aim.get_type() == Variant::OBJECT ? Object::cast_to<Node2D>((Object *)aim) : nullptr;
	}
	if (helper_aimed_target_group.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	Node2D *generator = get_effective_generator();
	const Vector2 from = shot_pose_active ? shot_pose.get_origin() : (generator != nullptr && generator->is_inside_tree() ? generator->get_global_position() : get_global_position());
	const World2D *world = target_world();
	const TypedArray<Node> members = get_tree()->get_nodes_in_group(helper_aimed_target_group);
	Node2D *nearest = nullptr;
	double nearest_distance = 0.0;
	for (int64_t i = 0; i < members.size(); ++i) {
		Node2D *node = Object::cast_to<Node2D>((Object *)members[i]);
		Vector2 position;
		// The spawner and whoever carries it are never aimed at (an enemy's
		// gun aiming at the group its own enemy is in).
		if (!target_node_usable2d(node, world, position) || node == this || node->is_ancestor_of(const_cast<PatternSpawner2D *>(this))) {
			continue;
		}
		const double dx = (double)position.x - (double)from.x;
		const double dy = (double)position.y - (double)from.y;
		const double distance = dx * dx + dy * dy;
		if (nearest == nullptr || distance < nearest_distance) {
			nearest = node;
			nearest_distance = distance;
		}
	}
	return nearest;
}

// New danmaku helper setters: same finite/range contract as the existing
// helpers (reject + keep old, rebuild preview on success).
TypedArray<Transform2D> PatternSpawner2D::get_helper_custom_transforms() const { return helper_custom_transforms; }

void PatternSpawner2D::set_helper_custom_transforms(const TypedArray<Transform2D> &value) {
	// Validate first: a rejected write is not a configuration change and must
	// not reset the auto-fire error latch.
	if (const String problem = pattern_custom_transforms_problem2d(value, pattern_max_bullets()); !problem.is_empty()) {
		pattern_knob_reject2d("helper_custom_transforms", problem, get_class());
		return;
	}
	on_config_changed();
	helper_custom_transforms = value;
	on_pattern_changed();
}

PackedFloat32Array PatternSpawner2D::get_helper_outline_layer_scales() const { return helper_outline_layer_scales; }

void PatternSpawner2D::set_helper_outline_layer_scales(const PackedFloat32Array &value) {
	if (const char *problem = pattern_layer_scales_problem2d(value, kMaxOutlineLayers)) {
		pattern_knob_reject2d("helper_outline_layer_scales", problem, get_class());
		return;
	}
	helper_outline_layer_scales = value;
	on_pattern_changed();
}

NodePath PatternSpawner2D::get_helper_path2d_path() const { return assigned_path_now(helper_path2d_cache, helper_path2d_id, helper_path2d_path); }

void PatternSpawner2D::set_helper_path2d_path(const NodePath &p_path) {
	if (!node_path_type_ok<Path2D>(this, p_path, "helper_path2d_path", "Path2D")) {
		return;
	}
	// A same-path write still re-resolves the cache but is not a
	// configuration change (it keeps the auto-fire error latch).
	if (p_path != helper_path2d_path) {
		on_config_changed();
	}
	helper_path2d_path = p_path;
	helper_path2d_cache = nullptr;
	helper_path2d_id = 0;
	if (!helper_path2d_path.is_empty() && is_inside_tree()) {
		Node *node = get_node_or_null(helper_path2d_path);
		if (node != nullptr) {
			Node *resolved = resolve_node_path(this, helper_path2d_path, helper_path2d_cache);
			helper_path2d_id = resolved != nullptr ? resolved->get_instance_id() : 0;
			if (resolved == nullptr)
				helper_path2d_cache = nullptr;
		}
	}
	on_pattern_changed();
}

PatternSpawner2D::Path2DSpace PatternSpawner2D::get_helper_path2d_space() const { return (Path2DSpace)helper_path2d_space; }

void PatternSpawner2D::set_helper_path2d_space(Path2DSpace value) {
	if (value < PATH2D_SPACE_FOLLOW_GENERATOR || value > PATH2D_SPACE_AT_PATH2D) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid helper_path2d_space, keeping the old value."));
		return;
	}
	if (helper_path2d_space == (int)value) {
		return; // unchanged: no rebake, the auto-fire latch stays
	}
	helper_path2d_space = (int)value;
	on_config_changed();
	on_pattern_changed();
}

Node *PatternSpawner2D::get_helper_path2d_node() const {
	// ObjectDB-first validation: with an empty path or outside the tree the
	// resolve returns the cache untouched, which may dangle after a free.
	return validate_cached_node(this, helper_path2d_path, helper_path2d_cache, helper_path2d_id);
}

void PatternSpawner2D::set_helper_path2d_node(Node *node) {
	// The same rule (and wording) as helper_path2d_path: only a Path2D.
	if (node != nullptr && Object::cast_to<Path2D>(node) == nullptr) {
		UtilityFunctions::push_error(String(get_class()) + ": helper_path2d_path must point to a Path2D, keeping the old value.");
		return;
	}
	const NodeAssignment2D<Node> before(this, helper_path2d_path, helper_path2d_cache, helper_path2d_id);
	assign_node_to_path(this, node, helper_path2d_path, helper_path2d_cache);
	helper_path2d_id = node != nullptr ? node->get_instance_id() : 0;
	if (node == nullptr)
		helper_path2d_cache = nullptr;
	if (before.changed_to(node, helper_path2d_path)) {
		on_config_changed();
	}
	on_pattern_changed();
}

PatternSpawner2D::Path2DDistribution PatternSpawner2D::get_helper_path2d_distribution() const { return (Path2DDistribution)helper_path2d_distribution; }

void PatternSpawner2D::set_helper_path2d_distribution(Path2DDistribution value) {
	if (value < PATH2D_DISTRIBUTION_FIXED_SPACING || value > PATH2D_DISTRIBUTION_EVEN) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid helper_path2d_distribution, keeping the old value."));
		return;
	}
	if (helper_path2d_distribution == (int)value) {
		return; // unchanged: no rebake, the auto-fire latch stays
	}
	helper_path2d_distribution = (int)value;
	on_config_changed();
	// Spacing/anchor/overflow visibility depends on this mode.
	notify_property_list_changed();
	on_pattern_changed();
}

PatternSpawner2D::Path2DOverflow PatternSpawner2D::get_helper_path2d_overflow() const { return (Path2DOverflow)helper_path2d_overflow; }

void PatternSpawner2D::set_helper_path2d_overflow(Path2DOverflow value) {
	if (value < PATH2D_OVERFLOW_CLAMP || value > PATH2D_OVERFLOW_SHRINK_TO_FIT) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid helper_path2d_overflow, keeping the old value."));
		return;
	}
	if (helper_path2d_overflow == (int)value) {
		return; // unchanged: no rebake, the auto-fire latch stays
	}
	helper_path2d_overflow = (int)value;
	on_config_changed();
	on_pattern_changed();
}

PatternSpawner2D::Path2DAnchor PatternSpawner2D::get_helper_path2d_anchor() const { return (Path2DAnchor)helper_path2d_anchor; }

void PatternSpawner2D::set_helper_path2d_anchor(Path2DAnchor value) {
	if (value < PATH2D_ANCHOR_START || value > PATH2D_ANCHOR_END) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid helper_path2d_anchor, keeping the old value."));
		return;
	}
	if (helper_path2d_anchor == (int)value) {
		return; // unchanged: no rebake, the auto-fire latch stays
	}
	helper_path2d_anchor = (int)value;
	on_config_changed();
	on_pattern_changed();
}

PatternSpawner2D::Path2DFacing PatternSpawner2D::get_helper_path2d_facing() const { return (Path2DFacing)helper_path2d_facing; }

void PatternSpawner2D::set_helper_path2d_facing(Path2DFacing value) {
	if (value < PATH2D_FACING_ALONG_PATH || value > PATH2D_FACING_NORMAL_M90) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid helper_path2d_facing, keeping the old value."));
		return;
	}
	if (helper_path2d_facing == (int)value) {
		return; // unchanged: no rebake, the auto-fire latch stays
	}
	helper_path2d_facing = (int)value;
	on_config_changed();
	on_pattern_changed();
}

void PatternSpawner2D::apply_pattern_preset(int preset) {
	// Out-of-range presets used to fall into `default:` and silently no-op.
	// Fail loud instead so a typo'd sequence entry is visible immediately.
	if (preset < (int)BulletPatterns2D::PATTERN_PRESET_CUSTOM || preset > (int)BulletPatterns2D::PATTERN_PRESET_TERRAIN_CREST) {
		UtilityFunctions::push_error((String(get_class()) + "::apply_pattern_preset: preset out of range, nothing applied."));
		return;
	}
	if (preset == (int)BulletPatterns2D::PATTERN_PRESET_CUSTOM) {
		return; // "no preset": nothing to apply
	}
	// A preset must not leave knobs its own setters refuse: under a lowered
	// BulletPatterns2D.max_bullets_per_pattern the spawner could never fire.
	{
		PatternKnobs2D preview;
		PatternPresetResult2D ignored;
		preview.write_preset_knobs(preset, ignored);
		const int64_t needs = Math::max((int64_t)preview.helper_bullets_amount, (int64_t)preview.helper_custom_transforms.size());
		if (needs > (int64_t)pattern_max_bullets()) {
			UtilityFunctions::push_error(String(get_class()) + "::apply_pattern_preset: the preset fires " + String::num_int64(needs) + " bullets, more than BulletPatterns2D.max_bullets_per_pattern (" + String::num_int64(pattern_max_bullets()) + "), nothing applied.");
			return;
		}
	}
	// Clean preset: every Bullet Patterns knob (except the Transform subgroup
	// and node/array wiring) and Spin start from their defaults, so the same
	// preset always gives the same pattern. One preview rebuild at the end.
	begin_pattern_batch();
	reset_pattern_knobs_to_defaults();
	// Clean includes where an earlier spin left the pattern: the same preset
	// always fires the same pattern.
	spin.reset();
	// The preset table lives in the patterns module (pattern_presets2d.cpp);
	// ids are range-checked above, so every remaining id writes.
	PatternPresetResult2D applied;
	if (write_preset_knobs(preset, applied)) {
		pattern_source = (PatternSource)applied.source;
	}
	if (applied.spin_enabled) {
		spin.enabled = true;
		spin.speed_deg_per_sec = applied.spin_speed_deg_per_sec;
	}
	notify_property_list_changed();
	on_config_changed();
	on_pattern_changed();
	end_pattern_batch();
	// Presets write members raw (batched: per-write setters would rebuild the
	// preview ~20 times). The one side effect that cannot wait is process
	// state: spin presets must wake _process, or the spin never advances on
	// an otherwise idle spawner. Editor-guarded: the preview owns processing
	// in the editor.
	refresh_process_state_editor_guarded();
}

// ---- Table-driven knobs (patterns/pattern_knob_table2d.inc) ----------------
// One getter + one validating setter per PATTERN_KNOB row. A failing check
// rejects with the row's message and keeps the old value; an accepted value
// re-gates the inspector when the row says so, then refreshes the pattern.
#define PATTERN_SUBGROUP(TITLE, PREFIX)
#define PATTERN_PROPERTY(VTYPE, NAME, HINT, HINT_STRING, SETTER, GETTER)
#define PATTERN_KNOB(PTYPE, CTYPE, VTYPE, NAME, C1, A1, B1, M1, C2, A2, B2, M2, NOTIFY, HINT, HINT_STRING) \
	CTYPE PatternSpawner2D::get_##NAME() const {                                                           \
		return static_cast<CTYPE>(NAME);                                                                   \
	}                                                                                                      \
	void PatternSpawner2D::set_##NAME(PTYPE value) {                                                       \
		if (!PatternKnobCheck2D::FITS(value, NAME)) {                                                      \
			pattern_knob_reject2d(#NAME, PatternKnobCheck2D::FITS_INT_MESSAGE, get_class());               \
			return;                                                                                        \
		}                                                                                                  \
		if (PatternKnobCheck2D::C1(value, A1, B1)) {                                                       \
			pattern_knob_reject2d(#NAME, M1, get_class());                                                 \
			return;                                                                                        \
		}                                                                                                  \
		if (PatternKnobCheck2D::C2(value, A2, B2)) {                                                       \
			pattern_knob_reject2d(#NAME, M2, get_class());                                                 \
			return;                                                                                        \
		}                                                                                                  \
		if (NAME == (CTYPE)value) {                                                                        \
			return; /* unchanged: no rebake, no preview rebuild */                                         \
		}                                                                                                  \
		NAME = (CTYPE)value;                                                                               \
		if (NOTIFY) {                                                                                      \
			notify_property_list_changed();                                                                \
		}                                                                                                  \
		on_config_changed(); /* a real change re-arms the auto-fire error report */                        \
		on_pattern_changed();                                                                              \
	}
#include "patterns/pattern_knob_table2d.inc"
#undef PATTERN_SUBGROUP
#undef PATTERN_PROPERTY
#undef PATTERN_KNOB

} // namespace BlastBullets2D
