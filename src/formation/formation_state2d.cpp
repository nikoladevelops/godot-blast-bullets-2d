// The runtime of a BulletFormation2D without its node: who holds which slot,
// where the slots are and how they move, launches and returns. Everything here
// runs inside the factory's sweep or one API call and never runs user code.

#include "formation/formation_state2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

// The free slots for bullets that join together: the lowest one, or the one
// nearest to a bullet. Sorted by x with links over the taken ones, so a slot
// is found by looking only as far aside as the best one so far.
class FreeSlots2D {
	struct Entry {
		Vector2 position;
		int slot;
	};
	std::vector<Entry> entries;
	std::vector<int> left; // the next free entry at or before i - 1 (offset by one)
	std::vector<int> right;
	int remaining = 0;

	static int find(std::vector<int> &links, int i) {
		int root = i;
		while (links[(size_t)root] != root) {
			root = links[(size_t)root];
		}
		while (links[(size_t)i] != root) {
			const int next = links[(size_t)i];
			links[(size_t)i] = root;
			i = next;
		}
		return root;
	}
	int take(int i) {
		left[(size_t)i + 1] = i;
		right[(size_t)i] = i + 1;
		--remaining;
		return entries[(size_t)i].slot;
	}

public:
	FreeSlots2D(const FormationState2D &f, bool by_position) {
		for (int k = 0; k < (int)f.slots.size(); ++k) {
			if (!f.slots[(size_t)k].taken()) {
				entries.push_back({ by_position && k < f.get_placed_count() ? f.slot_position(k) : Vector2(), k });
			}
		}
		if (by_position) {
			std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.position.x < b.position.x; });
		}
		remaining = (int)entries.size();
		left.resize(entries.size() + 1);
		right.resize(entries.size() + 1);
		for (size_t i = 0; i <= entries.size(); ++i) {
			left[i] = (int)i; // left[i + 1] == i + 1: entry i is free
			right[i] = (int)i;
		}
	}

	int take_first() {
		return remaining > 0 ? take(find(right, 0)) : -1;
	}

	int take_nearest(const Vector2 &to) {
		if (remaining <= 0) {
			return -1;
		}
		const int n = (int)entries.size();
		const int at = (int)(std::lower_bound(entries.begin(), entries.end(), (double)to.x, [](const Entry &e, double x) { return (double)e.position.x < x; }) - entries.begin());
		int up = find(right, at);
		int down = find(left, at) - 1;
		int best = -1;
		double best_sq = 0.0;
		auto too_far = [&](int i) { // no slot beyond it can be nearer
			const double dx = (double)entries[(size_t)i].position.x - to.x;
			return best >= 0 && dx * dx > best_sq;
		};
		auto consider = [&](int i) {
			const double dx = (double)entries[(size_t)i].position.x - to.x;
			const double dy = (double)entries[(size_t)i].position.y - to.y;
			const double sq = dx * dx + dy * dy;
			// Ties go to the lower slot.
			if (best < 0 || sq < best_sq || (sq == best_sq && entries[(size_t)i].slot < entries[(size_t)best].slot)) {
				best = i;
				best_sq = sq;
			}
		};
		while (up < n || down >= 0) {
			if (up < n) {
				up = too_far(up) ? n : (consider(up), find(right, up + 1));
			}
			if (down >= 0) {
				down = too_far(down) ? -1 : (consider(down), find(left, down) - 1);
			}
		}
		return best >= 0 ? take(best) : -1;
	}
};

// The slots that become free under when_full Launch Oldest: the bullet seated
// longest first, then the ones still flying in, then those that joined now.
class OldestSlots2D {
	std::vector<int> order;
	size_t next = 0;

public:
	explicit OldestSlots2D(const FormationState2D &f) {
		for (int k = 0; k < (int)f.slots.size(); ++k) {
			// A launched bullet left its slot already: launching it frees nothing.
			if (f.slots[(size_t)k].taken() && f.slots[(size_t)k].seat->held()) {
				order.push_back(k);
			}
		}
		std::stable_sort(order.begin(), order.end(), [&f](int a, int b) {
			const FormationSeat2D &x = *f.slots[(size_t)a].seat;
			const FormationSeat2D &y = *f.slots[(size_t)b].seat;
			const bool x_seated = x.phase == FORMATION_PHASE_SEATED;
			const bool y_seated = y.phase == FORMATION_PHASE_SEATED;
			return x_seated != y_seated ? x_seated : x.time > y.time;
		});
	}
	int take() { return next < order.size() ? order[next++] : -1; }
	void add(int slot) { order.push_back(slot); }
};

