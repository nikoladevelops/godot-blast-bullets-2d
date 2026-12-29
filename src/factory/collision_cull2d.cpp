#include "factory/collision_cull2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_body2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/static_body2d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {
constexpr float MAX_GROUP_REACH = 128.0f; // px: larger bullets always keep their shape
constexpr int MAX_START_NODES = 16; // the coarsest boxes a map starts from
constexpr int FIRST_TOUCHING = 32; // targets of one bullet: asked again for all when there are more
} // namespace

CollisionCull2D::~CollisionCull2D() {
	if (box_shape.is_valid() && PhysicsServer2D::get_singleton() != nullptr) {
		PhysicsServer2D::get_singleton()->free_rid(box_shape);
	}
	drop_turning_body();
}

void CollisionCull2D::drop_turning_body() {
	if (turning_body.is_valid() && PhysicsServer2D::get_singleton() != nullptr) {
		PhysicsServer2D::get_singleton()->free_rid(turning_body);
	}
	turning_body = RID();
	stepped_paused = false;
}

double CollisionCull2D::turning_body_angle() const {
	return ((Transform2D)PhysicsServer2D::get_singleton()->body_get_state(turning_body, PhysicsServer2D::BODY_STATE_TRANSFORM)).get_rotation();
}

bool CollisionCull2D::step_ran(BulletFactory2D &factory) {
	const SceneTree *tree = factory.get_tree();
	if (tree == nullptr) {
		return false;
	}
	if (!turning_body.is_valid()) {
		return !tree->is_paused();
	}
	const double angle = turning_body_angle();
	stepped_paused = angle != turned_to;
	turned_to = angle;
	return stepped_paused;
}

void CollisionCull2D::note_physics_frame(BulletFactory2D &factory) {
	const bool paused = factory.get_tree()->is_paused();
	if (!paused || turning_space != factory.physics_space) {
		drop_turning_body();
	}
	reports_held = paused && !stepped_paused;
	if (reports_held) {
		measured_ahead = false; // by the time a step comes, much may have moved
	}
	if (paused && !turning_body.is_valid() && factory.physics_space.is_valid() && (may_sleep() || !late.empty())) {
		PhysicsServer2D *server = PhysicsServer2D::get_singleton();
		turning_body = server->body_create();
		server->body_set_mode(turning_body, PhysicsServer2D::BODY_MODE_RIGID);
		server->body_set_collision_layer(turning_body, 0);
		server->body_set_collision_mask(turning_body, 0);
		server->body_set_param(turning_body, PhysicsServer2D::BODY_PARAM_GRAVITY_SCALE, 0.0);
		server->body_set_param(turning_body, PhysicsServer2D::BODY_PARAM_ANGULAR_DAMP_MODE, PhysicsServer2D::BODY_DAMP_MODE_REPLACE);
		server->body_set_param(turning_body, PhysicsServer2D::BODY_PARAM_ANGULAR_DAMP, 0.0);
		server->body_set_state(turning_body, PhysicsServer2D::BODY_STATE_CAN_SLEEP, false);
		server->body_set_state(turning_body, PhysicsServer2D::BODY_STATE_ANGULAR_VELOCITY, 1.0);
		turning_space = factory.physics_space;
		server->body_set_space(turning_body, turning_space);
		turned_to = turning_body_angle();
	}
	if (unswept_step && !reports_held) {
		unswept_step = false;
		if (may_sleep()) {
			wake_all(factory);
			forget();
		}
	}
	step_unseen = true; // the step of this frame
	step_frame = Engine::get_singleton()->get_physics_frames();
}

void CollisionCull2D::forget() {
	for (Group &g : groups) {
		g.measured = false;
		g.bounds = Bounds();
	}
	running = false;
	holding = false;
	balance = 0;
	drop_turning_body();
}

int CollisionCull2D::live_bullets(const BulletFactory2D &factory) {
	int live = 0;
	for (int index : factory.volley_set.get_active_indexes()) {
		if (index >= 0 && index < (int)factory.all_volleys.size() && factory.all_volleys[index] != nullptr) {
			live += factory.all_volleys[index]->active_bullets_counter;
		}
	}
	return live;
}

CollisionCull2D::Group *CollisionCull2D::group_for(uint32_t mask) {
	// A moving volley may read a map while a spawn from user code adds a group:
	// moved (never copied), the maps stay where they are.
	static_assert(std::is_nothrow_move_constructible_v<Group>);
	for (Group &g : groups) {
		if (g.mask == mask) {
			return &g;
		}
	}
	if ((int)groups.size() < MAX_GROUPS) {
		groups.emplace_back();
		groups.back().mask = mask;
		return &groups.back();
	}
	// More masks than maps: the last one covers the rest together (a cell is
	// marked when anything on any of them is near).
	groups.back().mask |= mask;
	return &groups.back();
}

