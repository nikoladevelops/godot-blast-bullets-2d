// BulletSpawner2D (split from bullet_spawner2d.cpp, same class):
// Pattern preview: snapshot + rebuild, zero-cost spin/move pose, dirty
// detection and the debug_* coincidence bindings used by tests.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/live_object2d.hpp"
#include "core/owned_node2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/user_code_scope2d.hpp"

using namespace godot;

namespace BlastBullets2D {

bool PatternSpawner2D::get_show_pattern_preview() const {
	return preview.show;
}

void PatternSpawner2D::set_show_pattern_preview(bool value) {
	preview.show = value;
	// _validate_property hides preview_* knobs while both toggles are off.
	notify_property_list_changed();
	// Same as the runtime toggle below: a runtime preview switched on while
	// the loop sleeps must wake it (marker moves refresh it there).
	if (!Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		refresh_process_state();
	}
	update_preview_process_state();
	on_pattern_changed();
}

bool PatternSpawner2D::get_show_preview_during_runtime() const {
	return preview.show_during_runtime;
}

void PatternSpawner2D::set_show_preview_during_runtime(bool value) {
	preview.show_during_runtime = value;
	notify_property_list_changed();
	// Runtime preview piggy-backs the shooting/spin/retarget loop: enabling
	// it mid-game while that loop sleeps must wake it, or the preview builds
	// once here and never refreshes marker moves afterwards.
	if (!Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		refresh_process_state();
	}
	update_preview_process_state();
	on_pattern_changed();
}

// Preview colours: a NaN channel would poison the draw (reject-and-keep
// like every other knob). Colours never touch geometry, so their setters
// rebuild the preview without bumping the pattern version (bake kept).
static bool preview_color_ok(const Object *self, const Color &value, const char *name) {
	if (Math::is_finite(value.r) && Math::is_finite(value.g) && Math::is_finite(value.b) && Math::is_finite(value.a)) {
		return true;
	}
	UtilityFunctions::push_error(String(self->get_class()) + ": " + name + " must be a finite colour, keeping the old value.");
	return false;
}

Color PatternSpawner2D::get_preview_dot_color() const {
	return preview.dot_color;
}

void PatternSpawner2D::set_preview_dot_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_dot_color")) {
		return;
	}
	preview.dot_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

Color PatternSpawner2D::get_preview_arrow_color() const {
	return preview.arrow_color;
}

void PatternSpawner2D::set_preview_arrow_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_arrow_color")) {
		return;
	}
	preview.arrow_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

Color PatternSpawner2D::get_preview_first_dot_color() const {
	return preview.first_dot_color;
}

void PatternSpawner2D::set_preview_first_dot_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_first_dot_color")) {
		return;
	}
	preview.first_dot_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

Color PatternSpawner2D::get_preview_path_color() const {
	return preview.path_color;
}

void PatternSpawner2D::set_preview_path_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_path_color")) {
		return;
	}
	preview.path_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

Color PatternSpawner2D::get_preview_layer_path_color() const {
	return preview.layer_path_color;
}

void PatternSpawner2D::set_preview_layer_path_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_layer_path_color")) {
		return;
	}
	preview.layer_path_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

double PatternSpawner2D::get_preview_path_width() const {
	return preview.path_width;
}

void PatternSpawner2D::set_preview_path_width(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_path_width must be finite and >= 0 (0 hides the track), keeping the old value."));
		return;
	}
	preview.path_width = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_dot_radius() const {
	return preview.dot_radius;
}