// The bullet fired first in front (its volley's life, then its index).
bool older(const FormationState2D::Member &a, const FormationState2D::Member &b) {
	return a.volley != b.volley ? a.volley->life_number < b.volley->life_number : a.bullet < b.bullet;
}

} // namespace

// ---- The slot table ----------------------------------------------------------------

void FormationState2D::begin_sync() {
	previous.swap(slots);
	slots.assign((size_t)MAX(capacity(), 0), Member());
	flying.clear();
	waiting.clear();
	occupied = 0;
	seated = 0;
	time_factor = -1.0;
}

void FormationState2D::note_member(BulletVolley2D *volley, uint64_t volley_id, int bullet, FormationSeat2D &seat) {
	Member member;
	member.volley = volley;
	member.seat = &seat;
	member.volley_id = volley_id;
	member.bullet = bullet;
	if (seat.slot >= (int)slots.size()) {
		seat.slot = -1; // slot_count went down
	}
	if (seat.slot >= 0) {
		Member &owner = slots[(size_t)seat.slot];
		if (!owner.taken()) {
			owner = member;
			return;
		}
		// Two bullets name one slot: a frozen one woke after its slot was given
		// away. Whoever held it last keeps it, else the older bullet.
		const Member before_sync = (size_t)seat.slot < previous.size() ? previous[(size_t)seat.slot] : Member();
		auto held_it = [&](const Member &m) { return before_sync.volley_id == m.volley_id && before_sync.bullet == m.bullet; };
		if (held_it(member) || (!held_it(owner) && older(member, owner))) {
			std::swap(owner, member);
		}
		member.seat->slot = -1;
	}
	if (member.seat->phase == FORMATION_PHASE_SEATED) { // its slot went: it flies to the one it gets next
		member.seat->phase = FORMATION_PHASE_FLYING_IN;
		member.seat->time = 0.0f;
	}
	(member.seat->held() ? waiting : flying).push_back(member);
}

void FormationState2D::end_sync() {
	for (const Member &member : slots) {
		if (member.taken()) {
			++occupied;
			seated += member.seat->phase == FORMATION_PHASE_SEATED ? 1 : 0;
		}
	}
	std::sort(waiting.begin(), waiting.end(), older);
	std::sort(flying.begin(), flying.end(), older);
}

// The slots a batch of bullets gets, one call per bullet.
class FormationState2D::SlotFinder {
	FormationState2D &f;
	BulletFactory2D &factory;
	const bool nearest;
	FreeSlots2D free;
	std::unique_ptr<OldestSlots2D> oldest; // only once the formation is full

public:
	SlotFinder(FormationState2D &p_formation, BulletFactory2D &p_factory) :
			f(p_formation), factory(p_factory), nearest(p_formation.settings.slot_choice == FORMATION_SLOT_NEAREST), free(p_formation, nearest) {}

	// -1: the formation is full and keeps its bullets.
	int find(const Vector2 &at) {
		int slot = nearest ? free.take_nearest(at) : free.take_first();
		if (slot < 0 && f.settings.when_full == FORMATION_FULL_LAUNCH_OLDEST) {
			if (oldest == nullptr) {
				oldest.reset(new OldestSlots2D(f));
			}
			slot = oldest->take();
			if (slot >= 0) {
				f.launch_oldest(factory, slot);
			}
		}
		if (oldest != nullptr && slot >= 0) {
			oldest->add(slot); // its new bullet is the youngest
		}
		return slot;
	}
};

void FormationState2D::take_slot(int slot, const Member &member) {
	slots[(size_t)slot] = member;
	member.seat->slot = slot;
	++occupied;
}

