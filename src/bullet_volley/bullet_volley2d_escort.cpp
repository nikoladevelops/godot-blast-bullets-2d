// Escorts (BulletEscort2D, src/escort/): bullets of this volley that fly around
// the bullets of another one. Who leads whom, what a bullet is told when it
// joins and leaves, the signals and the script API; the flight itself is
// step_escort (bullet_volley2d_tick.cpp).

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/signal_route2d.hpp"
#include "factory/graze_detector2d.hpp"

using namespace godot;

namespace BlastBullets2D {

BulletVolley2D *BulletVolley2D::escort_leaders() const {
	if (escort_ride == nullptr) {
		return nullptr;
	}
	BulletVolley2D *leaders = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(escort_ride->leaders_id)));
	const bool lives = leaders != nullptr && leaders->is_active && !leaders->is_queued_for_deletion() && leaders->get_life_id() == escort_ride->leaders_life && leaders->bullet_factory == bullet_factory;
	return lives ? leaders : nullptr;
}

int BulletVolley2D::escort_depth() const {
	int depth = 0;
	for (const BulletVolley2D *volley = this; volley != nullptr && volley->escort_ride != nullptr; volley = volley->escort_leaders()) {
		++depth; // escort_attach refuses a way back
	}
	return depth;
}

void BulletVolley2D::escort_drop() {
	if (escort_ride == nullptr) {
		return;
	}
	// The settings' last Ref runs user code: every write comes first.
	const std::unique_ptr<EscortRide2D> dropped = std::move(escort_ride);
	if (bullet_factory != nullptr && factory_alive()) {
		bullet_factory->escort_note_armed(-1);
	}
}

void BulletVolley2D::escort_release_bullet(int bullet_index) {
	if (bullet_index >= 0 && bullet_index < amount_bullets && escort_holds(bullet_index)) {
		escort_ride->seats[(size_t)bullet_index] = EscortSeat2D();
		--escort_ride->members;
		refresh_velocity_if_cached(bullet_index); // direction x speed again
	}
}

void BulletVolley2D::escort_send_off(int bullet_index, const Vector2 &heading) {
	const size_t i = (size_t)bullet_index;
	const Vector2 flown = all_cached_velocity[i];
	escort_release_bullet(bullet_index);
	if (all_cached_speed[i] == (real_t)0.0) {
		// Data without a speed of its own: it keeps the one it had.
		const real_t speed = (real_t)std::hypot((double)flown.x, (double)flown.y);
		all_cached_speed[i] = Math::is_finite(speed) ? speed : (real_t)0.0;
		if (all_cached_max_speed[i] > 0.0 && all_cached_max_speed[i] < all_cached_speed[i]) {
			all_cached_max_speed[i] = all_cached_speed[i]; // the speed setters' rule
		}
	}
	const Vector2 along = heading != Vector2() && heading.is_finite() ? heading : flown;
	head_bullet_along(bullet_index, along != Vector2() ? along : all_cached_direction[i]);
}

void BulletVolley2D::escort_set_out(EscortSeat2D &seat, EscortPhaseId2D phase, int bullet_index) {
	seat.phase = phase;
	seat.time = 0.0f;
	seat.settled = false;
	seat.drift = all_cached_velocity[(size_t)bullet_index];
}

void BulletVolley2D::escort_on_wake(int bullet_index) {
	if (escort_holds(bullet_index)) {
		EscortSeat2D &seat = escort_ride->seats[(size_t)bullet_index];
		if (seat.phase == ESCORT_PHASE_RIDING) {
			seat.phase = ESCORT_PHASE_JOINING; // its leader flew on
		}
		seat.time = 0.0f;
		seat.settled = false;
		seat.drift = Vector2();
	}
}

bool BulletVolley2D::escort_leader_lives(const EscortSeat2D &seat) const {
	const BulletVolley2D *leaders = escort_ride->tick.leaders;
	return leaders != nullptr && seat.leader >= 0 && leaders->all_bullets_enabled_set.contains(seat.leader) && leaders->collision_epoch_for_bullet(seat.leader) == seat.leader_epoch;
}

