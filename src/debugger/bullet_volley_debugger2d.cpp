#include "debugger/bullet_volley_debugger2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/instance_color2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/mesh_buffer2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "debugger/debug_pen2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cstddef>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int FLOATS_PER_HITBOX = 12; // a 2D transform and a color
constexpr double STATS_EVERY_SEC = 0.25; // slow enough to be read
#ifdef DEBUG_ENABLED
constexpr double HINT_SEC = 10.0; // on the screen, and in Godot's output for good
constexpr int64_t HINTS_SHOWN = 3;
#endif
constexpr real_t TOUCH_PIXELS = 12; // how close the mouse has to come to a small bullet

const BulletVolley2D *living_volley(uint64_t id) {
	const BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(id)));
	return volley != nullptr && !volley->is_queued_for_deletion() ? volley : nullptr;
}

String plural(int64_t count, const char *one, const char *many) {
	return String::num_int64(count) + " " + (count == 1 ? one : many);
}

} // namespace

// ---- On, off and what it shows -----------------------------------------------------

BulletVolleyDebugger2D::~BulletVolleyDebugger2D() {
	// Only the server's items: the connections went with this object, and
	// nothing here runs user code.
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs == nullptr) {
		return;
	}
	for (const ShownVolley &shown : volleys) {
		rs->free_rid(shown.item);
	}
	for (const RID &layer : layers) {
		if (layer.is_valid()) {
			rs->free_rid(layer);
		}
	}
}

void BulletVolleyDebugger2D::configure(Node *new_container_to_debug, const String &new_debugger_name) {
	set_is_debugger_enabled(false); // lets go of the container it had
	container_to_debug.set(new_container_to_debug);
	set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
	set_process_mode(Node::PROCESS_MODE_ALWAYS); // a paused game can be looked at
	set_name(new_debugger_name);
}

void BulletVolleyDebugger2D::set_is_debugger_enabled(bool value) {
	if (is_debugger_enabled == value) {
		return;
	}
	if (!value) {
		disable();
	} else if (Node *container = container_to_debug.get()) {
		enable(*container);
	} else {
		UtilityFunctions::push_error("BulletVolleyDebugger2D::enable with no container, call configure() first.");
	}
}

void BulletVolleyDebugger2D::enable(Node &container) {
	is_debugger_enabled = true;
	canvas = factory_canvas();
	const Callable enters = callable_mp_safe(this, &BulletVolleyDebugger2D::watch);
	const Callable exits = callable_mp_safe(this, &BulletVolleyDebugger2D::forget);
	if (!container.is_connected("child_entered_tree", enters)) {
		container.connect("child_entered_tree", enters);
	}
	if (!container.is_connected("child_exiting_tree", exits)) {
		container.connect("child_exiting_tree", exits);
	}
	const TypedArray<Node> already_there = container.get_children();
	volleys.reserve((size_t)already_there.size());
	for (int64_t i = 0; i < already_there.size(); ++i) {
		watch(live_object2d<Node>(already_there[i]));
	}
	stats_age = STATS_EVERY_SEC;
#ifdef DEBUG_ENABLED
	frame_began_usec = Time::get_singleton()->get_ticks_usec();
#endif
	set_physics_process(true);
	set_process(true);
}