void PatternSpawner2D::set_preview_dot_radius(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_dot_radius must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.dot_radius = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_arrow_gap() const {
	return preview.arrow_gap;
}

void PatternSpawner2D::set_preview_arrow_gap(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_arrow_gap must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.arrow_gap = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_arrow_length() const {
	return preview.arrow_length;
}

void PatternSpawner2D::set_preview_arrow_length(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_arrow_length must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.arrow_length = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_arrow_width() const {
	return preview.arrow_width;
}

void PatternSpawner2D::set_preview_arrow_width(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_arrow_width must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.arrow_width = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_arrow_head_length() const {
	return preview.arrow_head_length;
}

void PatternSpawner2D::set_preview_arrow_head_length(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_arrow_head_length must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.arrow_head_length = value;
	on_pattern_changed();
}

double PatternSpawner2D::get_preview_arrow_head_width() const {
	return preview.arrow_head_width;
}

void PatternSpawner2D::set_preview_arrow_head_width(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_arrow_head_width must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.arrow_head_width = value;
	on_pattern_changed();
}

void PatternSpawner2D::set_preview_z_index(int value) {
	if (value < -4096 || value > 4096) {
		UtilityFunctions::push_error(String(get_class()) + ": preview_z_index must be between -4096 and 4096, keeping the old value.");
		return;
	}
	preview.z_index = value;
	apply_preview_z_order_to_layers();
}

void PatternSpawner2D::set_preview_z_as_relative(bool value) {
	preview.z_as_relative = value;
	apply_preview_z_order_to_layers();
}

void PatternSpawner2D::apply_preview_z_order(CanvasItem *layer) const {
	if (layer == nullptr) {
		return;
	}
	if (layer->get_z_index() != preview.z_index) {
		layer->set_z_index(preview.z_index);
	}
	if (layer->is_z_relative() != preview.z_as_relative) {
		layer->set_z_as_relative(preview.z_as_relative);
	}
}

void PatternSpawner2D::apply_preview_z_order_to_layers() {
	apply_preview_z_order(live_preview_dots());
	apply_preview_z_order(live_preview_arrows());
	apply_preview_z_order(resolve_graze_preview_layer(false));
}

bool PatternSpawner2D::get_preview_draw_collision_rings() const {
	return preview.draw_collision_rings;
}

void PatternSpawner2D::set_preview_draw_collision_rings(bool value) {
	preview.draw_collision_rings = value;
	on_pattern_changed();
}

Color PatternSpawner2D::get_preview_collision_ring_color() const {
	return preview.collision_ring_color;
}

void PatternSpawner2D::set_preview_collision_ring_color(const Color &value) {
	if (!preview_color_ok(this, value, "preview_collision_ring_color")) {
		return;
	}
	preview.collision_ring_color = value;
	rebuild_preview(); // appearance only: the pattern bake stays valid
}

double PatternSpawner2D::get_preview_collision_ring_width() const {
	return preview.collision_ring_width;
}

void PatternSpawner2D::set_preview_collision_ring_width(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": preview_collision_ring_width must be finite and >= 0, keeping the old value."));
		return;
	}
	preview.collision_ring_width = value;
	on_pattern_changed();
}

Array PatternSpawner2D::debug_get_layer_rings() const {
	return preview.last_layer_rings.duplicate();
}

void PatternSpawner2D::set_preview_nodes(Node2D *holder, PatternPreviewLayer2D *dots, PatternPreviewLayer2D *arrows) {
	preview.holder = holder;
	preview.dots_layer = dots;
	preview.arrows_layer = arrows;
	preview.holder_id = holder != nullptr ? holder->get_instance_id() : 0;
	preview.dots_layer_id = dots != nullptr ? dots->get_instance_id() : 0;
	preview.arrows_layer_id = arrows != nullptr ? arrows->get_instance_id() : 0;
}

PackedVector2Array PatternSpawner2D::debug_get_preview_dot_points() const {
	const PatternPreviewLayer2D *dots = live_preview_dots();
	if (dots == nullptr) {
		return PackedVector2Array();
	}
	return dots->dots;
}

Dictionary PatternSpawner2D::debug_get_preview_arrows() const {
	Dictionary out;
	const PatternPreviewLayer2D *arrows = live_preview_arrows();
	out["tails"] = arrows != nullptr ? arrows->arrow_tails : PackedVector2Array();
	out["dirs"] = arrows != nullptr ? arrows->arrow_dirs : PackedVector2Array();
	out["length"] = arrows != nullptr ? (double)arrows->arrow_length : 0.0;
	// A laser spawner's beams: their width and length from the muzzle (0 = none).
	out["beam_width"] = arrows != nullptr ? (double)arrows->arrow_band_width : 0.0;
	out["beam_length"] = arrows != nullptr ? (double)arrows->arrow_band_length : 0.0;
	return out;
}

PackedVector2Array PatternSpawner2D::debug_get_preview_track_points() const {
	const PatternPreviewLayer2D *dots = live_preview_dots();
	if (dots == nullptr) {
		return PackedVector2Array();
	}
	return dots->path_points;
}

bool PatternSpawner2D::debug_get_preview_track_closed() const {
	const PatternPreviewLayer2D *dots = live_preview_dots();
	return dots != nullptr && dots->path_closed;
}

// Debugging function: proves dots sit on the drawn geometry (base track or
// yellow rings — same center-scale rule on both sides). Point-to-segment
// match against the holder-local base track plus every stored ring: exact on
// sharp shapes, sub-pixel on dense sweeps. Because pairing is purely
// geometric, twist, caps and fill deals can never confuse it. Large
// deviation = factory/preview disagree (stale snapshot).
Dictionary PatternSpawner2D::debug_check_layer_coincidence(double tolerance_px) const {
	Dictionary out;
	out["checked"] = false;
	out["layers"] = 0;
	out["max_deviation_px"] = -1.0;
	out["mean_deviation_px"] = -1.0;
	out["ok"] = false;
	if (live_preview_dots() == nullptr) {
		return out;
	}
	const PackedVector2Array dots = preview.dots_layer->dots;
	if (dots.is_empty()) {
		return out;
	}
	if (!supports_outline_layout(pattern_source) || helper_outline_placement != (int)BulletPatterns2D::OUTLINE_LAYERS) {
		return out;
	}
	// Candidate segments: base track runs plus every stored ring run.
	// Runs split on INF separators; a run closes only when it is the sole
	// run and the track is flagged closed (multi-run tracks like flower
	// petals stay open). Every run boundary gets an explicit separator so
	// no phantom segment can bridge base into rings (or rings into each
	// other) and fake a near-match.
	PackedVector2Array guides;
	{
		const PackedVector2Array base = preview.dots_layer->path_points;
		Array base_runs;
		{
			PackedVector2Array cur;
			for (int k = 0; k < base.size(); ++k) {
				if (!base[k].is_finite()) {
					if (cur.size() >= 1) {
						base_runs.push_back(cur);
					}
					cur.clear();
					continue;
				}
				cur.push_back(base[k]);
			}
			if (cur.size() >= 1) {
				base_runs.push_back(cur);
			}
		}
		const bool close_base = preview.dots_layer->path_closed && base_runs.size() == 1;
		for (int r = 0; r < base_runs.size(); ++r) {
			const PackedVector2Array run = base_runs[r];
			for (int k = 0; k < run.size(); ++k) {
				guides.push_back(run[k]);
			}
			if (close_base && run.size() >= 2 && run[0].is_finite()) {
				guides.push_back(run[0]);
			}
			guides.push_back(Vector2(Math::INF, Math::INF));
		}
	}
	for (int i = 0; i < preview.last_layer_rings.size(); ++i) {
		const PackedVector2Array ring = preview.last_layer_rings[i];
		for (int k = 0; k < ring.size(); ++k) {
			guides.push_back(ring[k]);
		}
		guides.push_back(Vector2(Math::INF, Math::INF));
	}
	double max_dev = 0.0;
	double sum_dev = 0.0;
	int counted = 0;
	for (int i = 0; i < dots.size(); ++i) {
		if (!dots[i].is_finite()) {
			continue;
		}
		double best_d2 = 1e30;
		for (int k = 0; k + 1 < guides.size(); ++k) {
			const Vector2 a = guides[k];
			const Vector2 b = guides[k + 1];
			if (!a.is_finite() || !b.is_finite()) {
				continue;
			}
			const Vector2 ab = b - a;
			const double len_sq = (double)ab.length_squared();
			double t = (len_sq > 1e-12) ? (double)(dots[i] - a).dot(ab) / len_sq : 0.0;
			t = Math::clamp(t, 0.0, 1.0);
			const double d2 = dots[i].distance_squared_to(a + ab * (real_t)t);
			if (d2 < best_d2) {
				best_d2 = d2;
			}
		}
		if (!(best_d2 < 1e30) || !Math::is_finite(best_d2)) {
			continue;
		}
		const double dev = Math::sqrt(best_d2);
		max_dev = MAX(max_dev, dev);
		sum_dev += dev;
		counted++;
	}
	if (counted <= 0) {
		return out;
	}
	out["checked"] = true;
	out["layers"] = preview.last_layer_rings.size();
	out["max_deviation_px"] = max_dev;
	out["mean_deviation_px"] = sum_dev / (double)counted;
	out["ok"] = max_dev <= (double)tolerance_px;
	return out;
}

Dictionary PatternSpawner2D::debug_get_preview_stats() const {
	Dictionary d;
	d["rebuilds"] = (int64_t)preview.rebuild_count;
	d["last_rebuild_usec"] = (int64_t)preview.last_rebuild_usec;
	d["dots_draws"] = live_preview_dots() != nullptr ? preview.dots_layer->debug_draw_count : 0;
	d["arrows_draws"] = live_preview_arrows() != nullptr ? preview.arrows_layer->debug_draw_count : 0;
	// The glyph sizes the layers draw with (0 = hidden).
	const PatternPreviewLayer2D *dots = live_preview_dots();
	const PatternPreviewLayer2D *arrows = live_preview_arrows();
	d["dot_radius"] = dots != nullptr ? dots->dot_radius : 0.0f;
	d["arrow_length"] = arrows != nullptr ? arrows->arrow_length : 0.0f;
	d["arrow_width"] = arrows != nullptr ? arrows->arrow_width : 0.0f;
	d["arrow_head_length"] = arrows != nullptr ? arrows->arrow_head_length : 0.0f;
	d["arrow_head_width"] = arrows != nullptr ? arrows->arrow_head_width : 0.0f;
	return d;
}

bool PatternSpawner2D::preview_allowed_here() const {
	if (!is_inside_tree()) {
		return false;
	}
	if (Engine::get_singleton()->is_editor_hint()) {
		return true;
	}
	return preview.show_during_runtime;
}

bool PatternSpawner2D::preview_active() const {
	return preview.show && preview_allowed_here();
}

// Re-poses the existing preview snapshot for a new spin angle. This is the
// cheap path an advancing spin takes instead of rebuild_preview(): the
// geometry is unchanged, only its rotation changed, so the layers just need a
// redraw. Burst mirror never reaches here (a mirrored volley is a real shot,
// and the flag is only set around the firing path), so the plain angle is
// correct for the gizmo.
void PatternSpawner2D::set_preview_pose(double spin_angle_degrees) {
	if (!is_finite_real2d(spin_angle_degrees)) {
		return;
	}
	// Keep the snapshot in step so a later rebuild reproduces the same pose
	// instead of treating the current angle as fresh geometry.
	preview.tracked_spin_angle = spin_angle_degrees;
	if (preview_nodes_lost()) {
		// Freed behind our back (a script cleared an external generator's
		// children): never touch the old nodes; rebuild them (the rebuild
		// poses the new layers itself).
		set_preview_nodes(nullptr, nullptr, nullptr);
		if (!preview.rebuild_in_progress) {
			rebuild_preview();
		}
		return;
	}
	if (preview.holder == nullptr || (preview.dots_layer == nullptr && preview.arrows_layer == nullptr)) {
		return;
	}
	// The shot spins about the generator origin in GLOBAL space; the layers
	// live in holder space (holder global == generator global). The same
	// motion expressed locally is Hb^-1 * R(theta) * Hb (Hb = holder basis):
	// R(theta) for rotation + uniform scale, R(-theta) for a mirrored
	// generator, and an exact (non-rotation) matrix for skew / non-uniform
	// scale. Applied as the layers' node transform: no redraw, O(1).
	Transform2D pose;
	const real_t radians = Math::deg_to_rad((real_t)spin_angle_degrees);
	if (radians != 0.0) {
		Transform2D hb = preview.holder->get_global_transform();
		hb.columns[2] = Vector2();
		if (hb.is_finite() && BulletVolley2D::is_transform_invertible_safe(hb)) {
			pose = hb.affine_inverse() * Transform2D(radians, Vector2()) * hb;
		} else {
			pose = Transform2D(radians, Vector2());
		}
	}
	// Muzzle offset: the shot shifts every bullet by a world vector AFTER
	// spin, so the gizmo shifts the posed layer by the same vector expressed
	// in holder space (GLOBAL: Hb^-1 * offset, LOCAL: the generator-frame
	// offset itself).
	if (spawn_position_offset != Vector2(0, 0)) {
		Vector2 shift = spawn_position_offset;
		if (spawn_position_offset_space == SPAWN_OFFSET_GLOBAL) {
			Transform2D hb = preview.holder->get_global_transform();
			hb.columns[2] = Vector2();
			if (hb.is_finite() && BulletVolley2D::is_transform_invertible_safe(hb)) {
				shift = hb.affine_inverse().xform(spawn_position_offset);
			}
		}
		if (shift.is_finite()) {
			pose.columns[2] = shift;
		}
	}
	if (preview.dots_layer != nullptr) {
		preview.dots_layer->set_pose(pose);
	}
	if (preview.arrows_layer != nullptr) {
		preview.arrows_layer->set_pose(pose);
	}
}

// Holders are found by OWNER, never by name: spawners sharing one generator
// each keep their own holder under it, and one turning its preview off
// deletes only its own (a name lookup deleted the other's holder under its
// live pointers). A holder already queued for deletion (taken down on
// EXIT_TREE) is never reused.
Node2D *PatternSpawner2D::own_preview_holder_under(Node *parent) const {
	if (parent == nullptr) {
		return nullptr;
	}
	const uint64_t self_id = get_instance_id();
	for (int64_t i = 0, n = parent->get_child_count(true); i < n; ++i) {
		Node2D *child = Object::cast_to<Node2D>(parent->get_child(i, true));
		if (child != nullptr && !child->is_queued_for_deletion() && child->has_meta(PREVIEW_OWNER_META_KEY) && (uint64_t)(int64_t)child->get_meta(PREVIEW_OWNER_META_KEY) == self_id) {
			return child;
		}
	}
	return nullptr;
}

// memdelete (not queue_free) is REQUIRED on the rebuild path: the caller
// recreates the holder immediately, and a queued node would still be found
// until the flush. Preview paths only (never physics bodies), so immediate
// deletion is safe.
void PatternSpawner2D::delete_preview_holder(Node *holder) {
	remove_and_delete2d(holder);
}

void PatternSpawner2D::remove_own_preview_holders() {
	Node2D *effective_base = is_inside_tree() ? get_effective_generator() : nullptr;
	auto remove_from = [&](Node *parent) {
		if (Node2D *live = own_preview_holder_under(parent)) {
			delete_preview_holder(live);
		}
	};
	remove_from(this);
	if (effective_base != nullptr && effective_base != this) {
		remove_from(effective_base);
	}
	// The generator may have been retargeted earlier: also clear a holder
	// left under the previously tracked base.
	if (preview.tracked_base != nullptr && preview.tracked_base != this && preview.tracked_base != effective_base &&
			is_tracked_node_alive(preview.tracked_base, preview.tracked_base_id)) {
		remove_from(preview.tracked_base);
	}
	set_preview_nodes(nullptr, nullptr, nullptr);
}

// Snapshots the effective generator (same fallback as the collect path) plus
// the aimed target, storing ids and global transforms. Never assumes an old
// pointer: everything is freshly resolved from paths here.
// Deferred flush for editor-coalesced rebuilds (see rebuild_preview): runs
// the build synchronously exactly once, bypassing re-queue.
void PatternSpawner2D::_do_queued_preview_rebuild() {
	preview.rebuild_queued = false;
	if (!preview_allowed_here()) {
		return;
	}
	preview.sync_rebuild = true;
	rebuild_preview();
	preview.sync_rebuild = false;
}

void PatternSpawner2D::snapshot_preview_sources() {
	preview.tracked_has_self = true;
	preview.tracked_base = get_effective_generator();
	if (preview.tracked_base == nullptr) {
		preview.tracked_base_id = 0;
		preview.tracked_has_base_global = false;
	} else {
		preview.tracked_base_id = preview.tracked_base->get_instance_id();
		preview.tracked_base_global = preview.tracked_base->get_global_transform();
		preview.tracked_has_base_global = true;
	}
	preview.tracked_spin_angle = spin.angle_deg;
	preview.tracked_target_id = 0;
	preview.tracked_has_target_origin = false;
	if (pattern_source == PATTERN_FROM_HELPER_AIMED || pattern_source == PATTERN_FROM_HELPER_CORRIDOR) {
		Node2D *target = get_helper_aimed_target();
		if (target != nullptr) {
			preview.tracked_target_id = target->get_instance_id();
			preview.tracked_target_origin = target->get_global_transform();
			preview.tracked_has_target_origin = true;
		}
	}
	// Custom tracking: snapshot the stored array for the dirty check below
	// (an inspector edit swaps the whole array, so size + compare catches
	// it). Path2D re-samples live (curve edits and node motion both change
	// the compiled points, so both are caught).
	preview.tracked_custom_transforms.clear();
	if (pattern_source == PATTERN_FROM_HELPER_CUSTOM) {
		// Deep copy, never an assignment: TypedArray assignment only shares
		// (COW), and Array::clear() does NOT duplicate before wiping, so a
		// shared snapshot would let the clear() above destroy the user's
		// placed transforms on the next rebuild (silent data loss + dead
		// spawner). Bounded by the setter cap, so the copy stays cheap.
		preview.tracked_custom_transforms = helper_custom_transforms.duplicate();
	} else if (pattern_source == PATTERN_FROM_HELPER_PATH2D) {
		preview.tracked_custom_transforms.clear();
		const PackedVector2Array live_pts = sample_path2d_polyline(true);
		for (int i = 0; i < live_pts.size(); ++i) {
			preview.tracked_custom_transforms.push_back(Transform2D(0.0, live_pts[i]));
		}
		// Node identity + transform for the gated dirty check below (it
		// resamples sparingly and compares the cheap node state in between).
		Node *path_node = get_helper_path2d_node();
		preview.tracked_path2d_node_id = path_node != nullptr ? path_node->get_instance_id() : 0;
		if (Node2D *path_2d = Object::cast_to<Node2D>(path_node)) {
			preview.tracked_path2d_node_global = path_2d->get_global_transform();
			preview.tracked_has_path2d_node_global = true;
		} else {
			preview.tracked_has_path2d_node_global = false;
		}
		preview.path2d_sample_cooldown = 0;
	}
	preview.tracked_marker_origins.clear();
	preview.tracked_marker_rots.clear();
	preview.tracked_marker_ids.clear();
	preview.tracked_child_count = -1;
	if (!is_inside_tree() || preview.tracked_base == nullptr) {
		return;
	}
	// Marker slots: origin + rotation + id per child index. A non-Node2D
	// child and a freed-then-reused slot both compare unequal (dirty), which
	// triggers a rebuild that re-resolves - never a dereference of garbage.
	preview.tracked_child_count = preview.tracked_base->get_child_count();
	preview.tracked_marker_origins.resize(preview.tracked_child_count);
	preview.tracked_marker_rots.resize(preview.tracked_child_count);
	// Two int64 entries per child (low/high 32 bits): instance ids don't fit
	// a double bit-exactly, and float packing would alias distinct objects.
	preview.tracked_marker_ids.resize(preview.tracked_child_count * 2);
	for (int i = 0; i < preview.tracked_child_count; i++) {
		Node2D *marker = Object::cast_to<Node2D>(preview.tracked_base->get_child(i));
		if (marker == nullptr) {
			preview.tracked_marker_origins[i] = Vector2(Math::INF, Math::INF);
			preview.tracked_marker_rots[i] = Math::INF;
			preview.tracked_marker_ids[i * 2] = 0;
			preview.tracked_marker_ids[i * 2 + 1] = 0;
			continue;
		}
		preview.tracked_marker_origins[i] = marker->get_global_transform().get_origin();
		preview.tracked_marker_rots[i] = marker->get_global_rotation();
		const uint64_t id = marker->get_instance_id();
		preview.tracked_marker_ids[i * 2] = (int64_t)(id & 0xFFFFFFFFu);
		preview.tracked_marker_ids[i * 2 + 1] = (int64_t)(id >> 32);
	}
}

void PatternSpawner2D::rebuild_preview() {
	// The gizmo draws where the generator is: a rebuild inside a shoot_from
	// or emitter shot (a handler editing a knob) must not snapshot the shot's
	// pose (the dirty checks compare the real generator, so it stuck there).
	const bool shot_pose_was_active = shot_pose_active;
	shot_pose_active = false;
	const uint64_t self_id = get_instance_id();
	guarded_user_call2d(this, emit_guard, [this]() { rebuild_preview_body(); });
	if (ObjectDB::get_instance(ObjectID(self_id)) == (Object *)this) {
		shot_pose_active = shot_pose_was_active;
	}
}

void PatternSpawner2D::rebuild_preview_body() {
	// Preview may exist in the editor (toggle decides) and at runtime only
	// when the user opted in via show_preview_during_runtime. Never before
	// the node is inside the tree (scene load sets properties first). A
	// runtime preview switched off goes down (it used to stay drawn).
	if (!preview_allowed_here()) {
		if (is_inside_tree() && !preview.rebuild_in_progress) {
			remove_own_preview_holders();
		}
		return;
	}
	// Editor coalescing: slider drags and scene-load restoration fire dozens
	// of setter rebuilds (up to 10k dots each) per second. In the editor
	// only, collapse them to one deferred rebuild per frame. Runtime stays
	// synchronous so script readback after a setter is exact the same frame.
	// The bypass flag below lets the deferred flush build immediately
	// instead of re-queuing forever.
	if (Engine::get_singleton()->is_editor_hint() && is_inside_tree() && !preview.rebuild_in_progress && !preview.sync_rebuild) {
		if (!preview.rebuild_queued) {
			preview.rebuild_queued = true;
			callable_mp(this, &PatternSpawner2D::_do_queued_preview_rebuild).call_deferred();
		}
		return;
	}
	// Nested entry (holder/layer add_child firing NOTIFICATION_CHILD_ORDER_CHANGED
	// synchronously, undo/redo bursts, transform notices mid-build) is always
	// redundant — the outer pass re-reads everything — so bail instead of
	// recursing into a stack overflow.
	if (preview.rebuild_in_progress) {
		return;
	}
	preview.rebuild_in_progress = true;
	++preview.rebuild_count;
	const uint64_t rebuild_t0 = Time::get_singleton()->get_ticks_usec();
	// Crash-safety: the effective generator is resolved from a cached
	// pointer that may dangle after the target node is freed. get_transforms_generator()
	// already validates its cache via ObjectDB before touching it, so the
	// pointer returned here is safe to use. Never add manual instance-id
	// checks that dereference first — that was the old editor crash.
	// Same base the shots use (get_effective_generator: the generator when
	// it is in the tree, else this spawner), so the gizmo can never sit
	// under a node the volleys ignore.
	Node2D *effective_base = is_inside_tree() ? get_effective_generator() : nullptr;
	if (effective_base == nullptr) {
		effective_base = const_cast<PatternSpawner2D *>(this);
	}
	if (effective_base == nullptr) {
		preview.rebuild_in_progress = false;
		return;
	}
	const uint64_t self_id = get_instance_id();
	auto remove_holder_from = [&](Node *parent) {
		if (Node2D *live = own_preview_holder_under(parent)) {
			delete_preview_holder(live);
		}
	};
	// Strays: a holder whose owner is gone or no longer uses it (a spawner
	// freed or retargeted while out of the tree, a duplicated subtree, an
	// untagged holder from an older build).
	auto prune_stray_holders = [&](Node *parent) {
		for (int64_t i = parent->get_child_count(true) - 1; i >= 0; --i) {
			Node *child = parent->get_child(i, true);
			const bool tagged = child->has_meta(PREVIEW_OWNER_META_KEY);
			if (!tagged && String(child->get_name()) != String(PREVIEW_HOLDER_NAME)) {
				continue;
			}
			if (tagged) {
				const uint64_t owner_id = (uint64_t)(int64_t)child->get_meta(PREVIEW_OWNER_META_KEY);
				if (owner_id == self_id) {
					continue;
				}
				const PatternSpawner2D *owner_spawner = Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(owner_id)));
				if (owner_spawner != nullptr && owner_spawner->preview.holder == child) {
					continue;
				}
			}
			delete_preview_holder(child);
		}
	};
	if (!preview.show) {
		preview.rebuild_in_progress = false;
		remove_own_preview_holders();
		return;
	}
	// Preview lives under the effective generator so patterns are drawn where
	// they spawn. Heal from the tree every rebuild: never trust cached
	// pointers (undo/redo, duplication, scene reload can drop nodes).
	prune_stray_holders(effective_base);
	preview.holder = own_preview_holder_under(effective_base);
	if (preview.holder == nullptr) {
		// Generator was retargeted: drop the stale holder under the spawner
		// (or under the previously tracked base) so only one preview exists.
		remove_holder_from(this);
		if (preview.tracked_base != nullptr && preview.tracked_base != this && preview.tracked_base != effective_base &&
				is_tracked_node_alive(preview.tracked_base, preview.tracked_base_id)) {
			remove_holder_from(preview.tracked_base);
		}
	}
	if (preview.holder == nullptr) {
		// Owner-less on purpose: never written to the scene, never exported.
		// The first holder under a node takes the plain name; another
		// spawner sharing the generator adds its id.
		preview.holder = memnew(Node2D);
		const bool name_taken = effective_base->get_node_or_null(NodePath(PREVIEW_HOLDER_NAME)) != nullptr;
		preview.holder->set_name(name_taken ? String(PREVIEW_HOLDER_NAME) + "_" + String::num_uint64(self_id) : String(PREVIEW_HOLDER_NAME));
		preview.holder->set_meta(PREVIEW_META_KEY, true);
		preview.holder->set_meta(PREVIEW_OWNER_META_KEY, (int64_t)self_id);
		const uint64_t new_holder_id = preview.holder->get_instance_id();
		// add_child fires tree signals on the generator (user code): a handler
		// may free this spawner (refused under the guard, but Godot's own Node
		// teardown still runs and its exit cleanup deletes the holder) or the
		// holder itself. Never touch either after that: stop this rebuild.
		run_user_code2d([&]() { effective_base->add_child(preview.holder); });
		if (ObjectDB::get_instance(ObjectID(new_holder_id)) != static_cast<Object *>(preview.holder) || shot_owner_dying() || !is_inside_tree()) {
			preview.holder = nullptr;
			set_preview_nodes(nullptr, nullptr, nullptr);
			preview.rebuild_in_progress = false;
			return;
		}
	}
	// Cleanup first: older versions drew the preview with Line2D strips
	// ("Dots"/"Ticks"). Remove any leftover before adopting/creating the
	// plain Node2D layers, so a healed holder can never clash on child names
	// and upgraded scenes keep no stray-segment nodes around.
	TypedArray<Node> stray_lines = preview.holder->find_children("*", "Line2D", false, false);
	for (int i = 0; i < stray_lines.size(); i++) {
		// By id: remove_child runs tree signals (user code) that may free a later one.
		Node *stray = live_object2d<Node>(stray_lines[i]);
		remove_and_delete2d(stray);
	}
	// Layers are likewise re-resolved from the tree every rebuild, so an
	// externally removed layer is recreated instead of silently killing the
	// preview. Only 3 nodes total regardless of bullet count.
	preview.dots_layer = Object::cast_to<PatternPreviewLayer2D>(preview.holder->get_node_or_null(NodePath("Dots")));
	if (preview.dots_layer == nullptr) {
		// Wrong-type leftover (plain Node2D from the RenderingServer build):
		// drop it so the typed layer can take the canonical name.
		Node *old_dots = preview.holder->get_node_or_null(NodePath("Dots"));
		remove_and_delete2d(old_dots);
		preview.dots_layer = memnew(PatternPreviewLayer2D);
		preview.dots_layer->set_name("Dots");
		preview.dots_layer->kind = PatternPreviewLayer2D::LAYER_DOTS;
		apply_preview_z_order(preview.dots_layer);
		run_user_code2d([&]() { preview.holder->add_child(preview.dots_layer); });
	}
	preview.arrows_layer = Object::cast_to<PatternPreviewLayer2D>(preview.holder->get_node_or_null(NodePath("Arrows")));
	if (preview.arrows_layer == nullptr) {
		// Same wrong-type migration as Dots above.
		Node *old_arrows = preview.holder->get_node_or_null(NodePath("Arrows"));
		remove_and_delete2d(old_arrows);
		preview.arrows_layer = memnew(PatternPreviewLayer2D);
		preview.arrows_layer->set_name("Arrows");
		preview.arrows_layer->kind = PatternPreviewLayer2D::LAYER_ARROWS;
		apply_preview_z_order(preview.arrows_layer);
		run_user_code2d([&]() { preview.holder->add_child(preview.arrows_layer); });
	}
	set_preview_nodes(preview.holder, preview.dots_layer, preview.arrows_layer);
	// Quiet collect: the preview must visualize, never scold (e.g. aimed
	// without a target simply draws nothing instead of erroring per rebuild).
	// Snapshot the geometry UNSPUN; the layer applies spin_angle_deg at draw
	// time, so an advancing spin only re-poses the cached points instead of
	// rebuilding every transform (which at 10k bullets is a per-frame cliff).
	// Quiet + unspun collect for the gizmo (a shot fired from user code inside
	// this collect stays spun: the flag is a parameter, not shared state).
	const TypedArray<Transform2D> transforms = collect_spawn_transforms_impl(true, true);
	// The aimed target's get_velocity (user code) may have freed this
	// spawner or the nodes holding the preview: rebuild next time.
	if (shot_owner_dying() || preview_nodes_lost()) {
		preview.rebuild_in_progress = false;
		return;
	}
	const Transform2D holder_global = preview.holder->get_global_transform();
	if (!holder_global.is_finite()) {
		preview.rebuild_in_progress = false;
		return;
	}
	const Transform2D to_local = holder_global.affine_inverse();
	if (!to_local.is_finite()) {
		preview.rebuild_in_progress = false;
		return;
	}
	const real_t holder_rotation = holder_global.get_rotation();
	// Glyphs ride along with both scales (abs: negative scales mirror the
	// layout but must not invert dot/arrow sizes): pattern_scale grows the
	// layout, transforms_scale grows each bullet. Without this, a large
	// scale flings tiny fixed-size glyphs across the canvas and the preview
	// reads as "turned off". Non-finite scales fall back to 1.0.
	double glyph_scale = 1.0;
	if (Math::is_finite(pattern_scale) && Math::is_finite(transforms_scale)) {
		glyph_scale = Math::abs(pattern_scale * transforms_scale);
	} else if (Math::is_finite(pattern_scale)) {
		glyph_scale = Math::abs(pattern_scale);
	} else if (Math::is_finite(transforms_scale)) {
		glyph_scale = Math::abs(transforms_scale);
	}
	if (!(glyph_scale > 0.0) || !Math::is_finite(glyph_scale)) {
		glyph_scale = 1.0;
	}
	// Both scales accept any finite value, so a glyph may overflow a float
	// while the dots stay finite: such a glyph is hidden (0, like the ring
	// overlay below), never handed to the canvas as INF.
	auto glyph_size = [glyph_scale](double base) -> real_t {
		const real_t size = (real_t)(base * glyph_scale);
		return Math::is_finite(size) ? size : (real_t)0.0;
	};
	const real_t dot_radius = glyph_size(preview.dot_radius);
	const real_t arrow_gap = glyph_size(preview.arrow_gap);
	// A laser's beams are world lengths: drawn in holder space, they divide by
	// the holder's scale (exact for uniform scale, rotation and mirroring).
	real_t beam_length = preview_beam_length();
	real_t beam_width = preview_beam_width();
	const real_t holder_scale = Math::sqrt(Math::abs(holder_global.determinant()));
	if (holder_scale > (real_t)0.0 && Math::is_finite(holder_scale)) {
		if (beam_length > (real_t)0.0) {
			beam_length /= holder_scale;
		}
		if (beam_width > (real_t)0.0) {
			beam_width /= holder_scale;
		}
	}
	// A beam starts at its muzzle (the dot): the arrow, drawn from outside the
	// dot, ends exactly where the beam ends.
	const real_t arrow_offset = dot_radius + arrow_gap;
	const real_t arrow_length = beam_length >= (real_t)0.0 ? Math::max((real_t)0.0, beam_length - arrow_offset) : glyph_size(preview.arrow_length);
	const real_t band_width = beam_length > (real_t)0.0 && beam_width > (real_t)0.0 && Math::is_finite(beam_width) ? beam_width : (real_t)0.0;
	const real_t arrow_width = glyph_size(preview.arrow_width);
	const real_t arrow_head_length = glyph_size(preview.arrow_head_length);
	const real_t arrow_head_width = glyph_size(preview.arrow_head_width);
	// Snapshot into the layers: _draw() repaints this data on every engine
	// redraw by itself, so zoom/pan/selection/idle can never wipe the gizmo.
	// (One-shot RenderingServer canvas_item_add_* calls cannot do this: the
	// engine owns the command list and drops it on the next repaint.)
	// Compacted snapshot: non-finite transforms are dropped (not left as
	// (0,0) entries, which would draw stray dots at the holder origin), so
	// dots/tails/dirs stay aligned by construction.
	PackedVector2Array dots;
	PackedVector2Array tails;
	PackedVector2Array dirs;
	for (int i = 0; i < transforms.size(); ++i) {
		const Transform2D t = transforms[i];
		// Skip non-finite transforms: feeding NaN/INF into canvas draw calls
		// crashes the editor's rendering server. A degenerate edge transform
		// is a misconfiguration, not something to draw.
		if (!t.is_finite())
			continue;
		const Vector2 p = to_local.xform(t.get_origin());
		if (!p.is_finite())
			continue;
		dots.push_back(p);
		// Holder-local facing: strip the holder rotation so moving/rotating
		// the spawner does not skew the arrow. The tail starts outside the
		// dot (radius + gap); _draw() builds the shaft + head from there.
		const Vector2 dir = Vector2(1.0, 0.0).rotated(t.get_rotation() - holder_rotation);
		tails.push_back(p + dir * (dot_radius + arrow_gap));
		dirs.push_back(dir);
	}
	preview.dots_layer->set_dots_data(dots, preview.dot_color, (float)dot_radius);
	preview.dots_layer->set_first_marker(!dots.is_empty(), preview.first_dot_color, kFirstDotRadiusScale);
	// The snapshot above is spin-free, so the rebuilt gizmo must be re-posed
	// to the current angle here (otherwise a rebuild during spin would snap
	// back to 0 until the next advance_spin).
	set_preview_pose(spin.angle_deg);
	// Collision-ring overlay: bounding radius of what the shot fires (the
	// derived spawner's shape) so the editor shows hitbox vs visual. Off by
	// default; invalid shapes hide.
	{
		float ring_r = 0.0f;
		if (preview.draw_collision_rings) {
			ring_r = (float)(preview_collision_ring_radius() * glyph_scale);
			if (!(ring_r > 0.0f) || !Math::is_finite(ring_r)) {
				ring_r = 0.0f;
			}
		}
		preview.dots_layer->set_rings_data(ring_r, preview.collision_ring_color, (float)preview.collision_ring_width);
	}
	// Track snapshot: the shape/loop/curve bullets ride on, drawn as
	// segments under the dots. Geometry-sourced (never bullet dots, except
	// Custom's explicit order strip), so sparse volleys still show the whole
	// track. Marker-local loop points run through the same spin/pattern
	// scale as volley positions, so the track always sits under the dots.
	PackedVector2Array track;
	bool track_closed = false;
	PackedVector2Array layer_track;
	// Marker-space loop (global, pre-spin/scale) for the layer rings below:
	// captured alongside the holder-local track so rings run through the
	// identical spin/scale pipeline as the dots.
	PackedVector2Array shape_loop;
	const bool capture_shape_loop = supports_outline_layout(pattern_source);
	// Stale-ring guard: cleared on EVERY rebuild, not just when the track
	// below builds. A dead generator / zero path width skips the block but
	// must not serve the previous rebuild's rings to debug_get_layer_rings()
	// and the coincidence check (which would then lie about dots on rings).
	preview.last_layer_rings.clear();
	{
		Node2D *track_base = get_effective_generator();
		const bool track_live = track_base != nullptr && is_inside_tree() && preview.path_width > 0.0 && Math::is_finite(preview.path_width);
		// The generators' frame (node scale split off, like collect): the
		// track takes the same map as the raw slots.
		Transform2D track_marker = track_live ? track_base->get_global_transform() : Transform2D();
		Transform2D track_node_map;
		const bool track_node_scaled = track_live && split_node_scale(track_marker, track_marker, track_node_map);
		if (track_live && track_marker.is_finite()) {
			const Vector2 track_origin = track_marker.get_origin();
			// Unspun like the dots: the layer pose applies the spin. (This
			// used to read the live angle after preview_suppress_spin was
			// already reset, so tracks/rings were spun twice on any rebuild
			// during a runtime spin.)
			const real_t track_spin = 0.0;
			// Track strips are snapshotted spin-free like the dots, so the
			// layer's draw-time pose rotates them. Mirroring is a per-burst-shot
			// property of a REAL volley and never applies to the persistent
			// gizmo, so the samplers always use +1 here (a preview built
			// mid-burst shows the unmirrored pattern, which is the state the
			// next non-mirrored shot will use).
			const real_t preview_mirror_sign = (real_t)1.0;
			const double track_scale = Math::is_finite(pattern_scale) ? pattern_scale : 1.0;
			// Global point -> spin/scale around the generator origin (collect
			// parity) -> holder-local. Bad points drop their segment, never
			// the whole track. The xform core is shared so layer rings reuse
			// the exact pipeline with their own target array.
			auto xform_track_global = [&](const Vector2 &global_pt, PackedVector2Array &out) {
				if (!global_pt.is_finite()) {
					return;
				}
				Vector2 g = track_node_scaled ? track_origin + track_node_map.basis_xform(global_pt - track_origin) : global_pt;
				g = track_origin + (g - track_origin).rotated(track_spin);
				g = track_origin + (g - track_origin) * (real_t)track_scale;
				const Vector2 h = to_local.xform(g);
				if (h.is_finite()) {
					out.push_back(h);
				}
			};
			auto push_track_global = [&](const Vector2 &global_pt) {
				xform_track_global(global_pt, track);
			};
			auto push_track_local = [&](const Vector2 &local_pt) {
				if (!local_pt.is_finite()) {
					return;
				}
				push_track_global(track_marker.xform(local_pt));
			};
			// Factory sampler dict ({points, closed}) -> track. Most samplers
			// return marker-relative offsets (never baked globals); the track
			// applies the same origin-relative math the generators use
			// (origin + offset, plus marker spin/scale below). Shapes whose
			// generator treats the loop as marker-LOCAL (rectangle, square,
			// polygon, triangle, trapezoid, diamond, star: points_are_local
			// with rot_add = marker rotation) pass local_points = true, so
			// the track composes track_marker.xform like the volley does -
			// otherwise rotating the marker spins the dots but not the track.
			// The legacy "local" flag is ignored (grid/others disagree on its
			// meaning).
			// Samplers cap density internally; only Path2D curves stride
			// here. INF points are row/arm separators, not bad data: forward
			// them verbatim so _draw() can split strips instead of bridging.
			auto push_track_dict = [&](const Dictionary &tr, bool local_points = false) {
				const Variant pv = tr.get("points", PackedVector2Array());
				const Variant cv = tr.get("closed", false);
				if (pv.get_type() != Variant::PACKED_VECTOR2_ARRAY || cv.get_type() != Variant::BOOL) {
					return;
				}
				const PackedVector2Array pts = pv;
				track_closed = (bool)cv;
				for (int i = 0; i < pts.size(); ++i) {
					if (!pts[i].is_finite()) {
						// INF points are strip separators (petal arcs, grid
						// rows, spiral arms): both the drawn track AND the
						// shape loop (which feeds the layer rings) must split
						// here, or rings bridge strips the volley never flies.
						track.push_back(pts[i]);
						if (capture_shape_loop) {
							shape_loop.push_back(pts[i]);
						}
						continue;
					}
					if (capture_shape_loop) {
						// Layer rings scale this loop about the generator
						// origin: capture the same marker-composed global the
						// track draws, so rings rotate with the marker too.
						shape_loop.push_back(local_points ? track_marker.xform(pts[i]) : track_origin + pts[i]);
					}
					if (local_points) {
						push_track_local(pts[i]);
					} else {
						push_track_global(track_origin + pts[i]);
					}
				}
			};
			// The track geometry per shape lives in the patterns module
			// (pattern_track_dispatch2d.cpp); this side resolves the scene
			// inputs and owns the holder-space buffers it writes into.
			PatternTrackInputs2D track_in;
			track_in.source = (int)pattern_source;
			track_in.marker = track_marker;
			track_in.mirror_sign = preview_mirror_sign;
			track_in.slots = &transforms;
			PackedVector2Array track_path_pts;
			if (pattern_source == PATTERN_FROM_HELPER_PATH2D) {
				track_path_pts = sample_path2d_polyline(true);
				track_in.path_points = &track_path_pts;
			} else if (pattern_source == PATTERN_FROM_HELPER_AIMED) {
				if (Node2D *target = get_helper_aimed_target()) {
					track_in.has_aim_target = true;
					track_in.aim_position = predict_target_pos(target);
				}
			} else if (pattern_source == PATTERN_FROM_HELPER_CORRIDOR) {
				track_in.corridor_aim = resolve_corridor_aim(helper_corridor_aim_direction, track_origin);
			}
			struct PreviewTrackSink final : PatternTrackSink2D {
				std::function<void(const Dictionary &, bool)> dict_fn;
				std::function<void(const Vector2 &)> global_fn;
				std::function<void(const Vector2 &)> local_fn;
				std::function<void(const Vector2 &)> slot_fn;
				PackedVector2Array *track = nullptr;
				bool *closed = nullptr;
				void push_dict(const Dictionary &tr, bool local_points) override { dict_fn(tr, local_points); }
				void push_global(const Vector2 &point) override { global_fn(point); }
				void push_local(const Vector2 &point) override { local_fn(point); }
				void push_slot_origin(const Vector2 &global_origin) override { slot_fn(global_origin); }
				void push_separator() override { track->push_back(Vector2(Math::INF, Math::INF)); }
				void set_closed(bool value) override { *closed = value; }
			} sink;
			sink.dict_fn = push_track_dict;
			sink.global_fn = push_track_global;
			sink.local_fn = push_track_local;
			sink.slot_fn = [&](const Vector2 &global_origin) {
				// Custom's order strip: the slot origins as spawned, holder-local.
				const Vector2 h = to_local.xform(global_origin);
				if (h.is_finite()) {
					track.push_back(h);
				}
			};
			sink.track = &track;
			sink.closed = &track_closed;
			build_preview_track(track_in, sink);
			// Extra outline-layer rings: scaled copies of the base track
			// about the loop center, so every ring is the same figure the
			// volley uses (the factory scales identically around the same
			// reference radius). Only loop shapes with outline support draw
			// rings; anything else keeps dots only. (Cleared unconditionally
			// above, so reaching here with layers_ok == false still drops
			// the previous rebuild's rings.)
			// Quiet validation mirror of the layout: rings draw only for
			// settings the volley accepts (custom scales checked entry-wise).
			const bool layers_ok = outline_layer_rings_drawable((int)pattern_source);
			if (layers_ok) {
				// Ring builder: the same center-scaling the volley layout
				// applies (see layout_outline_slots), so dots and rings share
				// one rule and can never drift apart: each extra layer
				// re-spawns the selected shape scaled about the generator
				// origin (the loop center). Rings grow from the pre-spin/scale
				// marker-space loop and run through the same spin/scale
				// pipeline as the dots, so spin, pattern_scale (either sign)
				// and holder transforms can never separate them. No per-shape
				// formulas live here by design.
				// Split the marker-space loop into INF-separated runs
				// (flower petals); closed loops never emit separators.
				// Dense runs stride to ~256 pts; short runs (polygon corners)
				// keep every point so no corner is ever eaten.
				Array run_list;
				{
					PackedVector2Array cur;
					for (int i = 0; i < shape_loop.size(); ++i) {
						if (!shape_loop[i].is_finite()) {
							if (cur.size() >= 2) {
								run_list.push_back(cur);
							}
							cur.clear();
							continue;
						}
						cur.push_back(shape_loop[i]);
					}
					if (cur.size() >= 2) {
						run_list.push_back(cur);
					}
					for (int ri = 0; ri < run_list.size(); ++ri) {
						PackedVector2Array run = run_list[ri];
						if (run.size() > 32) {
							PackedVector2Array sub;
							const int stride = (run.size() + 255) / 256;
							for (int i = 0; i < run.size(); i += stride) {
								sub.push_back(run[i]);
							}
							if (sub[sub.size() - 1] != run[run.size() - 1]) {
								sub.push_back(run[run.size() - 1]);
							}
							run_list[ri] = sub;
						}
					}
				}
				const int extra_layers = MIN(helper_outline_layer_count - 1, kMaxOutlineLayers);
				for (int L = 1; L <= extra_layers; ++L) {
					const double layer_s = BulletPatterns2D::helper_layer_scale_factor(L, helper_outline_layer_scale, helper_outline_layer_side, helper_outline_layer_scale_curve, helper_outline_layer_scales);
					if (!Math::is_finite(layer_s) || layer_s < 0.05) {
						continue;
					}
					// Stored holder-local (post-pipeline), like the dots:
					// one entry per extra layer, runs INF-separated with a
					// closing duplicate per closed run (mirrors layer_track).
					PackedVector2Array stored;
					for (int ri = 0; ri < run_list.size(); ++ri) {
						const PackedVector2Array run_in = run_list[ri];
						const bool run_closed = track_closed && run_list.size() == 1;
						// Same photocopy the volley makes: scale about the
						// generator origin (the loop center).
						PackedVector2Array ring;
						for (int k = 0; k < run_in.size(); ++k) {
							if (!run_in[k].is_finite()) {
								continue;
							}
							const Vector2 q = track_origin + (run_in[k] - track_origin) * (real_t)layer_s;
							if (q.is_finite()) {
								ring.push_back(q);
							}
						}
						if (ring.size() < (run_closed ? 3 : 2)) {
							continue;
						}
						PackedVector2Array drawn;
						for (int k = 0; k < ring.size(); ++k) {
							xform_track_global(ring[k], drawn);
						}
						if (drawn.size() < (run_closed ? 3 : 2)) {
							continue;
						}
						for (int k = 0; k < drawn.size(); ++k) {
							stored.push_back(drawn[k]);
							layer_track.push_back(drawn[k]);
						}
						if (run_closed) {
							stored.push_back(drawn[0]);
							layer_track.push_back(drawn[0]);
						}
						stored.push_back(Vector2(Math::INF, Math::INF));
						layer_track.push_back(Vector2(Math::INF, Math::INF));
					}
					if (stored.size() >= 2) {
						preview.last_layer_rings.push_back(stored);
					}
				}
			}
		}
	}
	preview.dots_layer->set_layer_path_data(layer_track, preview.layer_path_color);
	preview.dots_layer->set_path_data(track, preview.path_color, (float)preview.path_width, track_closed);
	preview.arrows_layer->set_arrows_data(tails, dirs, preview.arrow_color, (float)arrow_length, (float)arrow_width, (float)arrow_head_length, (float)arrow_head_width, (float)band_width, (float)arrow_offset, band_width > (real_t)0.0 ? (float)beam_length : 0.0f);
	// The snapshot must match what was just drawn: dirty-checks compare
	// against this, so snap AFTER the collect, not before.
	snapshot_preview_sources();
	preview.last_rebuild_usec = Time::get_singleton()->get_ticks_usec() - rebuild_t0;
	preview.rebuild_in_progress = false;
}

