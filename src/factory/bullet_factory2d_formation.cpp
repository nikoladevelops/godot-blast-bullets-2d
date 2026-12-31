// BulletFactory2D: formations (src/formation/). One pass per sweep, before any
// volley ticks, finds out who holds which slot, moves the slots and launches
// what is due; the volleys then fly their bullets (BulletVolley2D::step_held).
// The signals of the step go out together once every volley has moved.

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "formation/bullet_formation2d.hpp"

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

namespace {

BulletFormation2D *node_of(const FormationState2D &state) {
	return state.alive ? Object::cast_to<BulletFormation2D>(ObjectDB::get_instance(ObjectID(state.node_id))) : nullptr;
}

// The formation's clock runs like its slowest bullet's: held bullets of a
// frozen spawner are not whirled around by a formation that runs on.
void note_member_clock(FormationState2D &state, bool holds, double factor) {
	if (holds && (state.time_factor < 0.0 || factor < state.time_factor)) {
		state.time_factor = factor;
	}
}

} // namespace

bool BulletFactory2D::formation_bind(const std::shared_ptr<FormationState2D> &state) {
	const uint64_t self_id = (uint64_t)get_instance_id();
	if (state->factory_id == self_id) {
		return true;
	}
	BulletFactory2D *old = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(state->factory_id)));
	if (old != nullptr) {
		old->formation_sync(*state);
		if (state->member_count() > 0) {
			return false; // one formation, one factory: its bullets share one clock
		}
		old->formation_unbind(*state);
	}
	state->factory_id = self_id;
	formations.push_back(state);
	return true;
}

void BulletFactory2D::formation_release_members(FormationState2D &state) {
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (volley->formation.get() == &state) {
			volley->formation_release_all();
		}
	}
}

void BulletFactory2D::formation_unbind(FormationState2D &state) {
	formation_release_members(state);
	state.factory_id = 0;
	// The pass drops the entry: it may be walking the list right now.
}

void BulletFactory2D::formation_sync(FormationState2D &state) {
	state.begin_sync();
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (volley->formation.get() == &state) {
			note_member_clock(state, volley->formation_report(), volley_time_factor(*volley));
		}
	}
	state.end_sync();
}

void BulletFactory2D::run_formation_pass(double delta) {
	const uint64_t self_id = (uint64_t)get_instance_id();
	formations.erase(std::remove_if(formations.begin(), formations.end(), [self_id](const std::shared_ptr<FormationState2D> &state) {
		return !state->alive || state->factory_id != self_id;
	}),
			formations.end());
	if (formations.empty()) {
		return;
	}
	for (const std::shared_ptr<FormationState2D> &state : formations) {
		state->begin_sync();
	}
	for (const VolleyIterationEntry &entry : iteration_scratch) {
		BulletVolley2D *volley = entry.volley;
		if (volley != nullptr && volley->formation_members > 0 && volley->formation->alive) {
			note_member_clock(*volley->formation, volley->formation_report(), volley_time_factor(*volley));
		}
	}
	for (const std::shared_ptr<FormationState2D> &state : formations) {
		state->end_sync();
		state->seat_waiting(*this);
		FormationState2D::Pose pose;
		const BulletFormation2D *node = node_of(*state);
		// Off (process_mode): its slots stand still where the node is, nobody is
		// launched or fetched back, and it goes on from here when it may again.
		state->running = node == nullptr || node->is_running();
		const bool placed = node != nullptr && node->read_pose(pose);
		const double step = !state->running ? 0.0 : capped_volley_delta(delta, state->time_factor >= 0.0 ? state->time_factor : time_scale);
		state->advance(placed ? &pose : nullptr, step);
		if (state->running && state->is_started()) {
			state->run_launches(*this, step);
		}
		state->note_fill();
	}
}

bool BulletFactory2D::dispatch_formation_events(const bool &alive) {
	// By index: a handler may give a new formation its first bullet, which
	// adds an entry (only the pass removes one).
	for (size_t f = 0; f < formations.size(); ++f) {
		const std::shared_ptr<FormationState2D> state = formations[f];
		if (!state->alive) {
			continue;
		}
		if (!state->events.empty()) {
			formation_sync(*state); // who sits where after this step's moves
			state->note_fill();
		}
		if (BulletFormation2D *node = node_of(*state)) {
			node->refresh_runtime_preview();
		}
		std::vector<FormationEvent2D> events;
		events.swap(state->events);
		for (const FormationEvent2D &event : events) {
			BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(event.volley_id)));
			// An earlier handler took the bullet out (or its volley): nobody is
			// told about a bullet that is gone.
			if (volley == nullptr || !volley->formation_event_current(event)) {
				continue;
			}
			BulletFormation2D *node = node_of(*state);
			if (node == nullptr || node->is_queued_for_deletion()) {
				break;
			}
			note_user_code();
			if (event.launched) {
				node->emit_bullet_launched(volley, event.bullet, event.slot);
			} else {
				node->emit_bullet_seated(volley, event.bullet, event.slot, event.returned);
			}
			if (!sweep_may_continue(alive)) {
				return false;
			}
		}
		for (const bool filled : { true, false }) {
			bool &due = filled ? state->filled_due : state->emptied_due;
			BulletFormation2D *node = node_of(*state);
			if (!due || node == nullptr || node->is_queued_for_deletion()) {
				continue;
			}
			due = false;
			note_user_code();
			node->emit_fill_state(filled);
			if (!sweep_may_continue(alive)) {
				return false;
			}
		}
	}
	return true;
}

} // namespace BlastBullets2D
