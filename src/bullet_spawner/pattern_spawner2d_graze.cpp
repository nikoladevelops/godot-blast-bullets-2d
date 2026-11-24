// BulletSpawner2D (split from bullet_spawner2d.cpp, same class): the Graze
// group. Arms every fired volley with graze_zones and this spawner's graze
// detector (graze_target_source and friends; detection runs in the volley
// tick), resolves and refreshes targets for scripts, and keeps the zone
// resources' `changed` hooked up.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/graze_targets2d.hpp"
#include "core/live_object2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/user_code_scope2d.hpp"
#include <cmath>
#include <godot_cpp/classes/rendering_server.hpp>

using namespace godot;

namespace BlastBullets2D {

bool PatternSpawner2D::get_graze_enabled() const {
	return graze_enabled;
}

void PatternSpawner2D::set_graze_enabled(bool value) {
	if (value == graze_enabled) {
		return; // no-op: not a configuration change, keep the error latch
	}
	graze_enabled = value;
	on_config_changed();
	notify_property_list_changed();
	refresh_graze_preview();
	refresh_process_state();
}

TypedArray<GrazeZone2D> PatternSpawner2D::get_graze_zones() const {
	return graze_zones;
}

void PatternSpawner2D::set_graze_zones(const Array &value) {
	if (value.size() > BulletVolley2D::MAX_GRAZE_ZONES) {
		UtilityFunctions::push_error((String(get_class()) + ": graze_zones holds at most 4 zones, keeping the old value."));
		return;
	}
	TypedArray<GrazeZone2D> zones;
	for (int i = 0; i < value.size(); ++i) {
		const Variant &entry = value[i];
		if (entry.get_type() == Variant::NIL) {
			zones.push_back(Variant());
			continue;
		}
		GrazeZone2D *zone = live_object2d<GrazeZone2D>(entry);
		if (zone == nullptr) {
			UtilityFunctions::push_error((String(get_class()) + ": graze_zones entries must be GrazeZone2D or null, keeping the old value."));
			return;
		}
		zones.push_back(Ref<GrazeZone2D>(zone));
	}
	connect_graze_zones(false);
	// Replacing the zones drops the old Refs: the last one destroys a script
	// zone whose NOTIFICATION_PREDELETE is user code that may free this
	// spawner (proven under ASan). godot-cpp's Array assignment destroys the
	// old value BEFORE it constructs the new one, so the old array is held in
	// a local across the store (the store itself then runs no user code); the
	// local's own drop does, and nothing below may read `this` while the
	// check fails.
	const uint64_t self_id = get_instance_id();
	{
		const TypedArray<GrazeZone2D> previous_zones = graze_zones;
		graze_zones = zones;
	}
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	graze_zones_misuse_warned = false;
	connect_graze_zones(true);
	on_config_changed();
	refresh_graze_preview();
}

bool PatternSpawner2D::get_graze_show_preview() const {
	return graze_show_preview;
}

void PatternSpawner2D::set_graze_show_preview(bool value) {
	graze_show_preview = value;
	notify_property_list_changed();
	refresh_graze_preview();
	refresh_process_state();
}

bool PatternSpawner2D::get_graze_preview_during_runtime() const {
	return graze_preview_during_runtime;
}

void PatternSpawner2D::set_graze_preview_during_runtime(bool value) {
	graze_preview_during_runtime = value;
	notify_property_list_changed();
	refresh_graze_preview();
	refresh_process_state();
}

double PatternSpawner2D::get_graze_preview_line_width() const {
	return graze_preview_line_width;
}

void PatternSpawner2D::set_graze_preview_line_width(double value) {
	if (!is_finite_real2d(value) || value <= 0.0) {
		UtilityFunctions::push_error((String(get_class()) + ": graze_preview_line_width must be finite and > 0, keeping the old value."));
		return;
	}
	graze_preview_line_width = value;
	refresh_graze_preview();
}

PatternSpawner2D::GrazeTargetSource PatternSpawner2D::get_graze_target_source() const {
	return graze_target_source;
}

void PatternSpawner2D::set_graze_target_source(GrazeTargetSource value) {
	if (value < GRAZE_SOURCE_NODE_GROUP || value > GRAZE_SOURCE_GLOBAL_POSITIONS) {
		UtilityFunctions::push_error((String(get_class()) + ": invalid graze_target_source, keeping the old value."));
		return;
	}
	if (value == graze_target_source) {
		return; // same value: not a configuration change
	}
	graze_target_source = value;
	notify_property_list_changed();
	apply_graze_detector_config();
}

StringName PatternSpawner2D::get_graze_node_group() const {
	return graze_targets.config.node_group;
}

void PatternSpawner2D::set_graze_node_group(const StringName &value) {
	if (graze_targets.config.node_group == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.node_group = value;
	apply_graze_detector_config();
}

StringName PatternSpawner2D::get_graze_filter_group() const {
	return graze_targets.config.filter_group;
}

void PatternSpawner2D::set_graze_filter_group(const StringName &value) {
	if (graze_targets.config.filter_group == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.filter_group = value;
	apply_graze_detector_config();
}

NodePath PatternSpawner2D::get_graze_target_path() const {
	return graze_targets.config.target_path;
}

void PatternSpawner2D::set_graze_target_path(const NodePath &p_path) {
	if (!node_path_type_ok<Node2D>(this, p_path, "graze_target_path", "Node2D")) {
		return;
	}
	if (graze_targets.config.target_path == p_path) {
		return; // same value: not a configuration change
	}
	graze_targets.config.target_path = p_path;
	apply_graze_detector_config();
}

String PatternSpawner2D::get_graze_node_name() const {
	return graze_targets.config.node_name;
}

void PatternSpawner2D::set_graze_node_name(const String &value) {
	if (graze_targets.config.node_name == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.node_name = value;
	apply_graze_detector_config();
}

PatternSpawner2D::HomingNodeNameMatch PatternSpawner2D::get_graze_node_name_match_mode() const {
	return (HomingNodeNameMatch)graze_targets.config.node_name_match;
}

void PatternSpawner2D::set_graze_node_name_match_mode(HomingNodeNameMatch value) {
	if (!TargetSource2D::check_name_match((int)value, get_class(), "graze_node_name_match_mode")) {
		return;
	}
	if (graze_targets.config.node_name_match == (int)value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.node_name_match = (int)value;
	apply_graze_detector_config();
}

bool PatternSpawner2D::get_graze_node_name_case_sensitive() const {
	return graze_targets.config.node_name_case_sensitive;
}

void PatternSpawner2D::set_graze_node_name_case_sensitive(bool value) {
	if (graze_targets.config.node_name_case_sensitive == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.node_name_case_sensitive = value;
	apply_graze_detector_config();
}

NodePath PatternSpawner2D::get_graze_children_parent_path() const {
	return graze_targets.config.children_parent_path;
}

void PatternSpawner2D::set_graze_children_parent_path(const NodePath &p_path) {
	if (graze_targets.config.children_parent_path == p_path) {
		return; // same value: not a configuration change
	}
	graze_targets.config.children_parent_path = p_path;
	apply_graze_detector_config();
}

bool PatternSpawner2D::get_graze_children_recursive() const {
	return graze_targets.config.children_recursive;
}

void PatternSpawner2D::set_graze_children_recursive(bool value) {
	if (graze_targets.config.children_recursive == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.children_recursive = value;
	apply_graze_detector_config();
}

PackedVector2Array PatternSpawner2D::get_graze_global_positions() const {
	return graze_targets.config.global_positions;
}

void PatternSpawner2D::set_graze_global_positions(const PackedVector2Array &value) {
	if (!TargetSource2D::check_positions(value, get_class(), "graze_global_positions")) {
		return;
	}
	if (graze_targets.config.global_positions == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.global_positions = value;
	apply_graze_detector_config();
}

double PatternSpawner2D::get_graze_update_interval() const {
	return graze_targets.config.update_interval;
}

void PatternSpawner2D::set_graze_update_interval(double value) {
	if (!TargetSource2D::check_update_interval(value, get_class(), "graze_update_interval")) {
		return;
	}
	if (graze_targets.config.update_interval == value) {
		return; // same value: not a configuration change
	}
	graze_targets.config.update_interval = value;
	apply_graze_detector_config();
}

GrazeDetector2D &PatternSpawner2D::graze_detector_ref() const {
	return graze_targets.detector(get_instance_id(), graze_detector_config());
}

const std::shared_ptr<GrazeDetector2D> &PatternSpawner2D::graze_detector_shared() const {
	return graze_targets.shared_detector(get_instance_id(), graze_detector_config());
}

GrazeDetector2D::Config PatternSpawner2D::graze_detector_config() const {
	return graze_targets.effective((int)graze_target_source);
}

void PatternSpawner2D::apply_graze_detector_config() {
	graze_targets.push(graze_detector_config());
	on_config_changed();
	refresh_graze_preview();
}

void PatternSpawner2D::collect_graze_targets(std::vector<GrazeTarget2D> &r_targets) const {
	graze_targets.collect(*this, get_bullet_factory(), graze_detector_config(), r_targets);
}

int PatternSpawner2D::refresh_graze_targets() {
	if (!is_inside_tree()) {
		UtilityFunctions::push_error((String(get_class()) + ".refresh_graze_targets: spawner is outside the scene tree, nothing refreshed."));
		return 0;
	}
	graze_targets.mark_due(*this, get_bullet_factory(), graze_detector_config());
	// Rescan through the same path the runtime and the preview read.
	collect_graze_targets(graze_targets_scratch);
	const int found = (int)graze_targets_scratch.size();
	refresh_graze_preview();
	return found;
}

void PatternSpawner2D::connect_graze_zones(bool connect) {
	const Callable on_changed = callable_mp_safe(this, &PatternSpawner2D::_on_graze_zone_changed);
	const StringName changed("changed");
	for (int i = 0; i < graze_zones.size(); ++i) {
		Ref<GrazeZone2D> zone = graze_zones[i];
		if (zone.is_null()) {
			continue;
		}
		const bool connected = zone->is_connected(changed, on_changed);
		if (connect && !connected) {
			zone->connect(changed, on_changed);
		} else if (!connect && connected) {
			zone->disconnect(changed, on_changed);
		}
	}
}

void PatternSpawner2D::_on_graze_zone_changed() {
	on_config_changed();
	refresh_graze_preview();
}

Array PatternSpawner2D::spawner_graze_zones(bool &r_any) {
	// The setter guarantees at most 4 zones or nulls; a script that mutated
	// the array in place (append) is caught here: the usable entries arm,
	// the rest is reported once.
	Array zones;
	bool any = false;
	bool misuse = graze_zones.size() > BulletVolley2D::MAX_GRAZE_ZONES;
	for (int i = 0; i < graze_zones.size() && i < BulletVolley2D::MAX_GRAZE_ZONES; ++i) {
		const Variant entry = graze_zones[i];
		GrazeZone2D *zone = live_object2d<GrazeZone2D>(entry);
		if (zone == nullptr && entry.get_type() != Variant::NIL) {
			misuse = true;
		}
		zones.push_back(zone != nullptr ? Variant(Ref<GrazeZone2D>(zone)) : Variant());
		any = any || zone != nullptr;
	}
	if (misuse && !graze_zones_misuse_warned) {
		graze_zones_misuse_warned = true;
		UtilityFunctions::push_warning((String(get_class()) + ": graze_zones was changed in place and holds more than 4 zones or entries that are not GrazeZone2D; only the first 4 zones are used. Assign the whole array instead (graze_zones = [...])."));
	}
	r_any = any;
	return zones;
}

Array PatternSpawner2D::resolve_graze_targets() const {
	Array out;
	collect_graze_targets(graze_targets_scratch);
	for (const GrazeTarget2D &target : graze_targets_scratch) {
		// Points (Mouse, Global Positions) are no nodes: their position.
		out.push_back(graze_is_point_target2d(target.id) ? Variant(target.position) : Variant(ObjectDB::get_instance(ObjectID(target.id))));
	}
	return out;
}

// ---- Ring preview --------------------------------------------------------

bool PatternSpawner2D::graze_preview_active() const {
	if (!graze_enabled || !graze_show_preview || !is_inside_tree()) {
		return false;
	}
	return Engine::get_singleton()->is_editor_hint() || graze_preview_during_runtime;
}

void PatternSpawner2D::graze_preview_free_item() {
	if (graze_preview_item.is_valid()) {
		RenderingServer::get_singleton()->free_rid(graze_preview_item);
		graze_preview_item = RID();
	}
	graze_preview_circles.clear();
	graze_preview_shown = false;
}

// Repaints the item from graze_preview_circles (only when they changed).
void PatternSpawner2D::graze_preview_draw() {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(graze_preview_item);
	++graze_preview_draw_count;
	graze_preview_rings_drawn = 0;
	PackedVector2Array points;
	for (const GrazePreviewCircle2D &c : graze_preview_circles) {
		if (!c.center.is_finite() || !Math::is_finite(c.radius) || c.radius <= 0.0) {
			continue;
		}
		// Enough points for a smooth ring at any preview size. Clamped
		// before the cast: a huge radius overflows an int.
		const int segments = (int)CLAMP((double)c.radius / 4.0, 24.0, 128.0);
		// The points CanvasItem::draw_arc(center, radius, 0, TAU, segments)
		// lays out: `segments` points, the last one closing the ring.
		points.resize(segments);
		bool finite = true;
		for (int k = 0; k < segments; ++k) {
			const real_t theta = ((real_t)k / ((real_t)segments - 1.0f)) * (real_t)Math::TAU;
			const Vector2 point = c.center + Vector2(Math::cos(theta), Math::sin(theta)) * c.radius;
			finite = finite && point.is_finite();
			points.set(k, point);
		}
		// A finite center and radius whose sum leaves float32: never hand
		// non-finite points to the canvas (the editor's renderer crashes).
		if (!finite) {
			continue;
		}
		++graze_preview_rings_drawn;
		rs->canvas_item_add_polyline(graze_preview_item, points, PackedColorArray({ c.color }), graze_preview_drawn_width, false);
	}
}

void PatternSpawner2D::refresh_graze_preview() {
	if (!is_inside_tree()) {
		return;
	}
	const bool active = graze_preview_active();
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!active) {
		if (graze_preview_item.is_valid()) {
			rs->canvas_item_set_visible(graze_preview_item, false);
			graze_preview_shown = false;
		}
		return;
	}
	if (!graze_preview_item.is_valid()) {
		graze_preview_item = rs->canvas_item_create();
		rs->canvas_item_set_parent(graze_preview_item, get_canvas());
		// A new item starts visible: hidden until the refresh below decides,
		// so the cached flag always matches the server.
		rs->canvas_item_set_visible(graze_preview_item, false);
		graze_preview_circles.clear();
		graze_preview_shown = false;
		apply_graze_preview_z_order();
	}
	// It lives on the canvas, not under this node: what a child inherits
	// (visibility, visibility layer, light mask) is copied over, every
	// refresh (the server has no getter: a cached "already set" flag that
	// drifted from it once showed a hidden spawner's rings).
	graze_preview_shown = is_visible_in_tree();
	rs->canvas_item_set_visible(graze_preview_item, graze_preview_shown);
	rs->canvas_item_set_visibility_layer(graze_preview_item, get_visibility_layer());
	rs->canvas_item_set_light_mask(graze_preview_item, get_light_mask());
	graze_preview_scratch.clear();
	// Every zone rings the same targets: resolved once.
	collect_graze_targets(graze_targets_scratch);
	for (int z = 0; z < graze_zones.size() && z < BulletVolley2D::MAX_GRAZE_ZONES; ++z) {
		const Variant entry = graze_zones[z];
		const GrazeZone2D *zone = live_object2d<GrazeZone2D>(entry);
		if (zone == nullptr || !zone->enabled) {
			continue;
		}
		append_graze_zone_circles2d(*zone, z, graze_targets_scratch.data(), (int)graze_targets_scratch.size(), graze_preview_scratch);
	}
	const float width = (float)graze_preview_line_width;
	if (graze_preview_scratch == graze_preview_circles && width == graze_preview_drawn_width && graze_preview_draw_count > 0) {
		return; // unchanged: no redraw
	}
	graze_preview_circles = graze_preview_scratch;
	graze_preview_drawn_width = width;
	graze_preview_draw();
}

void PatternSpawner2D::apply_graze_preview_z_order() {
	if (graze_preview_item.is_valid()) {
		RenderingServer *rs = RenderingServer::get_singleton();
		rs->canvas_item_set_z_index(graze_preview_item, preview.z_index);
		rs->canvas_item_set_z_as_relative_to_parent(graze_preview_item, preview.z_as_relative);
		graze_preview_applied_z = preview.z_index; // what the item holds (the server has no getter)
		graze_preview_applied_z_relative = preview.z_as_relative;
	}
}

Array PatternSpawner2D::debug_get_graze_preview_circles() const {
	Array out;
	if (!graze_preview_item.is_valid() || !graze_preview_shown) {
		return out;
	}
	for (const GrazePreviewCircle2D &c : graze_preview_circles) {
		Dictionary d;
		d["center"] = c.center;
		d["radius"] = c.radius;
		d["color"] = c.color;
		d["zone_index"] = c.zone_index;
		d["ring_index"] = c.ring_index;
		d["target_id"] = (int64_t)c.target_id;
		out.push_back(d);
	}
	return out;
}

Dictionary PatternSpawner2D::debug_get_graze_preview_stats() const {
	const bool alive = graze_preview_item.is_valid();
	Dictionary d;
	d["active"] = graze_preview_active();
	d["visible"] = alive && graze_preview_shown;
	d["circles"] = alive ? (int64_t)graze_preview_circles.size() : (int64_t)0;
	d["draws"] = graze_preview_draw_count;
	d["rings_drawn"] = alive ? (int64_t)graze_preview_rings_drawn : (int64_t)0; // rings handed to the canvas by the last draw
	d["z_index"] = alive ? Variant(graze_preview_applied_z) : Variant(); // what the item was given
	d["z_as_relative"] = alive ? Variant(graze_preview_applied_z_relative) : Variant();
	return d;
}

Dictionary PatternSpawner2D::debug_get_graze_detector_stats() const {
	const GrazeDetector2D &detector = graze_detector_ref();
	Dictionary d;
	d["scans"] = (int64_t)detector.scans;
	d["lists"] = detector.get_list_count();
	d["shares_factory_lists"] = detector.shares_factory_lists();
	return d;
}

} // namespace BlastBullets2D