// Compares live source state against the snapshot. Crash-safe by
// construction: cached pointers are NEVER dereferenced here. Everything is
// freshly resolved from paths (resolve_node_path / get_child); the stored
// ids only participate in integer comparisons. A freed node (or a slot
// reused by an unrelated object, caught via the id check) reports dirty and
// the rebuild re-resolves - never a touch of garbage memory.
bool PatternSpawner2D::preview_sources_dirty() {
	// No snapshot yet (first frames): dirty so the loop rebuilds + snaps.
	if (!preview.tracked_has_self) {
		return true;
	}
	if (!is_inside_tree()) {
		return false;
	}
	if (preview_nodes_lost()) {
		return true;
	}
	Node2D *base = get_effective_generator();
	if (base == nullptr) {
		return true;
	}
	if (base->get_instance_id() != preview.tracked_base_id || !is_tracked_node_alive(base, preview.tracked_base_id)) {
		return true;
	}
	// Generator moves: the holder is the generator's child and the snapshot
	// is holder-local, so a move the pattern provably follows (rigid for a
	// RIGID-class pattern, same basis for TRANSLATION) needs NO rebuild -
	// the canvas items ride along. Only the pose is refreshed (it depends on
	// the holder basis for skewed generators). Anything else rebuilds.
	const Transform2D base_global = base->get_global_transform();
	if (!preview.tracked_has_base_global || base_global != preview.tracked_base_global) {
		if (!preview.tracked_has_base_global || !preview_survives_marker_move(preview.tracked_base_global, base_global)) {
			return true;
		}
		preview.tracked_base_global = base_global;
		set_preview_pose(spin.angle_deg);
	}
	// The spawner's own transform only matters when it IS the base (handled
	// above); for an external generator it never affects the pattern.
	if (spin.angle_deg != preview.tracked_spin_angle) {
		// Spin is POSE, not geometry. advance_spin changes the angle every
		// frame, so treating it as dirt forced a full rebuild_preview() - which
		// regenerates every transform and reallocates the whole dot/arrow
		// arrays - on every single frame. At helper_bullets_amount = 10000
		// that is a 10k-element rebuild per frame, which is exactly the trap
		// the re-entrancy latch never covered (it only stops nested calls).
		//
		// A spinning emitter's pattern is the same shape rotated, so just
		// repaint the existing snapshot with the new angle. _draw() already
		// re-applies this rotation to the cached points, and the layer
		// repaints every frame anyway, so the visual is identical.
		// Re-pose and KEEP CHECKING: returning here used to hide target,
		// Path2D, custom and child-marker changes for as long as spin ran.
		if (!Math::is_finite(spin.angle_deg)) {
			return true;
		}
		set_preview_pose(spin.angle_deg);
	}
	if (pattern_source == PATTERN_FROM_HELPER_AIMED || pattern_source == PATTERN_FROM_HELPER_CORRIDOR) {
		Node2D *target = get_helper_aimed_target();
		const uint64_t target_id = target != nullptr ? target->get_instance_id() : 0;
		if (target_id != preview.tracked_target_id) {
			return true;
		}
		if (target != nullptr) {
			if (!is_tracked_node_alive(target, preview.tracked_target_id)) {
				return true;
			}
			if (preview.tracked_has_target_origin && target->get_global_transform() != preview.tracked_target_origin) {
				return true;
			}
		} else if (preview.tracked_has_target_origin) {
			return true;
		}
	} else if (preview.tracked_target_id != 0 || preview.tracked_has_target_origin) {
		return true;
	}
	if (pattern_source == PATTERN_FROM_HELPER_CUSTOM || pattern_source == PATTERN_FROM_HELPER_PATH2D) {
		bool skip_path2d_sample = false;
		if (pattern_source == PATTERN_FROM_HELPER_PATH2D) {
			// Curve baking + heap traffic every tick is the most expensive
			// dirty check in the preview loop. Gate it: node identity and
			// transform compare every tick (cheap), full resample only on
			// node change or every 15th tick (~0.25 s staleness bound for
			// in-place curve edits, gizmo-only).
			Node *path_node = get_helper_path2d_node();
			const uint64_t path_id = path_node != nullptr ? path_node->get_instance_id() : 0;
			bool node_moved = (path_id != preview.tracked_path2d_node_id);
			if (!node_moved && path_node != nullptr) {
				if (Node2D *path_2d = Object::cast_to<Node2D>(path_node)) {
					node_moved = !preview.tracked_has_path2d_node_global || path_2d->get_global_transform() != preview.tracked_path2d_node_global;
				} else if (preview.tracked_has_path2d_node_global) {
					node_moved = true;
				}
			} else if (path_node == nullptr && (preview.tracked_path2d_node_id != 0 || preview.tracked_has_path2d_node_global)) {
				node_moved = true;
			}
			if (node_moved || ++preview.path2d_sample_cooldown >= 15) {
				preview.path2d_sample_cooldown = 0;
			} else {
				skip_path2d_sample = true;
			}
		}
		TypedArray<Transform2D> cur;
		if (pattern_source == PATTERN_FROM_HELPER_CUSTOM) {
			cur = helper_custom_transforms;
		} else if (!skip_path2d_sample) {
			const PackedVector2Array live_pts = sample_path2d_polyline(true);
			for (int i = 0; i < live_pts.size(); ++i) {
				cur.push_back(Transform2D(0.0, live_pts[i]));
			}
		} else {
			// Gated tick: reuse the snapshot comparison (equal -> clean).
			// Any node change above already forced a resample.
			cur = preview.tracked_custom_transforms.duplicate();
		}
		if (cur.size() != preview.tracked_custom_transforms.size())
			return true;
		for (int i = 0; i < cur.size(); ++i) {
			// Typed fetch first: a blind Variant cast on a transient
			// inspector state is what wedged the editor.
			const Variant va = cur[i];
			const Variant vb = preview.tracked_custom_transforms[i];
			if (va.get_type() != Variant::TRANSFORM2D || vb.get_type() != Variant::TRANSFORM2D)
				return true;
			const Transform2D a = va;
			const Transform2D b = vb;
			// Finite-safe compare: NaN != NaN would falsely report dirty
			// every frame and thrash the preview rebuild loop.
			if (a.is_finite() != b.is_finite())
				return true;
			if (a.is_finite() && a != b)
				return true;
		}
	} else if (!preview.tracked_custom_transforms.is_empty()) {
		return true;
	}
	// Child markers only shape the pattern for the Children source. For every
	// other source a child moving (including the preview holder itself, which
	// rides along with the generator) must not force a rebuild.
	if (pattern_source != PATTERN_FROM_CHILDREN) {
		return false;
	}
	const int count = base->get_child_count();
	if (count != preview.tracked_child_count) {
		return true;
	}
	if (preview.tracked_marker_origins.size() != count || preview.tracked_marker_rots.size() != count || preview.tracked_marker_ids.size() != count * 2) {
		return true;
	}
	for (int i = 0; i < count; i++) {
		Node2D *marker = Object::cast_to<Node2D>(base->get_child(i));
		if (marker == nullptr) {
			if (preview.tracked_marker_origins[i] != Vector2(Math::INF, Math::INF)) {
				return true;
			}
			continue;
		}
		// Identity first (catches freed + slot-reused objects), then pose:
		// a marker rotated exactly in place keeps its origin, so the
		// rotation check is what catches your inspector-rotation bug.
		const uint64_t id = marker->get_instance_id();
		if (preview.tracked_marker_ids[i * 2] != (int64_t)(id & 0xFFFFFFFFu) || preview.tracked_marker_ids[i * 2 + 1] != (int64_t)(id >> 32)) {
			return true;
		}
		if (marker->get_global_transform().get_origin() != preview.tracked_marker_origins[i] || marker->get_global_rotation() != preview.tracked_marker_rots[i]) {
			return true;
		}
	}
	return false;
}

void PatternSpawner2D::update_preview_process_state() {
	// Editor: processing runs only while the preview is on, so inspector
	// rotations, gizmo drags, and add/remove marker refresh live.
	// Runtime: never touched here - shooting/spinning own _process, and the
	// runtime preview piggy-backs that loop via preview_sources_dirty().
	if (Engine::get_singleton()->is_editor_hint() && is_inside_tree()) {
		callbacks.apply(*this, preview.show || graze_preview_active(), callbacks.physics_on);
	}
}

} // namespace BlastBullets2D
