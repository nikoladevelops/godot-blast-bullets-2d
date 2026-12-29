// Bullet world: time scale, despawn bounds and the area clears/counts.

#include "core/emit_on2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"
#include "laser/laser_volley2d.hpp"

using namespace godot;

namespace BlastBullets2D {

// Node name of the despawn bounds preview (tilde: internal, sorts last).

void BulletFactory2D::set_time_scale(double value) {
	// Any finite scale: one volley tick covers at most MAX_VOLLEY_TICK_DELTA.
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D: time_scale must be a finite number >= 0, keeping the old value.");
		return;
	}
	time_scale = value;
	hit_stop_left = 0.0; // the script owns the scale from now on
}

void BulletFactory2D::hit_stop(double duration_sec, double scale) {
	if (!Math::is_finite(duration_sec) || duration_sec < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D: hit_stop duration_sec must be finite and >= 0, nothing changed.");
		return;
	}
	if (!Math::is_finite(scale) || scale < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D: hit_stop time_scale must be finite and >= 0, nothing changed.");
		return;
	}
	if (duration_sec == 0.0) {
		return;
	}
	if (hit_stop_left > 0.0) {
		hit_stop_left = MAX(hit_stop_left, duration_sec);
		time_scale = MIN(time_scale, scale);
		return;
	}
	hit_stop_restore_scale = time_scale;
	hit_stop_left = duration_sec;
	time_scale = scale;
}

void BulletFactory2D::cancel_hit_stop() {
	if (hit_stop_left <= 0.0) {
		return;
	}
	hit_stop_left = 0.0;
	time_scale = hit_stop_restore_scale;
}

void BulletFactory2D::advance_hit_stop(double real_delta) {
	if (hit_stop_left <= 0.0) {
		return;
	}
	hit_stop_left -= real_delta;
	if (hit_stop_left <= 1e-9) {
		// Over (also when this step overshot 0): the scale it had comes back.
		hit_stop_left = 0.0;
		time_scale = hit_stop_restore_scale;
	}
}

void BulletFactory2D::set_time_scale_for_mask(int64_t can_hit_mask, double scale) {
	if (can_hit_mask <= 0 || can_hit_mask > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error("set_time_scale_for_mask: can_hit_mask must be between 1 and 4294967295 (time_scale slows everything), nothing changed.");
		return;
	}
	if (!Math::is_finite(scale) || scale < 0.0) {
		UtilityFunctions::push_error("set_time_scale_for_mask: time_scale must be a finite number >= 0, keeping the old value.");
		return;
	}
	for (size_t i = 0; i < mask_time_scales.size(); ++i) {
		if (mask_time_scales[i].can_hit_mask != (uint32_t)can_hit_mask) {
			continue;
		}
		if (scale == 1.0) {
			mask_time_scales.erase(mask_time_scales.begin() + (int64_t)i);
		} else {
			mask_time_scales[i].scale = scale;
		}
		return;
	}
	if (scale != 1.0) {
		mask_time_scales.push_back({ (uint32_t)can_hit_mask, scale });
	}
}

double BulletFactory2D::get_time_scale_for_mask(int64_t can_hit_mask) const {
	for (const MaskTimeScale2D &entry : mask_time_scales) {
		if ((int64_t)entry.can_hit_mask == can_hit_mask) {
			return entry.scale;
		}
	}
	return 1.0;
}

double BulletFactory2D::mask_time_factor(int64_t collision_mask) const {
	double factor = 1.0;
	for (const MaskTimeScale2D &entry : mask_time_scales) {
		if ((collision_mask & (int64_t)entry.can_hit_mask) != 0) {
			factor *= entry.scale;
		}
	}
	return factor;
}

void BulletFactory2D::set_despawn_bounds_enabled(bool value) {
	despawn_bounds_enabled = value;
	refresh_despawn_bounds_preview();
}

void BulletFactory2D::set_despawn_bounds_rect(const Rect2 &value) {
	if (!Math::is_finite(value.position.x) || !Math::is_finite(value.position.y) || !Math::is_finite(value.size.x) || !Math::is_finite(value.size.y)) {
		UtilityFunctions::push_error("BulletFactory2D: despawn_bounds_rect must be finite, keeping the old value.");
		return;
	}
	despawn_bounds_rect = value.abs();
	refresh_despawn_bounds_preview();
}