void BulletVolleyDebugger2D::disable() {
	is_debugger_enabled = false;
	set_physics_process(false);
	set_process(false);
	if (Node *container = container_to_debug.get()) { // a freed one took the connections along
		const Callable enters = callable_mp_safe(this, &BulletVolleyDebugger2D::watch);
		const Callable exits = callable_mp_safe(this, &BulletVolleyDebugger2D::forget);
		if (container->is_connected("child_entered_tree", enters)) {
			container->disconnect("child_entered_tree", enters);
		}
		if (container->is_connected("child_exiting_tree", exits)) {
			container->disconnect("child_exiting_tree", exits);
		}
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	for (const ShownVolley &shown : volleys) {
		rs->free_rid(shown.item);
	}
	volleys.clear();
	for (int layer = 0; layer < LAYER_COUNT; ++layer) {
		if (layers[layer].is_valid()) {
			rs->free_rid(layers[layer]);
			layers[layer] = RID();
			layer_filled[layer] = false;
		}
	}
	marks.clear();
	inspector.stop();
	stats.clear();
	hints.clear();
#ifdef DEBUG_ENABLED
	unprepared.clear();
	ways_drawn.clear();
#endif
	motion_lines.clear();
	target_lines.clear();
}

void BulletVolleyDebugger2D::apply(const DebuggerSettings2D &new_settings) {
	settings = new_settings;
	RenderingServer *rs = RenderingServer::get_singleton();
	for (ShownVolley &shown : volleys) {
		rs->canvas_item_set_z_index(shown.item, settings.debugger_z_index);
		shown.settled = false; // drawn once more, in the new colors
	}
	for (const RID &layer : layers) {
		if (layer.is_valid()) {
			rs->canvas_item_set_z_index(layer, settings.debugger_z_index);
		}
	}
	if (settings.debugger_mark_sec <= 0.0) {
		marks.clear();
	}
}

BulletFactory2D *BulletVolleyDebugger2D::factory() const {
	return Object::cast_to<BulletFactory2D>(get_parent());
}

RID BulletVolleyDebugger2D::factory_canvas() const {
	const BulletFactory2D *owner = factory();
	return owner != nullptr && owner->is_inside_tree() ? owner->get_canvas() : RID();
}

// The factory may join another CanvasLayer or world at any time, and volleys
// may be there before the debugger is in the tree.
void BulletVolleyDebugger2D::follow_canvas() {
	const RID now = factory_canvas();
	if (now == canvas) {
		return;
	}
	canvas = now;
	RenderingServer *rs = RenderingServer::get_singleton();
	for (const ShownVolley &shown : volleys) {
		rs->canvas_item_set_parent(shown.item, canvas);
	}
	for (const RID &layer : layers) {
		if (layer.is_valid()) {
			rs->canvas_item_set_parent(layer, canvas);
		}
	}
}

// ---- Which volleys -----------------------------------------------------------------

void BulletVolleyDebugger2D::watch(Node *entered) {
	const BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(entered);
	if (volley == nullptr) {
		return; // a script's own child of the container is none of its business
	}
	const uint64_t id = volley->get_instance_id();
	for (const ShownVolley &shown : volleys) {
		if (shown.id == id) {
			return; // it came back
		}
	}
	ShownVolley shown;
	shown.id = id;
	shown.hitboxes.instantiate();
	shown.hitboxes->set_transform_format(MultiMesh::TRANSFORM_2D);
	shown.hitboxes->set_use_colors(true);
	shown.hitboxes->set_custom_aabb(never_culled_aabb2d());
	RenderingServer *rs = RenderingServer::get_singleton();
	shown.item = rs->canvas_item_create();
	rs->canvas_item_set_parent(shown.item, canvas);
	rs->canvas_item_set_visible(shown.item, false); // until its first drawing
	rs->canvas_item_set_z_index(shown.item, settings.debugger_z_index);
	rs->canvas_item_add_multimesh(shown.item, shown.hitboxes->get_rid(), RID());
	volleys.push_back(shown);
}

void BulletVolleyDebugger2D::forget(Node *exiting) {
	const uint64_t id = exiting != nullptr ? (uint64_t)exiting->get_instance_id() : 0;
	for (size_t i = 0; i < volleys.size(); ++i) {
		if (volleys[i].id == id) {
			RenderingServer::get_singleton()->free_rid(volleys[i].item);
			volleys.erase(volleys.begin() + (std::ptrdiff_t)i);
			return;
		}
	}
}

// ---- Once per tick -----------------------------------------------------------------

void BulletVolleyDebugger2D::_physics_process(double delta) {
	if (!on_main_thread2d()) {
		return; // the factory above it is about to leave the sub thread
	}
	if (!is_debugger_enabled) {
		return;
	}
	follow_canvas();
	draw_volleys();
	draw_lines();
	inspector.note_place();
	// Marks age with the bullets: they stay while the world stands still.
	const BulletFactory2D *owner = factory();
	const bool runs = owner != nullptr && !owner->is_bullet_processing_paused() && is_inside_tree() && !get_tree()->is_paused();
	draw_marks();
	marks.age(runs ? delta * owner->get_time_scale() : 0.0);
}

void BulletVolleyDebugger2D::show_volley(ShownVolley &shown, bool visible) {
	shown.shown = visible;
	RenderingServer::get_singleton()->canvas_item_set_visible(shown.item, visible); // never cached: the server cannot be asked
}

void BulletVolleyDebugger2D::draw_volleys() {
	const bool linear = takes_linear_colors2d(factory());
	if (linear != linear_colors) {
		linear_colors = linear;
		for (ShownVolley &shown : volleys) {
			shown.settled = false; // resting ones are drawn once more
		}
	}
	int drawn = 0;
	for (ShownVolley &shown : volleys) {
		const BulletVolley2D *volley = living_volley(shown.id);
		if (volley == nullptr) {
			show_volley(shown, false); // queued for deletion: it leaves the tree with the frame
			continue;
		}
		const bool flies = volley->is_volley_active();
		if ((!flies && !settings.debugger_draw_inactive) || (settings.debugger_max_providers > 0 && drawn >= settings.debugger_max_providers)) {
			show_volley(shown, false);
			shown.settled = false;
			continue;
		}
		++drawn;
		if (flies || !shown.settled) {
			draw_hitboxes(shown, *volley);
			shown.settled = !flies;
		}
		show_volley(shown, true);
	}
}

void BulletVolleyDebugger2D::draw_hitboxes(ShownVolley &shown, const BulletVolley2D &volley) {
	const Hitbox2D shape = volley.get_hitbox(0);
	if (shown.hitboxes->get_mesh().is_null() || !shown.shape.same_shape(shape)) {
		shown.shape = shape;
		shown.hitboxes->set_mesh(hitbox_mesh2d(shape));
	}
	const std::vector<Transform2D> &poses = volley.get_hitbox_poses();
	const int count = (int)poses.size();
	if (shown.hitboxes->get_instance_count() != count) {
		shown.hitboxes->set_instance_count(count);
	}
	if (count == 0) {
		return;
	}
	const Color flying = instance_color2d(settings.debugger_color, linear_colors);
	const Color parked = instance_color2d(settings.debugger_inactive_color, linear_colors);
	buffer.resize((int64_t)count * FLOATS_PER_HITBOX);
	float *to = buffer.ptrw();
	for (int i = 0; i < count; ++i, to += FLOATS_PER_HITBOX) {
		const bool flies = volley.has_bullet_flying(i);
		if (!flies && !settings.debugger_draw_inactive) {
			std::fill_n(to, FLOATS_PER_HITBOX, 0.0f); // no size: nothing to see
			continue;
		}
		const Transform2D &pose = poses[(size_t)i];
		const Color &color = flies ? flying : parked;
		to[0] = (float)pose.columns[0].x;
		to[1] = (float)pose.columns[1].x;
		to[2] = 0.0f;
		to[3] = (float)pose.columns[2].x;
		to[4] = (float)pose.columns[0].y;
		to[5] = (float)pose.columns[1].y;
		to[6] = 0.0f;
		to[7] = (float)pose.columns[2].y;
		to[8] = color.r;
		to[9] = color.g;
		to[10] = color.b;
		to[11] = color.a;
	}
	shown.hitboxes->set_buffer(buffer);
}

RID BulletVolleyDebugger2D::redraw_layer(Layer layer, bool wanted) {
	RenderingServer *rs = RenderingServer::get_singleton();
	RID &item = layers[layer];
	if (!item.is_valid()) {
		if (!wanted) {
			return RID();
		}
		item = rs->canvas_item_create();
		rs->canvas_item_set_parent(item, canvas);
		rs->canvas_item_set_z_index(item, settings.debugger_z_index);
		rs->canvas_item_set_draw_index(item, 1000000 + (int)layer); // over the hitboxes
	} else if (layer_filled[layer]) {
		rs->canvas_item_clear(item);
	}
	layer_filled[layer] = wanted;
	return wanted ? item : RID();
}

void BulletVolleyDebugger2D::draw_lines() {
	MeshBuffer2D<Vector2> motion;
	MeshBuffer2D<Vector2> targets;
	if (settings.debugger_motion_sec > 0.0 || settings.debugger_draw_targets) {
		for (const ShownVolley &shown : volleys) {
			const BulletVolley2D *volley = shown.shown ? living_volley(shown.id) : nullptr;
			if (volley == nullptr || !volley->is_volley_active()) {
				continue;
			}
			if (settings.debugger_motion_sec > 0.0) {
				volley->append_motion_lines(settings.debugger_motion_sec, motion);
			}
			if (settings.debugger_draw_targets) {
				volley->append_target_lines(targets);
			}
		}
	}
	motion_lines = packed_copy<PackedVector2Array>(motion);
	target_lines = packed_copy<PackedVector2Array>(targets);
	const RID item = redraw_layer(LAYER_LINES, !motion.empty() || !targets.empty());
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!targets.empty()) {
		rs->canvas_item_add_multiline(item, target_lines, PackedColorArray({ settings.debugger_target_color }), -1.0);
	}
	if (!motion.empty()) {
		Color color = settings.debugger_color.lightened(0.5);
		color.a = 1;
		rs->canvas_item_add_multiline(item, motion_lines, PackedColorArray({ color }), -1.0);
	}
}

