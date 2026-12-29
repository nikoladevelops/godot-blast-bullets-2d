#pragma once

#include "combat/bullet_status2d.hpp"

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// One status somebody has.
struct ActiveStatus2D {
	Ref<BulletStatus2D> status;
	int stacks = 1;
	double strength = 1.0; // what multiplies its damage (whoever gave it)
	double age_sec = 0.0;
	double lasts_sec = 0.0; // 0: until something ends it
	double damage_paid_sec = 0.0; // up to when its damage is dealt
	double grown = 0.0; // how far it has spread, 0..1
	bool is_over = false; // it only fades
	bool is_new = true; // no tick yet
	bool announced = true; // false until status_started / bullet_status_started fires
	uint64_t source_id = 0; // who gave it
	uint64_t token = 0; // unique per STARTED addition
	float seed = 0.0f;
	float clock = 0.0f; // of its picture

	bool ends() const { return lasts_sec > 0.0; }
};

// The statuses of one target, bullet or thing, as plain data: what they add up
// to, when they hurt, when they end. Runs no user code; whoever owns it drops
// what `advance` and `add` hand back under a guard (a status may hold the last
// Ref of a script).
class StatusStack2D {
public:
	struct Damage {
		Ref<BulletStatus2D> status;
		double amount = 0.0; // below 0: it heals
		uint64_t source_id = 0;
	};
	struct Tick {
		std::vector<Damage> damage;
		std::vector<Ref<BulletStatus2D>> ended; // ran out
		std::vector<Ref<LookBurst2D>> thrown;
		std::vector<Ref<BulletStatus2D>> gone; // no longer seen either

		bool is_empty() const { return damage.empty() && ended.empty() && thrown.empty() && gone.empty(); }
	};
	enum class Added {
		STARTED,
		RENEWED,
	};

	// `duration_sec` below 0: the status's own. `r_ended`: what it put an end
	// to. `r_replaced`: the resource it took the place of. `announced`: false
	// when a started signal is still pending (call mark_announced right before
	// emitting it so an unannounced status never emits ended).
	Added add(const Ref<BulletStatus2D> &status, double duration_sec, double strength, uint64_t source_id, float seed, std::vector<Ref<BulletStatus2D>> &r_ended, Ref<BulletStatus2D> &r_replaced, bool announced = true);
	bool mark_announced(uint64_t token);
	void advance(double delta, Tick &r_tick);
	// Ends what `is_it` picks: it fades from now on. Returns true if any
	// running status was ended; only announced ones are pushed to `r_ended`.
	template <typename F>
	bool end(const F &is_it, std::vector<Ref<BulletStatus2D>> &r_ended) {
		bool any = false;
		for (ActiveStatus2D &one : active) {
			if (!one.is_over && is_it(*one.status.ptr())) {
				finish(one);
				any = true;
				if (one.announced) {
					r_ended.push_back(one.status);
				}
			}
		}
		return any;
	}
	// All of it, at once.
	std::vector<ActiveStatus2D> take_all() { return std::move(active); }

	bool is_empty() const { return active.empty(); }
	const std::vector<ActiveStatus2D> &all() const { return active; }
	// The running one that is the same thing, null without it.
	const ActiveStatus2D *find(const BulletStatus2D &status) const;
	const ActiveStatus2D *find(const StringName &name) const;
	bool has_any() const; // a running one

	// What they come to.
	double speed_scale() const { return product(&BulletStatus2D::Settings::speed_scale); }
	double fire_rate_scale() const { return product(&BulletStatus2D::Settings::fire_rate_scale); }
	double damage_taken_scale() const { return product(&BulletStatus2D::Settings::damage_taken_scale); }

private:
	std::vector<ActiveStatus2D> active; // the oldest first
	uint64_t next_token = 0;

	static void finish(ActiveStatus2D &one);
	double product(double BulletStatus2D::Settings::*what) const;
};

} // namespace BlastBullets2D