void BulletFactory2D::set_despawn_bounds_color(const Color &value) {
	if (!Math::is_finite(value.r) || !Math::is_finite(value.g) || !Math::is_finite(value.b) || !Math::is_finite(value.a)) {
		UtilityFunctions::push_error("BulletFactory2D: despawn_bounds_color must be finite, keeping the old value.");
		return;
	}
	despawn_bounds_color = value;
	refresh_despawn_bounds_preview();
}

void BulletFactory2D::set_despawn_bounds_preview(bool value) {
	despawn_bounds_preview = value;
	refresh_despawn_bounds_preview();
}

void BulletFactory2D::set_despawn_bounds_preview_z_index(int value) {
	if (value < -4096 || value > 4096) {
		UtilityFunctions::push_error("BulletFactory2D: despawn_bounds_preview_z_index must be between -4096 and 4096, keeping the old value.");
		return;
	}
	despawn_bounds_preview_z_index = value;
	despawn_preview_item.set_z(value, true);
}

void BulletFactory2D::set_despawn_bounds_preview_during_runtime(bool value) {
	despawn_bounds_preview_during_runtime = value;
	refresh_despawn_bounds_preview();
}

bool BulletFactory2D::despawn_bounds_preview_active() const {
	if (!despawn_bounds_enabled || !despawn_bounds_preview || !is_inside_tree()) {
		return false;
	}
	return Engine::get_singleton()->is_editor_hint() || despawn_bounds_preview_during_runtime;
}

void BulletFactory2D::free_world_draw_items() {
	despawn_preview_item.free_item();
	laser_debug_item.free_item();
	laser_debug_boxes.clear();
}

void BulletFactory2D::refresh_despawn_bounds_preview() {
	if (is_tearing_down || !is_inside_tree()) {
		return;
	}
	const bool active = despawn_bounds_preview_active();
	if (!active) {
		despawn_preview_item.hide();
		return;
	}
	if (!despawn_preview_item.valid()) {
		despawn_preview_item.set_z(despawn_bounds_preview_z_index, true);
		despawn_preview_item.ensure(*this);
		despawn_preview_rect = Rect2();
		despawn_preview_color = Color();
		despawn_preview_item.draws = 0;
	}
	despawn_preview_item.sync(*this, true);
	if (despawn_preview_item.draws > 0 && despawn_preview_rect == despawn_bounds_rect && despawn_preview_color == despawn_bounds_color) {
		return; // unchanged: no redraw
	}
	despawn_preview_rect = despawn_bounds_rect;
	despawn_preview_color = despawn_bounds_color;
	despawn_preview_item.begin_draw();
	despawn_preview_drawn = false;
	if (despawn_preview_rect.size.x <= 0.0 || despawn_preview_rect.size.y <= 0.0) {
		return;
	}
	despawn_preview_drawn = canvas_draw_rect2d(despawn_preview_item.item, despawn_preview_rect, despawn_preview_color, true, -1.0);
	// The outline reads on any background: clearly stronger than the fill.
	Color outline = despawn_preview_color;
	outline.a = CLAMP(despawn_preview_color.a * 3.2f, 0.6f, 1.0f);
	canvas_draw_rect2d(despawn_preview_item.item, despawn_preview_rect, outline, false, 2.0f);
}