Vector2 BulletVolley2D::bullet_flight_heading(int bullet_index, const Vector2 &fallback) const {
	const Vector2 heading = safe_normalized2d(all_cached_direction[(size_t)bullet_index]);
	if (heading == Vector2()) {
		return fallback;
	}
	return all_cached_speed[(size_t)bullet_index] < (real_t)0.0 ? -heading : heading;
}

void BulletVolley2D::escort_note(int bullet_index, EscortEventKind2D kind, uint64_t target_id, bool dives) {
	EscortEvent2D event;
	event.epoch = collision_epoch_for_bullet(bullet_index);
	event.target_id = target_id;
	event.bullet = bullet_index;
	event.kind = kind;
	event.dives = dives;
	escort_events.push_back(event);
}

int BulletVolley2D::escort_attach(BulletVolley2D &leaders, const Ref<BulletEscort2D> &escort, const std::vector<int> &leader_of, const PackedVector2Array *places, bool snap) {
	std::unique_ptr<EscortRide2D> ride(new EscortRide2D());
	ride->escort = escort;
	ride->leaders_id = leaders.get_instance_id();
	ride->leaders_life = leaders.get_life_id();
	ride->seats.resize((size_t)amount_bullets);
	ride->advance(0.0);
	if (leaders.led_jumps.empty()) {
		leaders.led_jumps.assign((size_t)leaders.amount_bullets, Vector2());
	}
	ride->jumps_serial = leaders.led_jumps_serial;
	const EscortSettings2D &s = *ride->tick.settings;
	std::vector<int> escorts_of((size_t)leaders.amount_bullets, 0);
	for (int i = 0; i < amount_bullets; ++i) {
		const int leader = leader_of[(size_t)i];
		if (leader < 0 || !all_bullets_enabled_set.contains(i) || !leaders.all_bullets_enabled_set.contains(leader)) {
			continue;
		}
		EscortSeat2D &seat = ride->seats[(size_t)i];
		const Vector2 &origin = all_cached_instance_origin[(size_t)i];
		seat.leader = leader;
		seat.leader_epoch = leaders.collision_epoch_for_bullet(leader);
		seat.number = escorts_of[(size_t)leader]++;
		seat.center = leaders.all_cached_instance_origin[(size_t)leader];
		seat.jumps_seen = leaders.led_jumps[(size_t)leader];
		seat.ahead = s.turn_with_leader ? leaders.bullet_flight_heading(leader, Vector2(1, 0)) : Vector2(1, 0);
		seat.place = places != nullptr ? (*places)[seat.number % (int)places->size()] : turned_back_by2d(origin - seat.center, seat.ahead);
		if (!seat.place.is_finite()) {
			seat.place = Vector2();
		}
		seat.last_goal = seat.center + escort_place2d(ride->tick, seat.place, seat.ahead, seat.number);
		seat.settled = true;
		const bool there = snap || (origin - seat.last_goal).length() < (real_t)0.5;
		seat.phase = there ? ESCORT_PHASE_RIDING : ESCORT_PHASE_JOINING;
		seat.drift = there ? Vector2() : all_cached_velocity[(size_t)i];
		++ride->members;
	}
	const int joined = ride->members;
	const bool holds_life_time = s.hold_life_time;
	// The last one that takes a bullet has it.
	std::unique_ptr<EscortRide2D> old = std::move(escort_ride);
	escort_events.clear();
	if (joined > 0) {
		escort_ride = std::move(ride);
	}
	if (bullet_factory != nullptr && factory_alive()) {
		bullet_factory->escort_note_armed((joined > 0 ? 1 : 0) - (old != nullptr ? 1 : 0));
	}
	const uint64_t self_id = get_instance_id();
	for (int i = 0; i < amount_bullets && joined > 0; ++i) {
		if (escort_holds(i)) {
			formation_release_bullet(i);
			take_hold_of_bullet(i, holds_life_time);
			if (snap) {
				const Vector2 to = escort_ride->seats[(size_t)i].last_goal;
				if (to.is_finite() && to != all_cached_instance_origin[(size_t)i]) {
					teleport_bullet_to(i, to, to - all_cached_instance_origin[(size_t)i]);
					if (!survived_user_code(self_id) || escort_ride == nullptr) {
						return 0; // an attachment heard it
					}
				}
			}
		} else if (old != nullptr && old->seats[(size_t)i].phase != ESCORT_PHASE_NONE) {
			refresh_velocity_if_cached(i);
		}
	}
	old.reset(); // may run user code: nothing of this volley is touched after it
	return joined;
}