void FormationState2D::seat_waiting(BulletFactory2D &factory) {
	if (waiting.empty()) {
		return;
	}
	const std::vector<Member> all = std::move(waiting);
	waiting.clear();
	SlotFinder finder(*this, factory);
	for (const Member &member : all) {
		const int slot = finder.find(member.volley->all_cached_instance_origin[(size_t)member.bullet]);
		if (slot < 0) {
			member.volley->formation_release_bullet(member.bullet);
			continue;
		}
		take_slot(slot, member);
	}
}

int FormationState2D::join(BulletFactory2D &factory, BulletVolley2D &volley, int first_bullet, int last_bullet) {
	SlotFinder finder(*this, factory);
	int joined = 0;
	for (int i = first_bullet; i <= last_bullet; ++i) {
		FormationSeat2D &seat = volley.formation_seats[(size_t)i];
		if (!volley.all_bullets_enabled_set.contains(i) || seat.phase != FORMATION_PHASE_NONE) {
			continue; // frozen or dead, or a member already
		}
		const int slot = finder.find(volley.all_cached_instance_origin[(size_t)i]);
		if (slot < 0) {
			break; // when_full: the rest flies on
		}
		Member member;
		member.volley = &volley;
		member.seat = &seat;
		member.volley_id = volley.get_cached_instance_id();
		member.bullet = i;
		volley.formation_hold_bullet(i, false, settings.hold_life_time);
		take_slot(slot, member);
		++joined;
	}
	return joined;
}

// The bullet in `slot` leaves for good (when_full Launch Oldest).
void FormationState2D::launch_oldest(BulletFactory2D &factory, int slot) {
	const Member member = slots[(size_t)slot];
	bool has_point = false;
	Vector2 point;
	aim_point(factory, FormationAim2D(), has_point, point); // nobody to aim at: outward
	launch_member(member, slot, launch_heading(member, slot, has_point, point));
	if (slots[(size_t)slot].taken()) { // launch_member kept it for the way back
		slots[(size_t)slot] = Member();
		member.seat->slot = -1;
		--occupied;
	}
}

int FormationState2D::room() const {
	int count = free_slots();
	if (settings.when_full == FORMATION_FULL_LAUNCH_OLDEST) {
		for (const Member &member : slots) {
			count += member.taken() && member.seat->held() ? 1 : 0;
		}
	}
	return count;
}

void FormationState2D::note_fill() {
	const bool full = capacity() > 0 && seated == capacity();
	filled_due = filled_due || (full && !was_full);
	was_full = full;
	const bool taken = occupied > 0;
	emptied_due = emptied_due || (was_occupied && !taken);
	was_occupied = taken;
}

// ---- Moving the slots --------------------------------------------------------------

void FormationState2D::refresh_places() {
	if (layout_dirty || get_placed_count() != capacity()) {
		place_slots();
	}
}

void FormationState2D::start(const Pose &pose) {
	now = Frame();
	now.center = pose.center;
	now.node_angle = settings.follow_rotation ? pose.angle : 0.0;
	trail.start(pose.center, forward());
	before = now;
	started = true;
	place_slots();
}

void FormationState2D::advance(const Pose *pose, double delta) {
	if (!started) {
		if (pose != nullptr) {
			start(*pose);
		}
		return;
	}
	before = now;
	jumped = jump_noted && pose != nullptr;
	if (pose != nullptr) {
		jump_noted = false;
		if (settings.follow_smoothing_sec > 0.0 && !jumped) {
			const real_t share = (real_t)(1.0 - std::exp(-delta / settings.follow_smoothing_sec));
			const Vector2 center = now.center + (pose->center - now.center) * share;
			now.center = center.is_finite() ? center : pose->center;
		} else {
			now.center = pose->center;
		}
		now.node_angle = settings.follow_rotation ? pose->angle : 0.0;
	}
	now.phase = wrap_angle_pi2d(now.phase + Math::deg_to_rad(settings.orbit_speed_degrees) * delta);
	now.pulse_clock = std::fmod(now.pulse_clock + delta, settings.pulse_period_sec);
	if (settings.layout == FORMATION_LAYOUT_TRAIL) {
		if (placed_layout != FORMATION_LAYOUT_TRAIL) { // switched to it: the path starts here
			trail.start(before.center, forward());
			before.trail = 0.0;
		}
		const double grain = MAX(settings.spacing / 16.0, 0.5);
		trail.move_to(now.center, grain, settings.spacing * (settings.slot_count + 1));
		now.trail = trail.head_distance();
	}
	place_slots();
}