void BulletFactory2D::refresh_laser_debug_layer() {
	if (is_tearing_down || !is_inside_tree()) {
		return;
	}
	const bool enabled = get_is_debugger_enabled();
	if (!laser_debug_item.valid() && (!enabled || living_lasers.in_order().empty())) {
		return; // nothing drawn yet and nothing to draw
	}
	if (!laser_debug_item.valid()) {
		laser_debug_item.set_z(debugger_settings.debugger_z_index, true);
		laser_debug_item.ensure(*this);
	}
	const bool had_boxes = !laser_debug_boxes.empty();
	laser_debug_boxes.clear();
	if (enabled) {
		for (const LaserVolley2D *laser : living_lasers.in_order()) {
			if (laser_listed(laser)) {
				laser->append_debug_boxes(laser_debug_boxes);
			}
		}
	}
	laser_debug_color = debugger_settings.debugger_color;
	if (laser_debug_item.z_index != debugger_settings.debugger_z_index) {
		laser_debug_item.set_z(debugger_settings.debugger_z_index, true);
	}
	laser_debug_item.sync(*this, enabled);
	if (!had_boxes && laser_debug_boxes.empty()) {
		return;
	}
	laser_debug_item.begin_draw();
	RenderingServer *rs = RenderingServer::get_singleton();
	Color fill = laser_debug_color;
	fill.a = laser_debug_color.a * 0.35f;
	// Each box is a rect in its own pose: a rect never triangulates, so a
	// hairline box (a slow head's tiny segment) draws where a polygon of its
	// corners failed in float.
	for (const LaserDebugBox2D &box : laser_debug_boxes) {
		const Vector2 e = box.extents;
		const Rect2 rect(-e, e * (real_t)2.0);
		rs->canvas_item_add_set_transform(laser_debug_item.item, box.pose);
		canvas_draw_rect2d(laser_debug_item.item, rect, fill, true, -1.0);
		for (int layer = 0; layer < 2; ++layer) { // twice: a glowing beam shines through one
			canvas_draw_rect2d(laser_debug_item.item, rect, laser_debug_color, false, 2.0f);
		}
	}
	rs->canvas_item_add_set_transform(laser_debug_item.item, Transform2D());
}

Dictionary BulletFactory2D::debug_get_laser_debug_boxes() const {
	const bool alive = laser_debug_item.valid();
	Dictionary d;
	d["visible"] = alive && laser_debug_item.shown;
	d["draws"] = laser_debug_item.draws;
	d["color"] = alive ? laser_debug_color : Color();
	d["z_index"] = alive ? laser_debug_item.z_index : 0;
	Array boxes;
	if (alive) {
		for (const LaserDebugBox2D &box : laser_debug_boxes) {
			Dictionary e;
			e["laser"] = (int64_t)box.laser_id;
			e["beam"] = box.beam;
			e["transform"] = box.pose;
			e["extents"] = box.extents;
			boxes.push_back(e);
		}
	}
	d["boxes"] = boxes;
	return d;
}

Dictionary BulletFactory2D::debug_get_despawn_bounds_preview() const {
	const bool alive = despawn_preview_item.valid();
	Dictionary d;
	d["active"] = despawn_bounds_preview_active();
	d["exists"] = alive;
	d["visible"] = alive && despawn_preview_item.shown;
	d["rect"] = alive ? despawn_preview_rect : Rect2();
	d["color"] = alive ? despawn_preview_color : Color();
	d["draws"] = despawn_preview_item.draws;
	d["drawn"] = alive && despawn_preview_drawn; // the last redraw handed the rect to the canvas (finite corners)
	d["z_index"] = alive ? despawn_preview_item.z_index : 0;
	return d;
}

// Shared with the clash bombs (bullet_factory2d_clash.cpp).
bool area_args_valid(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, Rect2 &r_normalized) {
	if (circle) {
		if (!Math::is_finite(center.x) || !Math::is_finite(center.y) || !Math::is_finite(radius) || radius < 0.0) {
			UtilityFunctions::push_error(String(function_name) + ": center must be finite and radius a finite number >= 0.");
			return false;
		}
		return true;
	}
	if (!Math::is_finite(rect.position.x) || !Math::is_finite(rect.position.y) || !Math::is_finite(rect.size.x) || !Math::is_finite(rect.size.y)) {
		UtilityFunctions::push_error(String(function_name) + ": rect must be finite.");
		return false;
	}
	r_normalized = rect.abs();
	return true;
}

bool BulletFactory2D::can_hit_mask_valid(const String &function_name, int64_t can_hit_mask, const char *tail) {
	// A GDScript int is 64-bit; a collision mask holds 32 bits.
	if (can_hit_mask < 0 || can_hit_mask > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error(function_name + String(": can_hit_mask must be between 0 and 4294967295 (0 matches everything)") + String(tail));
		return false;
	}
	return true;
}