void CollisionCull2D::note_volley(uint32_t mask, const Bounds &bounds, float reach, int asleep, int switches) {
	asleep_noted += asleep;
	switches_noted += switches;
	if (!running) {
		return; // stopped while this volley moved: the next sweep wakes it
	}
	note_newborn(mask, bounds, reach);
}

void CollisionCull2D::note_newborn(uint32_t mask, const Bounds &bounds, float reach) {
	Group *g = group_for(mask);
	g->bounds.merge(bounds);
	g->reach = std::max(g->reach, std::min(reach, MAX_GROUP_REACH));
}

bool CollisionCull2D::note_placed(const BulletVolley2D &volley, const Vector2 &at, double reach) {
	if (!running || volley.get_shape_space() != space || !at.is_finite() || !(reach <= (double)MAX_GROUP_REACH)) {
		return false;
	}
	Bounds bounds;
	bounds.add((float)at.x, (float)at.y);
	note_newborn(volley.get_shape_mask(), bounds, (float)reach);
	return true;
}

CollisionCull2D::View CollisionCull2D::view_for(const BulletVolley2D &volley) const {
	View found;
	if (!running || volley.get_shape_space() != space) {
		return found;
	}
	const uint32_t mask = volley.get_shape_mask();
	const uint64_t now = Engine::get_singleton()->get_physics_frames();
	for (const Group &g : groups) {
		// A map of more layers than the mask is only stricter.
		if (g.measured && (g.map_mask & mask) == mask && g.frame == now) {
			found = g.view;
			found.marked = g.marked.data();
			if (g.map_mask == mask) {
				break;
			}
		}
	}
	return found;
}

bool CollisionCull2D::may_run_for(const BulletFactory2D &factory, const BulletVolley2D &volley, float reach) const {
	if (!factory.collision_culling || !factory.is_factory_processing_bullets || volley.get_shape_space() != factory.physics_space || reach > MAX_GROUP_REACH) {
		return false;
	}
	// The spawning volley is not among the live ones yet.
	return running || ((rest_sweeps == 0 || always) && live_bullets(factory) + volley.amount_bullets >= factory.collision_culling_min_bullets);
}

bool CollisionCull2D::judges_before_step(const BulletFactory2D &factory, const BulletVolley2D &volley, float reach) const {
	const Engine *engine = Engine::get_singleton();
	return !(engine->is_in_physics_frame() && factory.sweep_physics_frame == engine->get_physics_frames()) && may_run_for(factory, volley, reach);
}

CollisionCull2D::View CollisionCull2D::view_for_newborn(BulletFactory2D &factory, const BulletVolley2D &volley, const Bounds &bounds, float reach) {
	if (!may_run_for(factory, volley, reach)) {
		return View();
	}
	const View swept = view_for(volley);
	if (bounds.inside(swept) && reach <= swept.max_reach) {
		return swept;
	}
	const int budget = std::min(volley.amount_bullets / NEWBORN_PER_QUERY, MAX_QUERIES);
	if (budget < 4 || bounds.empty()) {
		return reach <= swept.max_reach ? swept : View();
	}
	newborn.mask = volley.get_shape_mask();
	newborn.bounds = bounds;
	newborn.reach = reach;
	space = factory.physics_space;
	measure(factory, &newborn, 1, budget);
	if (!newborn.measured) {
		return View();
	}
	View found = newborn.view;
	found.marked = newborn.marked.data();
	return found;
}

void CollisionCull2D::wake_all(BulletFactory2D &factory) {
	for (BulletVolley2D *volley : factory.all_volleys) {
		if (volley != nullptr) {
			volley->wake_all_shapes();
		}
	}
}

bool CollisionCull2D::pays() {
	if (rest_sweeps > 0) {
		--rest_sweeps;
		return false;
	}
	if (!running) { // starts now: judged from the next sweep on
		balance = 0;
		balance_sweeps = 0;
		return true;
	}
	balance += asleep_noted - work - (int64_t)switches_noted * SWITCH_COST;
	work = 0;
	if (++balance_sweeps < BALANCE_SWEEPS) {
		return true;
	}
	const bool worth_it = balance > 0;
	balance = 0;
	balance_sweeps = 0;
	rest_sweeps = worth_it ? 0 : REST_SWEEPS;
	return worth_it;
}

void CollisionCull2D::measure_groups(BulletFactory2D &factory) {
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	space = factory.physics_space; // (its volleys move along to another world)
	last_queries = 0;
	last_found = 0;
	paint_rest = std::max(paint_rest - 1, 0);
	// A mask no bullet used in the last sweep needs no map.
	groups.erase(std::remove_if(groups.begin(), groups.end(), [](const Group &g) { return g.bounds.empty(); }), groups.end());
	measure(factory, groups.data(), (int)groups.size(), MAX_QUERIES);
	last_usec = Time::get_singleton()->get_ticks_usec() - started;
}