// Turns a spot into its place at one moment (sines once per frame).
struct FormationState2D::Placer {
	Vector2 anchor;
	double node_cos, node_sin, phase_cos, phase_sin, size;

	Placer(const FormationSettings2D &s, const Frame &frame) :
			node_cos(std::cos(frame.node_angle)), node_sin(std::sin(frame.node_angle)), phase_cos(std::cos(frame.phase)), phase_sin(std::sin(frame.phase)), size(1.0) {
		if (s.pulse_amount > 0.0) {
			size += s.pulse_amount * std::sin(Math::TAU * frame.pulse_clock / s.pulse_period_sec);
		}
		anchor = frame.center + turned(s.slots_offset.x, s.slots_offset.y);
		if (!anchor.is_finite()) {
			anchor = frame.center;
		}
	}
	Vector2 turned(double x, double y) const {
		return Vector2((real_t)(x * node_cos - y * node_sin), (real_t)(x * node_sin + y * node_cos));
	}
	Vector2 place(const FormationSpot2D &spot) const {
		const double sine = spot.reversed ? -phase_sin : phase_sin;
		const double x = spot.local.x * size;
		const double y = spot.local.y * size;
		const Vector2 at = anchor + turned(x * phase_cos - y * sine, x * sine + y * phase_cos);
		return at.is_finite() ? at : anchor; // settings whose product leaves float32
	}
};

void FormationState2D::place_slots() {
	const int count = MAX(capacity(), 0);
	if (layout_dirty || (int)spots.size() != count) {
		formation_layout2d(settings, count, spots);
		closed_count = -1;
		layout_dirty = false;
	}
	const bool closed = settings.close_ranks && occupied > 0 && (int)slots.size() == count;
	if (closed && closed_count != occupied) {
		formation_layout2d(settings, occupied, closed_spots);
		closed_count = occupied;
	}
	places.resize((size_t)count);
	const bool on_trail = settings.layout == FORMATION_LAYOUT_TRAIL;
	if (on_trail) {
		trail.place(before.trail, settings.spacing, count, trail_before);
		trail.place(now.trail, settings.spacing, count, trail_now);
	}
	const Placer was(settings, before);
	const Placer is(settings, now);
	anchor = is.anchor;
	placed_layout = settings.layout;
	int rank = 0;
	for (int k = 0; k < count; ++k) {
		const bool ranked = closed && slots[(size_t)k].taken();
		const int at = ranked ? rank++ : k;
		Place &place = places[(size_t)k];
		if (on_trail) {
			place.before = trail_before[(size_t)at];
			place.now = trail_now[(size_t)at];
			if (!place.now.is_finite() || !place.before.is_finite()) {
				place.before = before.center;
				place.now = now.center;
			}
		} else {
			const FormationSpot2D &spot = ranked ? closed_spots[(size_t)at] : spots[(size_t)at];
			place.before = was.place(spot);
			place.now = is.place(spot);
		}
	}
	for (int k = 0; k < count; ++k) {
		places[(size_t)k].facing = face_of(k);
	}
}

Vector2 FormationState2D::forward() const {
	return Vector2((real_t)std::cos(now.node_angle), (real_t)std::sin(now.node_angle));
}

Vector2 FormationState2D::outward_of(int slot) const {
	const Vector2 out = safe_normalized2d(slot_position(slot) - anchor);
	return out == Vector2() ? forward() : out;
}

// The way a slot goes: around the center while the formation turns, else with
// it; (0, 0) at rest.
Vector2 FormationState2D::travel_of(int slot) const {
	const Vector2 shift = slot_shift(slot);
	const Vector2 center_shift = now.center - before.center;
	const Vector2 own = settings.layout == FORMATION_LAYOUT_TRAIL ? shift : shift - center_shift;
	const real_t least = (real_t)1e-6;
	if (own.x * own.x + own.y * own.y > least) {
		return safe_normalized2d(own);
	}
	return center_shift.x * center_shift.x + center_shift.y * center_shift.y > least ? safe_normalized2d(center_shift) : Vector2();
}