bool BulletVolley2D::prepare_escort_tick(double delta) {
	const uint64_t self_id = get_instance_id();
	BulletVolley2D *leaders = escort_leaders();
	if (leaders != nullptr && !leaders->led_jumps.empty() && leaders->led_jumps_serial != escort_ride->jumps_serial) {
		// A leader was teleported: whoever flies around it jumps along.
		escort_ride->jumps_serial = leaders->led_jumps_serial;
		escort_ride->tick.leaders = leaders;
		std::vector<int> &live = tick_active_scratch;
		live.assign(all_bullets_enabled_set.get_active_indexes().begin(), all_bullets_enabled_set.get_active_indexes().end());
		for (const int i : live) {
			if (escort_ride == nullptr || !escort_holds(i) || !all_bullets_enabled_set.contains(i)) {
				continue;
			}
			EscortSeat2D &seat = escort_ride->seats[(size_t)i];
			if (!escort_leader_lives(seat)) {
				continue;
			}
			const Vector2 jump = leaders->led_jumps[(size_t)seat.leader] - seat.jumps_seen;
			seat.jumps_seen += jump;
			const Vector2 to = all_cached_instance_origin[(size_t)i] + jump;
			if (jump == Vector2() || !to.is_finite() || seat.phase == ESCORT_PHASE_HUNTING) {
				continue;
			}
			seat.last_goal += jump;
			seat.center += jump;
			teleport_bullet_to(i, to, jump);
			if (!survived_user_code(self_id)) {
				return false;
			}
			leaders = escort_leaders(); // an attachment heard it
			if (leaders == nullptr) {
				break;
			}
			escort_ride->tick.leaders = leaders;
		}
		if (escort_ride == nullptr) {
			return true;
		}
	}
	escort_ride->advance(delta);
	EscortTick2D &tick = escort_ride->tick;
	tick.leaders = leaders;
	if (tick.settings->hunts() && bullet_factory->graze_lists_usable()) {
		tick.targets = bullet_factory->get_graze_default_detector().list_for_group(tick.settings->hunt_group, *bullet_factory);
		if (tick.targets != nullptr && tick.targets->count() == 0) {
			tick.targets = nullptr;
		}
	}
	return true;
}