int BulletFactory2D::clear_bullets_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, int64_t can_hit_mask) {
	Rect2 normalized;
	if (!area_args_valid(function_name, circle, center, radius, rect, normalized) || !can_hit_mask_valid(function_name, can_hit_mask)) {
		return 0;
	}
	if (is_factory_busy) {
		UtilityFunctions::push_error(String(function_name) + ": BulletFactory2D is busy (a sweep is running). Clear after it, e.g. from the next frame.");
		return 0;
	}
	if (!is_ready || is_tearing_down) {
		UtilityFunctions::push_error(String(function_name) + ": BulletFactory2D is not ready or is being freed. Ignoring the request.");
		return 0;
	}
	// Same rules as clear_active_bullets(): not structural, busy latch held
	// across the on_bullet_disable callbacks of the sweep. The signals fire
	// AFTER the latch is released, so handlers can spawn (pickups, ...).
	const bool saved_busy = is_factory_busy;
	is_factory_busy = true;
	// The callbacks may free any volley or this factory (life).
	const std::vector<VolleyIterationEntry> snapshot = snapshot_living_volleys();
	const std::shared_ptr<bool> life = alive_flag;
	std::vector<BulletsTaken2D> records;
	int cleared = 0;
	for (const VolleyIterationEntry &entry : snapshot) {
		BulletVolley2D *volley = entry.volley;
		const uint64_t volley_id = entry.id;
		if (ObjectDB::get_instance(ObjectID(volley_id)) != volley || !volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		std::vector<int> indexes;
		if (circle) {
			volley->collect_indexes_in_circle(center, radius, indexes);
		} else {
			volley->collect_indexes_in_rect(normalized, indexes);
		}
		if (indexes.empty()) {
			continue;
		}
		cleared += clear_picked_bullets(volley, volley_id, indexes, nullptr, records);
		if (!*life) {
			return cleared; // a callback freed this factory
		}
	}
	is_factory_busy = saved_busy;
	announce_cleared_bullets(records);
	return cleared;
}

int BulletFactory2D::clear_picked_bullets(BulletVolley2D *volley, uint64_t volley_id, const std::vector<int> &indexes, const std::vector<uint64_t> *epochs, std::vector<BulletsTaken2D> &r_records) {
	// Poses before the clear: the last cleared bullet releases the life.
	std::vector<Vector2> places;
	places.reserve(indexes.size());
	for (const int index : indexes) {
		places.push_back(volley->all_cached_instance_transforms[index].columns[2]);
	}
	const std::shared_ptr<bool> life = alive_flag;
	BulletsTaken2D record;
	const int done = volley->disable_bullets_bulk(indexes, EFFECT_ON_CLEAR, epochs, SPLIT_CAUSE_CLEAR, false, "clear", &record.indexes);
	// A callback of the clear may have stopped it early (it freed the
	// volley): announce exactly the bullets it took, in their order.
	if (done > 0 && *life && ObjectDB::get_instance(ObjectID(volley_id)) == volley) {
		size_t k = 0;
		for (const int index : record.indexes) {
			while (indexes[k] != index) {
				++k;
			}
			record.positions.push_back(places[k]);
		}
		record.volley_id = volley_id;
		record.volley = volley;
		record.life_id = volley->get_life_id();
		r_records.push_back(std::move(record));
	}
	return done;
}

bool BulletFactory2D::announce_cleared_bullets(const std::vector<BulletsTaken2D> &records) {
	const std::shared_ptr<bool> life = alive_flag;
	for (const BulletsTaken2D &record : records) {
		if (ObjectDB::get_instance(ObjectID(record.volley_id)) != record.volley || record.volley->get_life_id() != record.life_id || is_tearing_down) {
			continue;
		}
		Array indexes;
		indexes.resize((int64_t)record.indexes.size());
		for (size_t k = 0; k < record.indexes.size(); ++k) {
			indexes[(int64_t)k] = record.indexes[k];
		}
		note_user_code();
		emit_on2d(this, "bullets_cleared", record.positions, record.volley, indexes);
		if (!*life) {
			return false;
		}
	}
	return true;
}

int BulletFactory2D::clear_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask) {
	return clear_bullets_in_area("clear_bullets_in_circle", true, center, radius, Rect2(), can_hit_mask);
}

int BulletFactory2D::clear_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask) {
	return clear_bullets_in_area("clear_bullets_in_rect", false, Vector2(), 0.0, rect, can_hit_mask);
}

