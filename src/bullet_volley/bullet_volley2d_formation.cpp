// BulletVolley2D's half of a BulletFormation2D (src/formation/): each bullet's
// seat, what happens to a bullet when it is held, launched and let go, and the
// script API. Who gets which slot and where the slots are is
// FormationState2D's; the flight to a slot and in it is step_formation
// (bullet_volley2d_tick.cpp).

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "formation/bullet_formation2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletVolley2D::formation_enter(const std::shared_ptr<FormationState2D> &state) {
	formation = state;
	if ((int)formation_seats.size() != amount_bullets) {
		formation_seats.assign((size_t)MAX(amount_bullets, 0), FormationSeat2D());
		formation_members = 0;
	}
}

// No Resource and no node in it: dropping it runs no user code.
void BulletVolley2D::formation_drop() {
	formation.reset();
	formation_seats.clear();
	formation_members = 0;
}

void BulletVolley2D::formation_release_all() {
	for (int i = 0; i < (int)formation_seats.size(); ++i) {
		formation_release_bullet(i);
	}
	formation_drop();
}

bool BulletVolley2D::formation_report() {
	bool holds = false;
	const uint64_t volley_id = get_cached_instance_id();
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i >= 0 && i < (int)formation_seats.size() && formation_seats[(size_t)i].phase != FORMATION_PHASE_NONE) {
			holds = holds || formation_seats[(size_t)i].held();
			formation->note_member(this, volley_id, i, formation_seats[(size_t)i]);
		}
	}
	return holds;
}

void BulletVolley2D::formation_hold_bullet(int bullet_index, bool returning, bool hold_life_time) {
	FormationSeat2D &seat = formation_seats[(size_t)bullet_index];
	if (seat.phase == FORMATION_PHASE_NONE) {
		++formation_members;
		seat.returns = 0;
	}
	seat.phase = returning ? FORMATION_PHASE_RETURNING : FORMATION_PHASE_FLYING_IN;
	seat.time = 0.0f;
	seat.traveled = 0.0f;
	escort_release_bullet(bullet_index); // the last one that takes it has it
	take_hold_of_bullet(bullet_index, hold_life_time);
}

void BulletVolley2D::take_hold_of_bullet(int bullet_index, bool hold_life_time) {
	if (bullet_index < (int)all_gravity_velocity.size()) {
		all_gravity_velocity[(size_t)bullet_index] = Vector2(); // it no longer falls
	}
	if (bullet_index < (int)bounce_visual_pending.size()) {
		bounce_visual_pending[(size_t)bullet_index] = 0; // nor turns after a bounce
	}
	if (bullet_index < (int)all_orbiting_data.size()) {
		all_orbiting_data[(size_t)bullet_index].is_locked_orbiting = false;
	}
	// The volley's timer runs for everyone: a held bullet needs its own, which
	// the tick then holds still.
	const bool has_own = !own_life_span.empty() && own_life_span[(size_t)bullet_index] >= 0.0;
	if (hold_life_time && !has_own && !is_life_time_infinite && current_life_time > 0.0) {
		give_bullet_own_life(bullet_index, max_life_time, current_life_time);
	}
}

void BulletVolley2D::formation_release_bullet(int bullet_index) {
	if (bullet_index < 0 || bullet_index >= (int)formation_seats.size() || formation_seats[(size_t)bullet_index].phase == FORMATION_PHASE_NONE) {
		return;
	}
	const bool was_held = formation_seats[(size_t)bullet_index].held();
	formation_seats[(size_t)bullet_index] = FormationSeat2D();
	--formation_members;
	if (was_held) {
		refresh_velocity_if_cached(bullet_index); // direction x speed again
	}
}

void BulletVolley2D::formation_launch_bullet(int bullet_index, const Vector2 &heading, const FormationSettings2D &settings) {
	const size_t i = (size_t)bullet_index;
	FormationSeat2D &seat = formation_seats[i];
	seat.phase = FORMATION_PHASE_LAUNCHED;
	seat.time = 0.0f;
	seat.traveled = 0.0f;
	if (settings.launch_speed > 0.0) {
		const real_t speed = (real_t)settings.launch_speed;
		all_cached_speed[i] = speed;
		if (all_cached_max_speed[i] > 0.0 && all_cached_max_speed[i] < speed) {
			all_cached_max_speed[i] = speed; // the speed setters' rule
		}
	}
	head_bullet_along(bullet_index, heading);
	if (settings.launched_life_time_sec > 0.0) {
		give_bullet_own_life(bullet_index, settings.launched_life_time_sec, settings.launched_life_time_sec);
	}
}