Vector2 FormationState2D::face_of(int slot) const {
	switch (settings.facing) {
		case FORMATION_FACE_OUTWARD:
			return outward_of(slot);
		case FORMATION_FACE_INWARD:
			return -outward_of(slot);
		case FORMATION_FACE_TRAVEL:
			return travel_of(slot);
		case FORMATION_FACE_FORWARD:
			return forward();
		default:
			return Vector2();
	}
}

// ---- Launches ----------------------------------------------------------------------

// The point a launch aims at (r_has_point false: the setting is a direction).
// False: nobody to aim at, so nothing launches.
bool FormationState2D::aim_point(BulletFactory2D &factory, const FormationAim2D &aim, bool &r_has_point, Vector2 &r_point) const {
	r_has_point = false;
	if (aim.kind == FormationAim2D::POINT) {
		r_has_point = true;
		r_point = aim.point;
		return true;
	}
	const Ref<World2D> world = factory.get_world_2d();
	if (aim.kind == FormationAim2D::NODE) {
		Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(aim.node_id)));
		r_has_point = node != nullptr && target_node_present2d(node, world.ptr(), r_point);
		return r_has_point;
	}
	if (settings.launch_aim != FORMATION_LAUNCH_AT_TARGET) {
		return true;
	}
	SceneTree *tree = factory.get_tree();
	if (tree == nullptr || settings.launch_target_group.is_empty()) {
		return false;
	}
	Node *self = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(node_id)));
	double best = 0.0;
	const TypedArray<Node> members = tree->get_nodes_in_group(settings.launch_target_group);
	for (int64_t i = 0; i < members.size(); ++i) {
		Node2D *node = Object::cast_to<Node2D>(members[i]);
		Vector2 position;
		// Never the formation or what carries it (a boss in its own target group).
		if (node == nullptr || !target_node_usable2d(node, world.ptr(), position) || (self != nullptr && (node == self || node->is_ancestor_of(self)))) {
			continue;
		}
		const double distance = std::hypot((double)position.x - now.center.x, (double)position.y - now.center.y);
		if (!r_has_point || distance < best) {
			r_has_point = true;
			best = distance;
			r_point = position;
		}
	}
	return r_has_point;
}

Vector2 FormationState2D::launch_heading(const Member &member, int slot, bool has_point, const Vector2 &point) const {
	Vector2 heading;
	if (has_point) {
		heading = safe_normalized2d(point - member.volley->all_cached_instance_origin[(size_t)member.bullet]);
	} else if (settings.launch_aim == FORMATION_LAUNCH_FORWARD) {
		heading = forward();
	} else if (settings.launch_aim == FORMATION_LAUNCH_TRAVEL) {
		heading = slot < get_placed_count() ? travel_of(slot) : Vector2();
	} else if (settings.launch_aim == FORMATION_LAUNCH_KEEP) {
		heading = safe_normalized2d(member.volley->all_cached_direction[(size_t)member.bullet]);
	}
	if (heading != Vector2()) {
		return heading;
	}
	// Outward, or nothing to go by (at rest, right on the point).
	return slot < get_placed_count() ? outward_of(slot) : forward();
}

void FormationState2D::launch_member(const Member &member, int slot, const Vector2 &heading) {
	const bool keeps_slot = settings.returns_by_itself() && settings.reserve_slots && (settings.max_returns == 0 || member.seat->returns < settings.max_returns);
	seated -= member.seat->phase == FORMATION_PHASE_SEATED ? 1 : 0;
	member.volley->formation_launch_bullet(member.bullet, heading, settings);
	member.volley->formation_note(member.bullet, slot, true, false);
	if (!keeps_slot) {
		member.seat->slot = -1;
		flying.push_back(member);
		slots[(size_t)slot] = Member();
		--occupied;
	}
}