int BulletFactory2D::end_lasers_in_circle(const Vector2 &center, real_t radius, bool fade, int64_t can_hit_mask) {
	return end_lasers_in_area("end_lasers_in_circle", true, center, radius, Rect2(), fade, can_hit_mask);
}

int BulletFactory2D::end_lasers_in_rect(const Rect2 &rect, bool fade, int64_t can_hit_mask) {
	return end_lasers_in_area("end_lasers_in_rect", false, Vector2(), 0.0, rect, fade, can_hit_mask);
}

int BulletFactory2D::end_lasers_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, bool fade, int64_t can_hit_mask) {
	Rect2 normalized;
	if (!area_args_valid(function_name, circle, center, radius, rect, normalized) || !can_hit_mask_valid(function_name, can_hit_mask)) {
		return 0;
	}
	// end_laser runs no user code (the next tick announces and signals).
	int n = 0;
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (laser_listed(laser) && (can_hit_mask == 0 || (laser->data.is_valid() && can_hit(can_hit_mask, laser->data->get_collision_mask()))) && laser->touches_area(circle, center, radius, normalized)) {
			laser->end_laser(fade);
			++n;
		}
	}
	return n;
}

namespace {
TypedArray<LaserVolley2D> lasers_in_area(const std::vector<LaserVolley2D *> &lasers, bool circle, const Vector2 &center, real_t radius, const Rect2 &normalized, int64_t can_hit_mask) {
	TypedArray<LaserVolley2D> out;
	for (LaserVolley2D *laser : lasers) {
		if (BulletFactory2D::laser_listed(laser) && (can_hit_mask == 0 || (laser->get_laser_data().is_valid() && BulletFactory2D::can_hit(can_hit_mask, laser->get_laser_data()->get_collision_mask()))) && laser->touches_area(circle, center, radius, normalized)) {
			out.push_back(laser);
		}
	}
	return out;
}
} // namespace

TypedArray<LaserVolley2D> BulletFactory2D::get_lasers_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask) const {
	Rect2 unused;
	if (!area_args_valid("get_lasers_in_circle", true, center, radius, Rect2(), unused) || !can_hit_mask_valid("get_lasers_in_circle", can_hit_mask)) {
		return TypedArray<LaserVolley2D>();
	}
	return lasers_in_area(living_lasers.in_order(), true, center, radius, Rect2(), can_hit_mask);
}

TypedArray<LaserVolley2D> BulletFactory2D::get_lasers_in_rect(const Rect2 &rect, int64_t can_hit_mask) const {
	Rect2 normalized;
	if (!area_args_valid("get_lasers_in_rect", false, Vector2(), 0.0, rect, normalized) || !can_hit_mask_valid("get_lasers_in_rect", can_hit_mask)) {
		return TypedArray<LaserVolley2D>();
	}
	return lasers_in_area(living_lasers.in_order(), false, Vector2(), 0.0, normalized, can_hit_mask);
}

int BulletFactory2D::count_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask) const {
	Rect2 unused;
	if (!area_args_valid("count_bullets_in_circle", true, center, radius, Rect2(), unused) || !can_hit_mask_valid("count_bullets_in_circle", can_hit_mask)) {
		return 0;
	}
	std::vector<int> found;
	int total = 0;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue; // like get_bullets_in_* and the clears
		}
		found.clear();
		volley->collect_indexes_in_circle(center, radius, found);
		total += (int)found.size();
	}
	return total;
}

namespace {
TypedArray<Dictionary> bullets_in_area(const std::vector<BulletVolley2D *> &volleys, bool circle, const Vector2 &center, real_t radius, const Rect2 &normalized, int64_t can_hit_mask) {
	TypedArray<Dictionary> out;
	std::vector<int> found;
	for (BulletVolley2D *volley : volleys) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !BulletFactory2D::can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		found.clear();
		if (circle) {
			volley->collect_indexes_in_circle(center, radius, found);
		} else {
			volley->collect_indexes_in_rect(normalized, found);
		}
		if (found.empty()) {
			continue;
		}
		PackedInt32Array indexes;
		PackedVector2Array positions;
		indexes.resize((int64_t)found.size());
		positions.resize((int64_t)found.size());
		for (size_t k = 0; k < found.size(); ++k) {
			indexes[(int64_t)k] = found[k];
			positions[(int64_t)k] = volley->get_bullet_transform(found[k]).columns[2];
		}
		Dictionary entry;
		entry["volley"] = volley;
		entry["bullet_indexes"] = indexes;
		entry["positions"] = positions;
		out.push_back(entry);
	}
	return out;
}
} // namespace