// ---- What happened -----------------------------------------------------------------

void BulletVolleyDebugger2D::mark(uint64_t volley, int bullet, const Hitbox2D &box, BulletMarkKind2D kind, const String &text) {
	if (!is_debugger_enabled) {
		return;
	}
	marks.add(box, kind, text, settings.debugger_mark_sec);
	if (volley == 0) {
		return;
	}
	inspector.note_event(volley, bullet, text);
	for (ShownVolley &shown : volleys) {
		if (shown.id == volley) {
			if (bullet >= (int)shown.last_words.size()) {
				shown.last_words.resize((size_t)bullet + 1);
			}
			shown.last_words[(size_t)bullet] = text;
			return;
		}
	}
}

void BulletVolleyDebugger2D::draw_marks() {
	const RID item = redraw_layer(LAYER_MARKS, !marks.empty());
	const BulletFactory2D *owner = factory();
	if (!item.is_valid() || owner == nullptr) {
		return;
	}
	if (settings.debugger_draw_labels) {
		const DebugPen2D pen(*owner, settings.debugger_text_size);
		marks.draw(item, settings, &pen);
	} else {
		marks.draw(item, settings, nullptr);
	}
}

// ---- Once per frame ----------------------------------------------------------------

void BulletVolleyDebugger2D::_process(double delta) {
	if (!on_main_thread2d()) {
		return; // the factory above it is about to leave the sub thread
	}
	const BulletFactory2D *owner = factory();
	if (!is_debugger_enabled || owner == nullptr || !owner->is_inside_tree()) {
		return;
	}
#ifdef DEBUG_ENABLED
	time_unprepared(delta);
#endif
	const DebugPen2D pen(*owner, settings.debugger_text_size);
	if (settings.debugger_inspect_at_mouse && pen.ready()) {
		std::vector<uint64_t> shown_ones;
		shown_ones.reserve(volleys.size());
		for (const ShownVolley &shown : volleys) {
			if (shown.shown) {
				shown_ones.push_back(shown.id);
			}
		}
		inspector.look_at(owner->get_global_mouse_position(), pen.pixel() * TOUCH_PIXELS, shown_ones, settings.debugger_draw_inactive);
	} else {
		inspector.leave_mouse();
	}
	inspector.refresh(delta);
	for (const ShownVolley &shown : volleys) {
		int bullet = -1;
		if (inspector.asks_what_happened(shown.id, bullet) && bullet < (int)shown.last_words.size() && !shown.last_words[(size_t)bullet].is_empty()) {
			inspector.note_event(shown.id, bullet, shown.last_words[(size_t)bullet]);
		}
	}
	stats_age += delta;
	if (!settings.debugger_draw_stats) {
		stats.clear();
	} else if (stats.is_empty() || stats_age >= STATS_EVERY_SEC) {
		stats_age = 0.0;
		read_stats();
	}
	PackedStringArray corner = stats;
#ifdef DEBUG_ENABLED
	if (hint_age < HINT_SEC) {
		corner.append_array(hints.slice(std::max<int64_t>(0, hints.size() - HINTS_SHOWN)));
	}
#endif
	const RID item = redraw_layer(LAYER_CARD, pen.ready() && (inspector.has_bullet() || !corner.is_empty()));
	if (!item.is_valid()) {
		return;
	}
	if (!corner.is_empty()) {
		pen.write_box(item, pen.screen().position + Vector2(8, 8), corner, settings.debugger_color);
	}
	inspector.draw(item, settings, pen);
}

