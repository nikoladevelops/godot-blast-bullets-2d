#include "factory/collision_cull2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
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
} // namespace

CollisionCull2D::~CollisionCull2D() {
	if (box_shape.is_valid() && PhysicsServer2D::get_singleton() != nullptr) {
		PhysicsServer2D::get_singleton()->free_rid(box_shape);
	}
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
	if (++balance_sweeps < BALANCE_SWEEPS) {
		return true;
	}
	const bool worth_it = balance > 0;
	balance = 0;
	balance_sweeps = 0;
	rest_sweeps = worth_it ? 0 : REST_SWEEPS;
	return worth_it;
}

void CollisionCull2D::begin_sweep(BulletFactory2D &factory) {
	const bool some_sleep = may_sleep();
	const int live = factory.collision_culling ? live_bullets(factory) : 0;
	const bool wanted = factory.collision_culling && live > 0 && live >= factory.collision_culling_min_bullets && factory.physics_space.is_valid();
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
		return;
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	space = factory.physics_space; // (its volleys move along to another world)
	last_queries = 0;
	last_found = 0;
	work = 0;
	paint_rest = std::max(paint_rest - 1, 0);
	// A mask no bullet used in the last sweep needs no map.
	groups.erase(std::remove_if(groups.begin(), groups.end(), [](const Group &g) { return g.bounds.empty(); }), groups.end());
	measure(factory, groups.data(), (int)groups.size(), MAX_QUERIES);
	for (Group &g : groups) {
		g.bounds = Bounds();
		g.reach = 0.0f;
	}
	last_usec = Time::get_singleton()->get_ticks_usec() - started;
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
	last_painted = paint(factory, state, maps, count);
	for (int i = 0; i < count; ++i) {
		if (!maps[i].measured || maps[i].map_mask == 0) {
			continue;
		}
		if (!last_painted) {
			ask(factory, state, maps[i], budget);
		}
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
			const float pad = (float)paint_pad(factory, g);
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
			return false;
		}
	}
	next_paint_rest = PAINT_REST_SWEEPS;
	return true;
}

double CollisionCull2D::paint_pad(const BulletFactory2D &factory, const Group &g) {
	// One px and what float32 may be off by that far out.
	const double far_out = std::max(std::max(std::fabs((double)g.bounds.min_x), std::fabs((double)g.bounds.max_x)), std::max(std::fabs((double)g.bounds.min_y), std::fabs((double)g.bounds.max_y)));
	return (double)g.reach + factory.collision_culling_margin + 1.0 + far_out * 1.0e-6;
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
		for (int64_t k = 0; k < hits.size(); ++k) {
			const Dictionary hit = hits[k];
			const RID found = hit[rid_key];
			if (found != rid) { // (the shapes of a tile map share one)
				rid = found;
				stands = areas != 0 ? server->area_get_transform(rid) : (Transform2D)server->body_get_state(rid, PhysicsServer2D::BODY_STATE_TRANSFORM);
				layer = areas != 0 ? server->area_get_collision_layer(rid) : server->body_get_collision_layer(rid);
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
					footprint.paint({ g.marked.data(), g.view.stride, (int)g.view.height, (double)g.view.min_x, (double)g.view.min_y, 1.0 / (double)g.view.inv_cell }, paint_pad(factory, g));
				}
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
	out["usec"] = (int64_t)last_usec;
	return out;
}

} // namespace BlastBullets2D