void BulletVolley2D::head_bullet_along(int bullet_index, const Vector2 &heading) {
	const size_t i = (size_t)bullet_index;
	// The way it really flies: what it inherited from a moving spawner is made
	// up for, and a negative speed flies against the direction.
	const real_t speed = all_cached_speed[i];
	const Vector2 own = safe_normalized2d(homing_aim_through_drift(heading, bullet_drift(bullet_index), Math::abs(speed)));
	all_cached_direction[i] = speed < 0.0 ? -own : own;
	refresh_cached_velocity(bullet_index);
	if (!is_rotation_data_active) {
		// TAU: the whole turn at once, without restarting the interpolation.
		rotate_to_target(bullet_index, all_cached_direction[i], (real_t)Math::TAU, false);
	}
}

void BulletVolley2D::formation_note(int bullet_index, int slot, bool launched, bool returned) {
	FormationEvent2D event;
	event.volley_id = get_cached_instance_id();
	event.life = get_life_id();
	event.epoch = collision_epoch_for_bullet(bullet_index);
	event.bullet = bullet_index;
	event.slot = slot;
	event.launched = launched;
	event.returned = returned;
	formation->events.push_back(event);
}

void BulletVolley2D::formation_on_wake(int bullet_index, bool fresh_life) {
	if (formation == nullptr || !formation->alive || formation_seats[(size_t)bullet_index].phase == FORMATION_PHASE_NONE) {
		return;
	}
	if (fresh_life) {
		formation_seats[(size_t)bullet_index].returns = 0; // max_returns counts one life
	}
	if (bullet_factory != nullptr && factory_alive()) {
		bullet_factory->formation_sync(*formation);
	}
}

bool BulletVolley2D::formation_event_current(const FormationEvent2D &event) const {
	return is_active && !is_queued_for_deletion() && get_life_id() == event.life && all_bullets_enabled_set.contains(event.bullet) && collision_epoch_for_bullet(event.bullet) == event.epoch;
}

void BulletVolley2D::formation_on_hit(int bullet_index) {
	if (formation == nullptr || !formation->alive || bullet_index >= (int)formation_seats.size()) {
		return;
	}
	const FormationSettings2D &settings = formation->settings;
	FormationSeat2D &seat = formation_seats[(size_t)bullet_index];
	if (settings.return_on_hit && formation->running && seat.phase == FORMATION_PHASE_LAUNCHED && (settings.max_returns == 0 || seat.returns < settings.max_returns)) {
		formation_hold_bullet(bullet_index, true, settings.hold_life_time);
	}
}

// ---- Script API --------------------------------------------------------------------

BulletFormation2D *BulletVolley2D::get_formation() const {
	if (formation == nullptr || !formation->alive || formation_members <= 0) {
		return nullptr;
	}
	return Object::cast_to<BulletFormation2D>(ObjectDB::get_instance(ObjectID(formation->node_id)));
}

void BulletVolley2D::leave_formation(int bullet_index) {
	if (rejects_formation_call(bullet_index, "leave_formation")) {
		return;
	}
	if (bullet_index != -1) {
		formation_release_bullet(bullet_index);
	}
	if (bullet_index == -1 || formation_members <= 0) {
		formation_release_all();
	}
}

bool BulletVolley2D::rejects_formation_call(int bullet_index, const char *function_name) const {
	return reject_pooled_handle(function_name) || (bullet_index != -1 && !validate_bullet_index(bullet_index, function_name));
}

int BulletVolley2D::bullet_get_formation_slot(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_formation_slot")) {
		return -1;
	}
	return bullet_index < (int)formation_seats.size() ? formation_seats[(size_t)bullet_index].slot : -1;
}

int BulletVolley2D::bullet_get_formation_phase(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_formation_phase")) {
		return FORMATION_PHASE_NONE;
	}
	return bullet_index < (int)formation_seats.size() ? (int)formation_seats[(size_t)bullet_index].phase : (int)FORMATION_PHASE_NONE;
}

} // namespace BlastBullets2D
