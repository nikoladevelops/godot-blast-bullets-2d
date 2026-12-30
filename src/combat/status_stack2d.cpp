#include "combat/status_stack2d.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

void StatusStack2D::finish(ActiveStatus2D &one) {
	one.is_over = true;
	one.age_sec = 0.0; // counts its fading now
}

StatusStack2D::Added StatusStack2D::add(const Ref<BulletStatus2D> &status, double duration_sec, double strength, uint64_t source_id, float seed, std::vector<Ref<BulletStatus2D>> &r_ended, Ref<BulletStatus2D> &r_replaced, bool announced) {
	const BulletStatus2D::Settings &s = status->read();
	end([&](const BulletStatus2D &other) { return !other.is_same_as(**status) && !other.read().status_name.is_empty() && s.ends_statuses.has(String(other.read().status_name)); }, r_ended);

	const double lasts = duration_sec < 0.0 ? s.duration_sec : duration_sec;
	for (ActiveStatus2D &one : active) {
		if (one.is_over || !one.status->is_same_as(**status)) {
			continue;
		}
		if (one.status != status) { // the newer one counts from now on
			std::swap(one.status, r_replaced);
			one.status = status;
		}
		one.strength = std::max(one.strength, strength);
		one.source_id = source_id;
		switch (s.stacking) {
			case BulletStatus2D::STACKING_ADD_TIME:
				one.lasts_sec = one.ends() && lasts > 0.0 ? one.lasts_sec + lasts : 0.0;
				break;
			case BulletStatus2D::STACKING_ADD_STACK:
				one.stacks = std::min(one.stacks + 1, s.max_stacks);
				[[fallthrough]];
			default:
				one.lasts_sec = lasts > 0.0 ? one.age_sec + lasts : 0.0;
		}
		return Added::RENEWED;
	}
	// The same one, still fading: its picture grows on from where it is.
	double grown = 0.0;
	for (size_t i = 0; i < active.size(); ++i) {
		if (active[i].is_over && active[i].status == status) {
			grown = active[i].grown;
			active.erase(active.begin() + (ptrdiff_t)i);
			break;
		}
	}
	ActiveStatus2D made;
	made.status = status;
	made.strength = strength;
	made.lasts_sec = std::max(lasts, 0.0);
	made.grown = grown;
	made.source_id = source_id;
	made.token = ++next_token;
	made.announced = announced;
	made.seed = seed;
	active.push_back(made);
	return Added::STARTED;
}

bool StatusStack2D::mark_announced(uint64_t token) {
	for (ActiveStatus2D &one : active) {
		if (!one.is_over && one.token == token) {
			one.announced = true;
			return true;
		}
	}
	return false;
}

void StatusStack2D::advance(double delta, Tick &r_tick) {
	for (size_t i = 0; i < active.size();) {
		ActiveStatus2D &one = active[i];
		const BulletStatus2D::Settings &s = one.status->read();
		one.clock = (float)std::fmod((double)one.clock + delta * s.surface_speed, 4096.0);
		if (one.is_over) {
			one.age_sec += delta;
			one.grown = s.fade_sec > 0.0 ? one.grown - delta / s.fade_sec : 0.0;
			if (!(one.grown > 0.0)) {
				r_tick.gone.push_back(one.status);
				active.erase(active.begin() + (ptrdiff_t)i);
				continue;
			}
			++i;
			continue;
		}
		const double before = one.age_sec;
		const bool ends_now = one.ends() && before + delta >= one.lasts_sec - 1e-9;
		const double now = ends_now ? one.lasts_sec : before + delta;
		one.age_sec = now;
		one.grown = s.grow_sec > 0.0 ? std::min(1.0, one.grown + delta / s.grow_sec) : 1.0;

		// Its damage, in whole intervals; what is left of one when it ends.
		if (s.damage_per_sec != 0.0) {
			const double whole = std::floor((now - one.damage_paid_sec) / s.damage_interval_sec + 1e-6) * s.damage_interval_sec;
			const double due_sec = ends_now ? now - one.damage_paid_sec : whole;
			if (due_sec > 0.0) {
				one.damage_paid_sec += due_sec;
				double amount = 0.0;
				if (one.strength > 0.0) {
					const double raw = s.damage_per_sec * due_sec * one.stacks * one.strength;
					amount = std::isfinite(raw) ? raw : (s.damage_per_sec > 0.0 ? std::numeric_limits<double>::max() : -std::numeric_limits<double>::max());
				}
				r_tick.damage.push_back({ one.status, amount, one.source_id });
			}
		} else {
			one.damage_paid_sec = now;
		}
		for (int64_t k = 0; k < s.bursts.size(); ++k) {
			LookBurst2D *burst = Object::cast_to<LookBurst2D>((Object *)s.bursts[k]);
			if (burst == nullptr) {
				continue;
			}
			const double every = burst->get_every_sec();
			// The first one at once, then one per interval however long the tick is.
			if (one.is_new || (every > 0.0 && std::floor(now / every) != std::floor(before / every))) {
				r_tick.thrown.push_back(Ref<LookBurst2D>(burst));
			}
		}
		one.is_new = false;
		if (ends_now) {
			finish(one);
			if (one.announced) {
				r_tick.ended.push_back(one.status);
			}
		}
		++i;
	}
}

const ActiveStatus2D *StatusStack2D::find(const BulletStatus2D &status) const {
	for (const ActiveStatus2D &one : active) {
		if (!one.is_over && one.status->is_same_as(status)) {
			return &one;
		}
	}
	return nullptr;
}

const ActiveStatus2D *StatusStack2D::find(const StringName &name) const {
	for (const ActiveStatus2D &one : active) {
		if (!one.is_over && one.status->read().status_name == name) {
			return &one;
		}
	}
	return nullptr;
}

bool StatusStack2D::has_any() const {
	return std::any_of(active.begin(), active.end(), [](const ActiveStatus2D &one) { return !one.is_over; });
}

double StatusStack2D::product(double BulletStatus2D::Settings::*what) const {
	double all = 1.0;
	for (const ActiveStatus2D &one : active) {
		if (!one.is_over) {
			all *= one.stacks == 1 ? one.status->read().*what : std::pow(one.status->read().*what, one.stacks);
		}
	}
	return std::isfinite(all) ? all : 1.0;
}

} // namespace BlastBullets2D