int FormationState2D::launch_now(BulletFactory2D &factory, int count, const FormationAim2D &aim, int only_slot) {
	bool has_point = false;
	Vector2 point;
	if (count == 0 || !aim_point(factory, aim, has_point, point)) {
		return 0;
	}
	std::vector<std::pair<double, int>> order; // key, slot
	for (int k = 0; k < (int)slots.size() && k < get_placed_count(); ++k) {
		const Member &member = slots[(size_t)k];
		if (!member.taken() || member.seat->phase != FORMATION_PHASE_SEATED || (only_slot >= 0 && k != only_slot) || (double)member.seat->time + FORMATION_TIMER_SLACK < settings.launch_min_hold_sec) {
			continue;
		}
		double key = 0.0; // Slot: the slots in order
		if (settings.launch_order == FORMATION_ORDER_OLDEST) {
			key = -(double)member.seat->time;
		} else if (settings.launch_order == FORMATION_ORDER_NEAREST) {
			// Without a point: the slot turned most toward the way ahead.
			const Vector2 &at = slot_position(k);
			const Vector2 ahead = forward();
			key = has_point ? std::hypot((double)at.x - point.x, (double)at.y - point.y) : -((double)(at.x - now.center.x) * ahead.x + (double)(at.y - now.center.y) * ahead.y);
		}
		order.push_back({ key, k });
	}
	std::sort(order.begin(), order.end());
	const int launched = MIN(count, (int)order.size());
	for (int n = 0; n < launched; ++n) {
		const int slot = order[(size_t)n].second;
		const Member member = slots[(size_t)slot];
		launch_member(member, slot, launch_heading(member, slot, has_point, point));
	}
	return launched;
}

int FormationState2D::launch(BulletFactory2D &factory, int count, const FormationAim2D &aim, int only_slot) {
	const int wanted = count > 0 ? count : INT32_MAX;
	if (only_slot >= 0 || settings.launch_interval_sec <= 0.0) {
		return launch_now(factory, wanted, aim, only_slot);
	}
	// One at a time: the first goes now, the rest from run_launches.
	const int first = launch_now(factory, 1, aim, -1);
	if (first == 0) {
		return 0;
	}
	int ready = 0;
	for (const Member &member : slots) {
		ready += member.taken() && member.seat->phase == FORMATION_PHASE_SEATED && (double)member.seat->time + FORMATION_TIMER_SLACK >= settings.launch_min_hold_sec ? 1 : 0;
	}
	pending_launches = MIN(wanted - first, ready);
	pending_aim = aim;
	interval_clock = 0.0;
	return first + pending_launches;
}

int FormationState2D::recall() {
	pending_launches = 0;
	int recalled = 0;
	auto call_back = [&](const Member &member) {
		if (member.taken() && member.seat->phase == FORMATION_PHASE_LAUNCHED) {
			member.volley->formation_hold_bullet(member.bullet, true, settings.hold_life_time);
			++recalled;
			return true;
		}
		return false;
	};
	for (const Member &member : slots) {
		call_back(member);
	}
	for (const Member &member : flying) {
		if (call_back(member)) {
			waiting.push_back(member);
		}
	}
	flying.clear();
	return recalled;
}

void FormationState2D::run_launches(BulletFactory2D &factory, double delta) {
	if (pending_launches > 0) {
		interval_clock += delta;
		while (pending_launches > 0 && (settings.launch_interval_sec <= 0.0 || interval_clock + FORMATION_TIMER_SLACK >= settings.launch_interval_sec)) {
			interval_clock -= settings.launch_interval_sec;
			if (launch_now(factory, 1, pending_aim, -1) == 0) {
				pending_launches = 0; // nobody left to launch, or to aim at
				break;
			}
			--pending_launches;
		}
	}
	if (settings.auto_launch == FORMATION_AUTO_LAUNCH_OFF) {
		auto_clock = 0.0;
		return;
	}
	const bool counting = settings.auto_launch == FORMATION_AUTO_LAUNCH_INTERVAL || (capacity() > 0 && seated == capacity());
	if (!counting) {
		auto_clock = 0.0;
		return;
	}
	auto_clock += delta;
	if (auto_clock + FORMATION_TIMER_SLACK < settings.auto_launch_interval_sec || pending_launches > 0) {
		return;
	}
	if (launch(factory, settings.auto_launch_count, FormationAim2D()) == 0) {
		auto_clock = settings.auto_launch_interval_sec; // ready: goes with the first bullet or target there is
		return;
	}
	// The rest of a step counts toward the next one; a hitch fires once.
	auto_clock = MAX(auto_clock - settings.auto_launch_interval_sec, 0.0);
	if (auto_clock >= settings.auto_launch_interval_sec) {
		auto_clock = 0.0;
	}
}

} // namespace BlastBullets2D