bool CollisionCull2D::covers_every_bullet() const {
	for (const Group &g : groups) {
		if (!g.measured || (g.mask & ~g.map_mask) != 0 || g.reach > g.view.max_reach) {
			return false;
		}
		View view = g.view;
		view.marked = g.marked.data();
		if (!g.bounds.empty() && !g.bounds.inside(view)) {
			return false;
		}
	}
	return true;
}

void CollisionCull2D::look_after_step(BulletFactory2D &factory) {
	if (!step_unseen) {
		return;
	}
	step_unseen = false;
	last_late = 0;
	measured_ahead = false;
	if (!step_ran(factory)) {
		return;
	}
	unswept_step = factory.sweep_physics_frame != step_frame;
	// Held back until this step: Godot forgets an overlap that ended before it
	// could report it, one that lasts is found again.
	late.clear();
	const bool ahead = running && asleep_noted > 0;
	if ((!ahead && known.empty()) || !factory.physics_space.is_valid()) {
		return;
	}
	PhysicsDirectSpaceState2D *state = PhysicsServer2D::get_singleton()->space_get_direct_state(factory.physics_space);
	if (state == nullptr) {
		return;
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	step_sec = factory.get_physics_process_delta_time();
	moved.clear();
	factory.query_crowd.forget(); // counted before the last sweep moved them
	drop_parted(factory, state);
	if (ahead) {
		looking = true;
		measure_groups(factory);
		looking = false;
		measured_ahead = true;
		// Good for this moment: also in the next step of the same drawn frame.
		const uint64_t now = Engine::get_singleton()->get_physics_frames();
		for (Group &g : groups) {
			g.frame = now;
		}
		std::vector<int> bullets;
		for (int index : factory.volley_set.get_active_indexes()) {
			BulletVolley2D *volley = index >= 0 && index < (int)factory.all_volleys.size() ? factory.all_volleys[index] : nullptr;
			if (volley == nullptr || volley->shapes_asleep == 0) {
				continue;
			}
			if (volley->shape_reach < 0.0f) {
				volley->measure_shape_reach(); // a bullet grew since the sweep
			}
			list_late(*volley, bullets);
			for (int bullet : bullets) {
				list_touching(factory, state, *volley, bullet, late);
			}
		}
		last_late = (int)late.size();
	}
	last_usec = Time::get_singleton()->get_ticks_usec() - started;
	look_usec += last_usec;
}

void CollisionCull2D::deliver_late(BulletFactory2D &factory) {
	// What goes on since before the bullet fell asleep is no new hit.
	late.erase(std::remove_if(late.begin(), late.end(), [this](const Overlap &o) {
		if (std::any_of(known.begin(), known.end(), [&o](const Overlap &k) { return k.is_same(o); })) {
			return true; // reported a step ago, and touching ever since
		}
		if (std::any_of(parted.begin(), parted.end(), [&o](const Contact &c) { return c.volley == o.volley && c.bullet == o.bullet && c.target == o.target && c.target_shape == o.target_shape; })) {
			known.push_back(o); // only our sleep ended it
			return true;
		}
		return false;
	}),
			late.end());
	parted.clear();
	if (reports_held) {
		return;
	}
	std::vector<Overlap> found;
	found.swap(late);
	const BulletFactory2D::LifeWatch watch = factory.watch_life();
	for (const Overlap &o : found) {
		// Whoever left since the step (or a script getter of a target read
		// before it took out) was not hit.
		if (!is_same_life(o) || o.volley->bullet_collision_epochs[(size_t)o.bullet] != o.epoch) {
			continue;
		}
		known.push_back(o);
		o.volley->note_late_overlap(o.is_area ? BulletVolley2D::CollisionType::AREA : BulletVolley2D::CollisionType::BODY, (int64_t)o.target_id, o.target_shape, o.bullet);
		if (watch.died()) {
			return;
		}
	}
}

void CollisionCull2D::list_late(const BulletVolley2D &volley, std::vector<int> &r_bullets) const {
	r_bullets.clear();
	const View view = view_for(volley);
	const uint8_t *near = nullptr;
	for (const Group &g : groups) {
		if (view.is_set() && g.marked.data() == view.marked && g.any_near && g.near.size() == g.marked.size()) {
			near = g.near.data();
		}
	}
	if (near == nullptr) {
		return;
	}
	for (int i = 0; i < (int)volley.shape_asleep.size(); ++i) {
		// (A new bullet that never moved was in no step yet.)
		if (volley.shape_asleep[(size_t)i] == BulletVolley2D::SHAPE_ASLEEP) {
			const Vector2 &at = volley.all_cached_shape_transforms[(size_t)i].columns[2];
			const int cell = view.cell_at((float)at.x, (float)at.y);
			if (cell >= 0 && near[cell] != 0) {
				r_bullets.push_back(i);
			}
		}
	}
}

TypedArray<Dictionary> CollisionCull2D::query_bullet(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const BulletVolley2D &volley, int bullet, const Vector2 &shift) {
	if (touch_query.is_null()) {
		touch_query.instantiate();
		touch_query->set_collide_with_areas(true);
	}
	touch_query->set_shape_rid(volley.volley_shape);
	Transform2D at = volley.all_cached_shape_transforms[(size_t)bullet];
	at.columns[2] += shift;
	touch_query->set_transform(at);
	touch_query->set_collision_mask(volley.shape_mask);
	BulletCrowd2D &crowd = factory.bullet_crowd();
	TypedArray<Dictionary> hits = crowd.intersect_shape(factory, state, touch_query, FIRST_TOUCHING);
	if (hits.size() >= FIRST_TOUCHING) {
		hits = crowd.intersect_shape(factory, state, touch_query, BulletCrowd2D::QUERY_LIMIT);
	}
	work += QUERY_COST;
	++last_queries;
	return hits;
}

bool CollisionCull2D::touched(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const BulletVolley2D &volley, int bullet, const RID &target, int target_shape, const Vector2 &motion) {
	// The bullet against where the target was = the bullet moved along with it
	// against where it is.
	const TypedArray<Dictionary> hits = query_bullet(factory, state, volley, bullet, motion);
	for (int64_t k = 0; k < hits.size(); ++k) {
		const Dictionary hit = hits[k];
		if ((RID)hit[rid_key] == target && (int)hit[shape_key] == target_shape) {
			return true;
		}
	}
	return false;
}

Vector2 CollisionCull2D::step_motion(const RID &body, uint64_t body_id) const {
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	const PhysicsServer2D::BodyMode mode = server->body_get_mode(body);
	if (mode == PhysicsServer2D::BODY_MODE_STATIC) {
		return Vector2();
	}
	Vector2 velocity = server->body_get_state(body, PhysicsServer2D::BODY_STATE_LINEAR_VELOCITY);
	if (mode == PhysicsServer2D::BODY_MODE_KINEMATIC && velocity != Vector2()) {
		// A moving platform's constant velocity moves what stands on it, not it.
		const StaticBody2D *platform = Object::cast_to<StaticBody2D>(ObjectDB::get_instance(ObjectID(body_id)));
		velocity -= platform != nullptr ? platform->get_constant_linear_velocity() : Vector2();
	}
	const Vector2 motion = velocity * (real_t)step_sec;
	return motion.is_finite() ? motion : Vector2();
}

void CollisionCull2D::list_touching(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, BulletVolley2D &volley, int bullet, std::vector<Overlap> &r_found) {
	Overlap o;
	o.volley_id = volley.get_instance_id();
	o.volley = &volley;
	o.life = volley.volley_generation;
	o.epoch = volley.bullet_collision_epochs[(size_t)bullet];
	o.bullet = bullet;
	const TypedArray<Dictionary> hits = query_bullet(factory, state, volley, bullet, Vector2());
	for (int64_t k = 0; k < hits.size(); ++k) {
		const Dictionary hit = hits[k];
		o.target_id = (uint64_t)(int64_t)hit["collider_id"];
		Object *target = o.target_id != 0 ? ObjectDB::get_instance(ObjectID(o.target_id)) : nullptr;
		o.target = hit[rid_key];
		if (target == nullptr || !volley.is_reported_target(target, o.target)) {
			continue; // (no instance: another volley's bullets)
		}
		o.target_shape = (int)hit[shape_key];
		o.is_area = Object::cast_to<Area2D>(target) != nullptr;
		const Vector2 motion = o.is_area ? Vector2() : step_motion(o.target, o.target_id);
		if (motion == Vector2() || (!last_painted && touched(factory, state, volley, bullet, o.target, o.target_shape, motion))) {
			r_found.push_back(o);
		}
	}
	o.is_area = false;
	const size_t first = r_found.size();
	const Vector2 &at = volley.all_cached_shape_transforms[(size_t)bullet].columns[2];
	for (const MovedShape &m : moved) {
		if (pieces.size() > 1 && std::any_of(r_found.begin() + (ptrdiff_t)first, r_found.end(), [&m](const Overlap &f) { return f.target == m.body && f.target_shape == m.shape; })) {
			continue; // (it reaches over two of the pieces)
		}
		if (m.box.reaches((double)at.x + m.motion.x, (double)at.y + m.motion.y, (double)volley.shape_reach + 1.0) && touched(factory, state, volley, bullet, m.body, m.shape, m.motion)) {
			o.target = m.body;
			o.target_id = m.body_id;
			o.target_shape = m.shape;
			r_found.push_back(o);
		}
	}
}

void CollisionCull2D::drop_parted(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state) {
	// Godot reports an overlap once, however long it lasts: a known one stays
	// known until Godot found it too, or it ended.
	known.erase(std::remove_if(known.begin(), known.end(), [&](const Overlap &o) {
		if (!is_same_life(o)) {
			return true;
		}
		// (Its body may be gone by now: only a node knows whether it has one.)
		const PhysicsBody2D *body = Object::cast_to<PhysicsBody2D>(ObjectDB::get_instance(ObjectID(o.target_id)));
		const Vector2 motion = body != nullptr && body->get_rid() == o.target ? step_motion(o.target, o.target_id) : Vector2();
		return !touched(factory, state, *o.volley, o.bullet, o.target, o.target_shape, motion);
	}),
			known.end());
}

bool CollisionCull2D::is_same_life(const Overlap &o) {
	return ObjectDB::get_instance(ObjectID(o.volley_id)) == o.volley && o.volley->volley_generation == o.life && o.volley->all_bullets_enabled_set.contains(o.bullet);
}

bool CollisionCull2D::has_reported(const BulletVolley2D &volley, int bullet, uint64_t target_id) const {
	return std::any_of(known.begin(), known.end(), [&](const Overlap &o) { return o.volley == &volley && o.life == volley.volley_generation && o.bullet == bullet && o.target_id == target_id; });
}

bool CollisionCull2D::forget_known(const BulletVolley2D &volley, int bullet, const RID &target, int target_shape) {
	for (size_t i = 0; i < known.size(); ++i) {
		const Overlap &o = known[i];
		if (o.volley == &volley && o.life == volley.volley_generation && o.bullet == bullet && o.target == target && o.target_shape == target_shape && o.volley_id == volley.get_instance_id()) {
			known[i] = known.back();
			known.pop_back();
			return true;
		}
	}
	return false;
}

void CollisionCull2D::begin_sweep(BulletFactory2D &factory) {
	const bool some_sleep = may_sleep();
	holding = reports_held && some_sleep;
	if (holding) {
		running = true; // (new bullets sleep before their first sweep)
		measured_ahead = false;
		last_switches = switches_noted;
		asleep_noted = 0;
		switches_noted = 0;
		for (Group &g : groups) {
			g.measured = false;
			g.bounds = Bounds();
			g.reach = 0.0f;
		}
		return;
	}
	const int live = factory.collision_culling ? live_bullets(factory) : 0;
	// (Nothing may fall asleep either while Godot holds its reports back.)
	const bool wanted = factory.collision_culling && !reports_held && live > 0 && live >= factory.collision_culling_min_bullets && factory.physics_space.is_valid();
	running = wanted && (always || pays());
	last_switches = switches_noted;
	asleep_noted = 0;
	switches_noted = 0;
	if (!running) {
		if (some_sleep) {
			wake_all(factory);
		}
		groups.clear();
		last_usec = 0;
		last_queries = 0;
		last_found = 0;
		last_painted = false;
		work = 0;
		measured_ahead = false;
		return;
	}
	if (!measured_ahead || space != factory.physics_space || !covers_every_bullet()) {
		measure_groups(factory);
	}
	measured_ahead = false; // (another sweep of this frame measures its own)
	const uint64_t now = Engine::get_singleton()->get_physics_frames();
	for (Group &g : groups) {
		g.frame = now;
		g.bounds = Bounds();
		g.reach = 0.0f;
	}
}

bool CollisionCull2D::something_in(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const Vector2 &center, const Vector2 &half, bool in_pieces, int budget) {
	if (queries >= budget) {
		return true;
	}
	BulletCrowd2D &crowd = factory.bullet_crowd();
	if (!crowd.fits(Rect2(center - half, half * (real_t)2.0))) {
		if (!in_pieces || half.x * (real_t)2.0 <= (real_t)MIN_PIECE) {
			return true;
		}
		const Vector2 q = half * (real_t)0.5;
		for (int k = 0; k < 4; ++k) {
			if (something_in(factory, state, center + Vector2((k & 1) ? q.x : -q.x, (k >> 1) ? q.y : -q.y), q, true, budget)) {
				return true;
			}
		}
		return false;
	}
	set_box(half);
	query->set_transform(Transform2D(0.0, center));
	++queries;
	if (!crowd.intersect_shape(factory, state, query, 1).is_empty()) {
		return true;
	}
	if (half.x * (real_t)2.0 <= (real_t)TRUSTED_SIDE) {
		return false;
	}
	any_query->set_transform(Transform2D(0.0, center));
	++queries;
	return crowd.intersect_shape(factory, state, any_query, MAX_OTHERS).size() >= MAX_OTHERS;
}

void CollisionCull2D::set_box(const Vector2 &half) {
	if (box_half != half) {
		box_half = half;
		PhysicsServer2D::get_singleton()->shape_set_data(box_shape, half);
	}
}

bool CollisionCull2D::lay_out(Group &g) {
	// Where the bullets were after the last sweep, one cell wider on every
	// side (a bullet that moved past that is simply not covered).
	float cell = CELL;
	float width = 0.0f;
	float height = 0.0f;
	while (true) {
		g.view.min_x = g.bounds.min_x - cell;
		g.view.min_y = g.bounds.min_y - cell;
		width = std::ceil((g.bounds.max_x - g.bounds.min_x) / cell) + 2.0f;
		height = std::ceil((g.bounds.max_y - g.bounds.min_y) / cell) + 2.0f;
		if (width <= (float)MAX_SIDE && height <= (float)MAX_SIDE) {
			break;
		}
		cell *= 2.0f;
		if (!std::isfinite(cell) || !std::isfinite(width) || !std::isfinite(height)) {
			return false;
		}
	}
	const int w = (int)width;
	const int h = (int)height;
	g.view.inv_cell = 1.0f / cell;
	g.view.width = width;
	g.view.height = height;
	g.view.stride = w;
	g.view.max_reach = g.reach;
	g.marked.assign((size_t)w * (size_t)h, 0);
	g.near.clear();
	g.frame = Engine::get_singleton()->get_physics_frames();
	g.map_mask = g.mask;
	return true;
}

void CollisionCull2D::measure(BulletFactory2D &factory, Group *maps, int count, int budget) {
	for (int i = 0; i < count; ++i) {
		maps[i].measured = false;
	}
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	PhysicsDirectSpaceState2D *state = server->space_get_direct_state(space);
	if (state == nullptr) {
		return; // the space is stepping: no map, everything stays awake
	}
	bool targets = false; // a mask of 0 hits nothing: every cell is clear
	for (int i = 0; i < count; ++i) {
		maps[i].measured = lay_out(maps[i]);
		targets = targets || (maps[i].measured && maps[i].map_mask != 0);
	}
	if (!targets) {
		return;
	}
	if (!box_shape.is_valid()) {
		box_shape = server->rectangle_shape_create();
	}
	if (query.is_null()) {
		for (Ref<PhysicsShapeQueryParameters2D> *q : { &query, &any_query, &count_query, &find_queries[0], &find_queries[1] }) {
			q->instantiate();
			(*q)->set_collide_with_areas(q != &find_queries[0]);
			(*q)->set_collide_with_bodies(q != &find_queries[1]);
			(*q)->set_shape_rid(box_shape);
		}
		any_query->set_collision_mask(UINT32_MAX);
		count_query->set_collision_mask(UINT32_MAX);
	}
	for (int i = 0; looking && i < count; ++i) {
		maps[i].near.assign(maps[i].marked.size(), 0);
	}
	last_painted = paint(factory, state, maps, count);
	for (int i = 0; i < count; ++i) {
		if (!maps[i].measured || maps[i].map_mask == 0) {
			continue;
		}
		if (!last_painted) {
			ask(factory, state, maps[i], budget);
			if (looking) {
				maps[i].near = maps[i].marked; // (it does not ask how near)
			}
		}
		maps[i].any_near = std::any_of(maps[i].near.begin(), maps[i].near.end(), [](uint8_t cell) { return cell != 0; });
		if (verify) {
			check(factory, state, maps[i]);
		}
	}
}

bool CollisionCull2D::paint(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group *maps, int count) {
	if (paint_rest > 0) {
		return false;
	}
	// The box around every map, as far out as something still marks a cell.
	Bounds all;
	uint32_t mask = 0;
	for (int i = 0; i < count; ++i) {
		const Group &g = maps[i];
		if (g.measured && g.map_mask != 0) {
			mask |= g.map_mask;
			const float pad = (float)paint_pad(g, factory.collision_culling_margin);
			all.add(g.view.min_x - pad, g.view.min_y - pad);
			all.add(g.view.min_x + g.view.width / g.view.inv_cell + pad, g.view.min_y + g.view.height / g.view.inv_cell + pad);
		}
	}
	// Few enough awake bullets in each piece that a query sees past them.
	BulletCrowd2D &crowd = factory.bullet_crowd();
	pieces.clear();
	pieces.push_back(Rect2(all.min_x, all.min_y, all.max_x - all.min_x, all.max_y - all.min_y));
	for (size_t i = 0; i < pieces.size();) {
		if (crowd.fits(pieces[i])) {
			++i;
			continue;
		}
		if ((int)pieces.size() >= MAX_PIECES) {
			return false; // (they may all be asleep a tick later: tried again at once)
		}
		Rect2 half = pieces[i];
		const int axis = half.size.x >= half.size.y ? 0 : 1;
		half.size[axis] *= (real_t)0.5;
		pieces[i] = half;
		half.position[axis] += half.size[axis];
		pieces.push_back(half);
	}
	const TypedArray<RID> awake = crowd.list_awake_areas(factory);
	for (Ref<PhysicsShapeQueryParameters2D> *q : { &count_query, &find_queries[0], &find_queries[1] }) {
		(*q)->set_exclude(awake);
	}
	for (Ref<PhysicsShapeQueryParameters2D> &q : find_queries) {
		q->set_collision_mask(mask);
	}
	int points_left = MAX_POINTS;
	for (const Rect2 &piece : pieces) {
		if (!paint_piece(factory, state, maps, count, piece, points_left)) {
			paint_rest = next_paint_rest;
			next_paint_rest = std::min(next_paint_rest * 2, MAX_PAINT_REST_SWEEPS);
			for (int i = 0; i < count; ++i) {
				std::fill(maps[i].marked.begin(), maps[i].marked.end(), (uint8_t)0);
			}
			moved.clear();
			return false;
		}
	}
	next_paint_rest = PAINT_REST_SWEEPS;
	return true;
}

double CollisionCull2D::paint_pad(const Group &g, double margin) {
	// One px and what float32 may be off by that far out.
	const double far_out = std::max(std::max(std::fabs((double)g.bounds.min_x), std::fabs((double)g.bounds.max_x)), std::max(std::fabs((double)g.bounds.min_y), std::fabs((double)g.bounds.max_y)));
	return (double)g.reach + margin + 1.0 + far_out * 1.0e-6;
}

bool CollisionCull2D::paint_piece(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group *maps, int count, const Rect2 &piece, int &points_left) {
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	const Vector2 half = piece.size * (real_t)0.5;
	if (!half.is_finite()) {
		return false;
	}
	set_box(half);
	const Transform2D at(0.0, piece.position + half);
	for (int areas = 0; areas < 2; ++areas) {
		find_queries[areas]->set_transform(at);
		const TypedArray<Dictionary> hits = state->intersect_shape(find_queries[areas], MAX_FOUND);
		++last_queries;
		work += QUERY_COST + hits.size() * FOUND_COST;
		if (hits.size() >= MAX_FOUND) {
			return false;
		}
		RID rid;
		Transform2D stands;
		uint32_t layer = 0;
		uint64_t body_id = 0;
		Vector2 motion;
		for (int64_t k = 0; k < hits.size(); ++k) {
			const Dictionary hit = hits[k];
			const RID found = hit[rid_key];
			if (found != rid) { // (the shapes of a tile map share one)
				rid = found;
				stands = areas != 0 ? server->area_get_transform(rid) : (Transform2D)server->body_get_state(rid, PhysicsServer2D::BODY_STATE_TRANSFORM);
				layer = areas != 0 ? server->area_get_collision_layer(rid) : server->body_get_collision_layer(rid);
				if (areas == 0 && looking) {
					body_id = (uint64_t)(int64_t)hit["collider_id"];
					motion = step_motion(rid, body_id);
				}
			}
			const int points = footprint.read(server, rid, areas != 0, (int)hit[shape_key], stands);
			work += points / POINTS_PER_COST;
			points_left -= points;
			if (points_left < 0) {
				return false;
			}
			for (int i = 0; i < count; ++i) {
				Group &g = maps[i];
				if (g.measured && (g.map_mask & layer) != 0) {
					ShapeFootprint2D::Grid grid{ g.marked.data(), g.view.stride, (int)g.view.height, (double)g.view.min_x, (double)g.view.min_y, 1.0 / (double)g.view.inv_cell };
					footprint.paint(grid, paint_pad(g, factory.collision_culling_margin));
					if (looking) {
						grid.cells = g.near.data();
						grid.min_x += motion.x; // (the shape, moved back)
						grid.min_y += motion.y;
						footprint.paint(grid, paint_pad(g, 0.0));
					}
				}
			}
			if (motion != Vector2()) {
				moved.push_back({ rid, body_id, (int)hit[shape_key], motion, footprint.get_box() });
			}
		}
		last_found += (int)hits.size();
	}
	// Did the queries see everything? Every shape in the box, on any layer,
	// touches it at least once: with the bullets (no more than SAFE_SHAPES
	// here) they stay under what one query looks at.
	count_query->set_transform(at);
	const int64_t contacts = state->collide_shape(count_query, MAX_CONTACTS).size() / 2;
	++last_queries;
	work += QUERY_COST + contacts * CONTACT_COST;
	return contacts < MAX_CONTACTS;
}

void CollisionCull2D::ask(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group &g, int budget) {
	query->set_collision_mask(g.map_mask);
	const int w = g.view.stride;
	const int h = (int)g.view.height;
	const real_t cell = (real_t)1.0 / (real_t)g.view.inv_cell;
	const real_t margin = (real_t)g.reach + (real_t)factory.collision_culling_margin;
	// Coarse boxes first: an empty one clears all of its cells with one
	// query, one with something in it is asked again in quarters.
	int level = 0;
	while (((w >> level) + 1) * ((h >> level) + 1) > MAX_START_NODES) {
		++level;
	}
	open_nodes.clear();
	for (int y = 0; (y << level) < h; ++y) {
		for (int x = 0; (x << level) < w; ++x) {
			open_nodes.push_back({ x, y });
		}
	}
	queries = 0;
	for (; !open_nodes.empty(); --level) {
		const real_t side = cell * (real_t)(1 << level);
		const Vector2 half = Vector2(side, side) * (real_t)0.5 + Vector2(margin, margin);
		next_nodes.clear();
		for (const Node &node : open_nodes) {
			const Vector2 center((real_t)g.view.min_x + side * ((real_t)node.x + (real_t)0.5), (real_t)g.view.min_y + side * ((real_t)node.y + (real_t)0.5));
			if (!something_in(factory, state, center, half, level == 0, budget)) {
				continue;
			}
			if (level == 0) {
				g.marked[(size_t)node.y * (size_t)w + (size_t)node.x] = 1;
				continue;
			}
			for (int k = 0; k < 4; ++k) {
				const Node child = { node.x * 2 + (k & 1), node.y * 2 + (k >> 1) };
				if ((child.x << (level - 1)) < w && (child.y << (level - 1)) < h) {
					next_nodes.push_back(child);
				}
			}
		}
		open_nodes.swap(next_nodes);
	}
	last_queries += queries;
	work += (int64_t)queries * QUERY_COST;
}

void CollisionCull2D::check(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const Group &g) {
	const real_t cell = (real_t)1.0 / (real_t)g.view.inv_cell;
	const real_t reach = cell * (real_t)0.5 + (real_t)g.reach + (real_t)factory.collision_culling_margin;
	query->set_collision_mask(g.map_mask);
	set_box(Vector2(reach, reach));
	for (size_t i = 0; i < g.marked.size(); ++i) {
		if (g.marked[i] != 0) {
			continue;
		}
		const Vector2 center((real_t)g.view.min_x + cell * ((real_t)(i % (size_t)g.view.stride) + (real_t)0.5), (real_t)g.view.min_y + cell * ((real_t)(i / (size_t)g.view.stride) + (real_t)0.5));
		query->set_transform(Transform2D(0.0, center));
		const TypedArray<Dictionary> hits = factory.bullet_crowd().intersect_shape(factory, state, query, 1);
		if (!hits.is_empty()) {
			UtilityFunctions::push_error("BulletFactory2D: internal error, collision culling calls the cell around ", center, " clear for mask ", g.map_mask, ": ", hits[0]);
			return;
		}
	}
}

Dictionary CollisionCull2D::get_stats(const BulletFactory2D &factory) const {
	int awake = 0;
	int asleep = 0;
	for (int index : factory.volley_set.get_active_indexes()) {
		if (index >= 0 && index < (int)factory.all_volleys.size() && factory.all_volleys[index] != nullptr) {
			const BulletVolley2D *volley = factory.all_volleys[index];
			asleep += volley->shapes_asleep;
			awake += volley->active_bullets_counter - volley->shapes_asleep;
		}
	}
	int cells = 0;
	int marked = 0;
	Array maps;
	for (const Group &g : groups) {
		const int marked_here = (int)std::count(g.marked.begin(), g.marked.end(), (uint8_t)1);
		cells += (int)g.marked.size();
		marked += marked_here;
		Dictionary map;
		map["mask"] = (int64_t)g.map_mask;
		map["area"] = Rect2(g.view.min_x, g.view.min_y, g.measured ? g.view.width / g.view.inv_cell : 0.0f, g.measured ? g.view.height / g.view.inv_cell : 0.0f);
		map["cell_size"] = g.measured ? 1.0 / (double)g.view.inv_cell : 0.0;
		map["marked_cells"] = marked_here;
		maps.push_back(map);
	}
	Dictionary out;
	out["running"] = running;
	out["awake"] = awake;
	out["asleep"] = asleep;
	out["maps"] = maps;
	out["cells"] = cells;
	out["marked_cells"] = marked;
	out["queries"] = last_queries;
	out["painted"] = last_painted;
	out["found"] = last_found;
	out["switches"] = last_switches;
	out["resting"] = rest_sweeps > 0;
	out["late_hits"] = last_late;
	out["usec"] = (int64_t)last_usec;
	return out;
}

} // namespace BlastBullets2D