bool BulletVolley2D::dispatch_escort_events() {
	const uint64_t self_id = get_instance_id();
	escort_dispatch_scratch.clear();
	escort_dispatch_scratch.swap(escort_events);
	const CachedStringNames2D &names = CachedStringNames2D::get();
	for (size_t k = 0; k < escort_dispatch_scratch.size(); ++k) {
		const EscortEvent2D event = escort_dispatch_scratch[k];
		if (!all_bullets_enabled_set.contains(event.bullet) || collision_epoch_for_bullet(event.bullet) != event.epoch) {
			continue; // an earlier handler took it out
		}
		const auto target = [&event]() { return event.target_id != 0 ? Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(event.target_id))) : nullptr; };
		if (event.dives && homing_take_control_of_texture_rotation && target() != nullptr) {
			bullet_homing_push_front_node2d_target(event.bullet, target());
		}
		Object *emitter = resolve_signal_emitter();
		if (emitter == nullptr) {
			continue; // a silent orphan
		}
		const StringName &signal = event.kind == ESCORT_EVENT_BROKE_AWAY ? names.escort_broke_away : (event.kind == ESCORT_EVENT_RETURNED ? names.escort_returned : names.escort_leader_lost);
		emitter = route_owned_signal2d(emitter, routing_factory(), signal);
		note_user_code();
		if (event.kind == ESCORT_EVENT_BROKE_AWAY) {
			emit_on2d(emitter, signal, this, event.bullet, target());
		} else {
			emit_on2d(emitter, signal, this, event.bullet);
		}
		if (!survived_user_code(self_id)) {
			return false;
		}
		if (is_queued_for_deletion()) {
			break;
		}
	}
	escort_dispatch_scratch.clear();
	if (escort_ride != nullptr && escort_ride->members <= 0) {
		guarded_user_call2d(this, emit_guard, [&]() { escort_drop(); });
	}
	return true;
}

// ---- Script API --------------------------------------------------------------------

bool BulletVolley2D::rejects_escort_call(int bullet_index, const char *function_name) const {
	return reject_pooled_handle(function_name) || (bullet_index != -1 && !validate_bullet_index(bullet_index, function_name));
}

int BulletVolley2D::escort_bullets(const Variant &p_leaders, const Ref<BulletEscort2D> &escort, const PackedInt32Array &leader_bullets, const PackedVector2Array &places) {
	GuardedScope2D drop_guard(this, emit_guard); // the old settings' last Ref runs user code
	const auto refuse = [](const String &why) {
		UtilityFunctions::push_error("escort_bullets: " + why + ", nothing changed.");
		return 0;
	};
	if (reject_pooled_handle("escort_bullets")) {
		return 0;
	}
	BulletVolley2D *leaders = live_object2d<BulletVolley2D>(p_leaders);
	if (leaders == nullptr) {
		return refuse("leaders must be a live BulletVolley2D");
	}
	if (leaders->is_pooled_in_pool || !leaders->is_active) {
		return refuse("leaders has no flying bullet");
	}
	if (bullet_factory == nullptr || !factory_alive() || leaders->bullet_factory != bullet_factory) {
		return refuse("both volleys must belong to the same BulletFactory2D");
	}
	for (const BulletVolley2D *volley = leaders; volley != nullptr; volley = volley->escort_leaders()) {
		if (volley == this) {
			return refuse("the bullets would escort themselves (leaders is this volley, or escorts it)");
		}
	}
	if (!leader_bullets.is_empty() && leader_bullets.size() != amount_bullets) {
		return refuse("leader_bullets needs one entry per bullet of this volley (" + String::num_int64(amount_bullets) + "), or none");
	}
	std::vector<int> leader_of((size_t)amount_bullets, -1);
	if (leader_bullets.is_empty()) {
		// Even shares of the live bullets, in order.
		std::vector<int> mine = all_bullets_enabled_set.get_active_indexes();
		std::vector<int> theirs = leaders->all_bullets_enabled_set.get_active_indexes();
		std::sort(mine.begin(), mine.end());
		std::sort(theirs.begin(), theirs.end());
		for (size_t k = 0; k < mine.size() && !theirs.empty(); ++k) {
			leader_of[(size_t)mine[k]] = theirs[k * theirs.size() / mine.size()];
		}
	}
	for (int i = 0; i < (int)leader_bullets.size(); ++i) {
		const int leader = leader_bullets[i];
		if (leader < -1 || leader >= leaders->amount_bullets) {
			return refuse("leader_bullets[" + String::num_int64(i) + "] is no bullet of leaders (-1 = no leader)");
		}
		leader_of[(size_t)i] = leader;
	}
	for (int i = 0; i < (int)places.size(); ++i) {
		if (!places[i].is_finite()) {
			return refuse("places[" + String::num_int64(i) + "] must be finite");
		}
	}
	Ref<BulletEscort2D> settings = escort;
	if (settings.is_null()) {
		settings.instantiate();
	}
	return escort_attach(*leaders, settings, leader_of, places.is_empty() ? nullptr : &places, false);
}

