#include "factory/collision_cull2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/time.hpp>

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
	const int budget = std::min(volley.amount_bullets / QUERY_COST, MAX_QUERIES);
	if (budget < 4 || bounds.empty()) {
		return reach <= swept.max_reach ? swept : View();
	}
	newborn.mask = volley.get_shape_mask();
	newborn.bounds = bounds;
	newborn.reach = reach;
	space = factory.physics_space;
	measure(factory, newborn, budget);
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
	balance += asleep_noted - (int64_t)last_queries * QUERY_COST - (int64_t)switches_noted * SWITCH_COST;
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
		return;
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	space = factory.physics_space; // (its volleys move along to another world)
	last_queries = 0;
	// A mask no bullet used in the last sweep needs no map.
	groups.erase(std::remove_if(groups.begin(), groups.end(), [](const Group &g) { return g.bounds.empty(); }), groups.end());
	for (Group &g : groups) {
		measure(factory, g, MAX_QUERIES);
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
	if (box_half != half) {
		box_half = half;
		PhysicsServer2D::get_singleton()->shape_set_data(box_shape, half);
	}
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

void CollisionCull2D::measure(BulletFactory2D &factory, Group &g, int budget) {
	g.measured = false;
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	PhysicsDirectSpaceState2D *state = server->space_get_direct_state(space);
	if (state == nullptr) {
		return; // the space is stepping: no map, everything stays awake
	}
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
			return;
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
	g.measured = true;
	g.map_mask = g.mask;
	if (g.mask == 0) {
		return; // hits nothing: every cell is clear
	}
	if (!box_shape.is_valid()) {
		box_shape = server->rectangle_shape_create();
	}
	if (query.is_null()) {
		for (Ref<PhysicsShapeQueryParameters2D> *q : { &query, &any_query }) {
			q->instantiate();
			(*q)->set_collide_with_areas(true);
			(*q)->set_collide_with_bodies(true);
			(*q)->set_shape_rid(box_shape);
		}
		any_query->set_collision_mask(UINT32_MAX);
	}
	query->set_collision_mask(g.mask);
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
		const real_t side = (real_t)cell * (real_t)(1 << level);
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
	out["switches"] = last_switches;
	out["resting"] = rest_sweeps > 0;
	out["usec"] = (int64_t)last_usec;
	return out;
}

} // namespace BlastBullets2D