#ifdef DEBUG_ENABLED
void BulletVolleyDebugger2D::warm_up_missing(const String &what) {
	unprepared.push_back({ Engine::get_singleton()->get_process_frames(), what });
}

// Godot draws after this step, so a frame ends where the next one comes by. The
// whole frame is measured: nobody can tell how much of it was the shader.
void BulletVolleyDebugger2D::time_unprepared(double delta) {
	const uint64_t now = Time::get_singleton()->get_ticks_usec();
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	hint_age += delta;
	PackedStringArray names;
	for (const Unprepared &one : unprepared) {
		if (one.frame < frame && !names.has(one.what)) {
			names.push_back(one.what);
		}
	}
	if (!names.is_empty()) {
		const String text = "First frame using " + String(", ").join(names) + " took " + String::num_int64((int64_t)((now - frame_began_usec + 500) / 1000)) + " ms. Call factory.warm_up(data) while the level loads.";
		hints.push_back(text);
		hint_age = 0.0;
		UtilityFunctions::print("BlastBullets2D: " + text);
		unprepared.erase(std::remove_if(unprepared.begin(), unprepared.end(), [frame](const Unprepared &one) { return one.frame < frame; }), unprepared.end());
	}
	frame_began_usec = now;
}
#endif

void BulletVolleyDebugger2D::read_stats() {
	const Dictionary now = factory()->get_frame_stats();
	const Dictionary culling = factory()->debug_get_collision_culling_stats();
	const auto count = [&now](const char *name) { return (int64_t)now[name]; };
	stats.clear();
	stats.push_back(plural(count("active_bullets"), "bullet", "bullets") + " flying in " + plural(count("active_volleys"), "volley", "volleys"));
	if ((int64_t)culling["asleep"] > 0) {
		stats.push_back("nothing to hit nearby: " + String::num_int64((int64_t)culling["asleep"]));
	}
	stats.push_back("waiting in the pool: " + plural(count("pooled_volleys"), "volley", "volleys"));
	if (count("parked_volleys") > 0) {
		stats.push_back("frozen: " + plural(count("parked_volleys"), "volley", "volleys"));
	}
	stats.push_back("volleys from the pool: " + String::num_int64(count("pool_hits")) + ", made new: " + String::num_int64(count("pool_misses")));
	stats.push_back("contacts so far: " + String::num_int64(count("collision_records_total")));
	stats.push_back("last tick: " + String::num((double)count("physics_tick_usec") / 1000.0, 2) + " ms, longest " + String::num((double)count("peak_physics_tick_usec") / 1000.0, 2) + " ms");
}

// ---- Tests -------------------------------------------------------------------------

Array BulletVolleyDebugger2D::debug_get_meshes() const {
	Array out;
	for (const ShownVolley &shown : volleys) {
		Dictionary d;
		d["provider"] = (int64_t)shown.id;
		d["visible"] = shown.shown;
		d["z_index"] = settings.debugger_z_index;
		d["multimesh"] = shown.hitboxes;
		d["canvas"] = canvas;
		out.push_back(d);
	}
	return out;
}

Dictionary BulletVolleyDebugger2D::debug_get_layers() const {
	Dictionary d;
	d["marks"] = marks.readout();
	d["labels"] = marks.empty() ? Array() : marks.written();
	d["motion"] = motion_lines;
	d["targets"] = target_lines;
	d["card"] = inspector.readout();
	d["stats"] = stats;
	return d;
}

} // namespace BlastBullets2D