void BulletVolley2D::leave_escort(int bullet_index) {
	GuardedScope2D drop_guard(this, emit_guard);
	if (rejects_escort_call(bullet_index, "leave_escort") || escort_ride == nullptr) {
		return;
	}
	for (int i = bullet_index == -1 ? 0 : bullet_index; i < (bullet_index == -1 ? amount_bullets : bullet_index + 1); ++i) {
		if (escort_holds(i)) {
			escort_send_off(i, Vector2());
		}
	}
	if (escort_ride->members <= 0) {
		escort_drop();
	}
}

bool BulletVolley2D::bullet_break_off(int bullet_index, const Variant &at) {
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("bullet_break_off") || !validate_bullet_index(bullet_index, "bullet_break_off") || !escort_holds(bullet_index)) {
		return false;
	}
	const Vector2 origin = all_cached_instance_origin[(size_t)bullet_index];
	Vector2 heading = origin - escort_ride->seats[(size_t)bullet_index].center; // outward
	Node2D *node = live_object2d<Node2D>(at);
	if (node != nullptr && node->is_inside_tree()) {
		heading = node->get_global_position() - origin;
	} else if (at.get_type() == Variant::VECTOR2 && ((Vector2)at).is_finite()) {
		heading = (Vector2)at - origin;
	} else if (at.get_type() != Variant::NIL) {
		UtilityFunctions::push_error("bullet_break_off: at must be a Node2D in the scene tree, a finite Vector2 or null (outward), nothing changed.");
		return false;
	}
	escort_send_off(bullet_index, heading);
	if (node != nullptr && homing_take_control_of_texture_rotation && all_bullets_enabled_set.contains(bullet_index)) {
		bullet_homing_push_front_node2d_target(bullet_index, node);
	}
	if (escort_ride->members <= 0) {
		escort_drop();
	}
	return true;
}

bool BulletVolley2D::bullet_return_to_leader(int bullet_index) {
	if (reject_pooled_handle("bullet_return_to_leader") || !validate_bullet_index(bullet_index, "bullet_return_to_leader") || !escort_holds(bullet_index)) {
		return false;
	}
	escort_ride->tick.leaders = escort_leaders();
	EscortSeat2D &seat = escort_ride->seats[(size_t)bullet_index];
	if (!escort_leader_lives(seat)) {
		return false;
	}
	if (seat.phase == ESCORT_PHASE_HUNTING) {
		escort_set_out(seat, ESCORT_PHASE_JOINING, bullet_index);
	}
	return true;
}

BulletVolley2D *BulletVolley2D::get_escorted_volley() const {
	return escort_leaders();
}

Ref<BulletEscort2D> BulletVolley2D::get_escort() const {
	return escort_ride != nullptr ? escort_ride->escort : Ref<BulletEscort2D>();
}

int BulletVolley2D::bullet_get_leader(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_leader") || !escort_holds(bullet_index)) {
		return -1;
	}
	escort_ride->tick.leaders = escort_leaders();
	const EscortSeat2D &seat = escort_ride->seats[(size_t)bullet_index];
	return escort_leader_lives(seat) ? seat.leader : -1;
}

int BulletVolley2D::bullet_get_escort_phase(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_escort_phase") || !escort_holds(bullet_index)) {
		return ESCORT_PHASE_NONE;
	}
	return escort_ride->seats[(size_t)bullet_index].phase;
}

TypedArray<BulletVolley2D> BulletVolley2D::get_escort_volleys() const {
	return is_active && bullet_factory != nullptr && factory_alive() ? bullet_factory->escorts_of(*this) : TypedArray<BulletVolley2D>();
}

} // namespace BlastBullets2D