TypedArray<Dictionary> BulletFactory2D::get_bullets_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask) const {
	Rect2 unused;
	if (!area_args_valid("get_bullets_in_circle", true, center, radius, Rect2(), unused) || !can_hit_mask_valid("get_bullets_in_circle", can_hit_mask)) {
		return TypedArray<Dictionary>();
	}
	return bullets_in_area(living_volleys.in_order(), true, center, radius, Rect2(), can_hit_mask);
}

PackedVector2Array BulletFactory2D::get_bullet_positions_in_circle(const Vector2 &center, real_t radius, int64_t can_hit_mask) const {
	PackedVector2Array out;
	Rect2 unused;
	if (!area_args_valid("get_bullet_positions_in_circle", true, center, radius, Rect2(), unused) || !can_hit_mask_valid("get_bullet_positions_in_circle", can_hit_mask)) {
		return out;
	}
	// The positions get_bullets_in_circle lists, in the same order, without a
	// Dictionary per volley (dodge AI and aim assist call it every frame).
	std::vector<int> found;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		found.clear();
		volley->collect_indexes_in_circle(center, radius, found);
		for (const int i : found) {
			out.push_back(volley->get_bullet_transform(i).columns[2]);
		}
	}
	return out;
}

Dictionary BulletFactory2D::get_nearest_bullet(const Vector2 &position, real_t max_distance, int64_t can_hit_mask) const {
	Dictionary out;
	if (!Math::is_finite(position.x) || !Math::is_finite(position.y) || !Math::is_finite(max_distance) || max_distance < 0.0) {
		UtilityFunctions::push_error("get_nearest_bullet: position must be finite and max_distance a finite number >= 0.");
		return out;
	}
	if (!can_hit_mask_valid("get_nearest_bullet", can_hit_mask)) {
		return out;
	}
	// The circle search bounds the candidates; the strictly closer test keeps the
	// first found (volley order, then index) on a tie.
	std::vector<int> found;
	BulletVolley2D *best_volley = nullptr;
	int best_index = -1;
	Vector2 best_position;
	real_t best_d2 = 0.0;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		found.clear();
		volley->collect_indexes_in_circle(position, max_distance, found);
		for (const int i : found) {
			const Vector2 p = volley->get_bullet_transform(i).columns[2];
			const real_t dx = p.x - position.x;
			const real_t dy = p.y - position.y;
			const real_t d2 = dx * dx + dy * dy;
			if (best_volley == nullptr || d2 < best_d2) {
				best_volley = volley;
				best_index = i;
				best_position = p;
				best_d2 = d2;
			}
		}
	}
	if (best_volley != nullptr) {
		out["volley"] = best_volley;
		out["index"] = best_index;
		out["position"] = best_position;
	}
	return out;
}

TypedArray<Dictionary> BulletFactory2D::get_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask) const {
	Rect2 normalized;
	if (!area_args_valid("get_bullets_in_rect", false, Vector2(), 0.0, rect, normalized) || !can_hit_mask_valid("get_bullets_in_rect", can_hit_mask)) {
		return TypedArray<Dictionary>();
	}
	return bullets_in_area(living_volleys.in_order(), false, Vector2(), 0.0, normalized, can_hit_mask);
}

int BulletFactory2D::count_bullets_in_rect(const Rect2 &rect, int64_t can_hit_mask) const {
	Rect2 normalized;
	if (!area_args_valid("count_bullets_in_rect", false, Vector2(), 0.0, rect, normalized) || !can_hit_mask_valid("count_bullets_in_rect", can_hit_mask)) {
		return 0;
	}
	std::vector<int> found;
	int total = 0;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue; // like get_bullets_in_* and the clears
		}
		found.clear();
		volley->collect_indexes_in_rect(normalized, found);
		total += (int)found.size();
	}
	return total;
}

} // namespace BlastBullets2D
