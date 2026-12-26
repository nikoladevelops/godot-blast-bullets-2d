#pragma once

#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// What a volley knows about the targets its bullets stop at
// (bullet_volley2d_ccd.cpp): where every bullet stood before the move, whose
// place no physics step has tested yet, which touches wait for Godot's report,
// and which ones were reported. Plain data; empty while nothing uses it.
class TargetStops2D {
public:
	// One shape of a target a bullet touches.
	struct Touch {
		uint64_t target = 0;
		int shape = 0;
		bool is_area = false;
		RID rid;
	};
	// A bullet that stopped at a target waits one physics step for the report.
	struct Contact {
		int bullet = 0;
		bool is_news = false; // surely not reported before: without a report it counts all the same
		bool is_open = false; // not reported yet
		Touch touch;
	};

	std::vector<Vector2> from; // the instances' origins before this tick's move

	// ---- Places no physics step has tested: spawned, woken or put there.
	void note_new_life() {
		new_life = true;
		all_moved = false;
		new_places.clear();
	}
	void note_new(int bullet, int amount) {
		if (new_life || all_moved) {
			return;
		}
		if ((int)new_places.size() >= amount) {
			all_moved = true; // jumped again and again between two ticks
			new_places.clear();
			return;
		}
		new_places.push_back(bullet);
	}
	bool has_new() const { return new_life || all_moved || !new_places.empty(); }
	bool all_are_new() const { return new_life || all_moved; }
	bool is_new_life() const { return new_life; } // nothing was reported before its first tick
	const std::vector<int> &listed_new() const { return new_places; }
	void forget_new() {
		new_life = false;
		all_moved = false;
		new_places.clear();
	}

	// ---- Bullets waiting for the report of what they stopped at.
	bool has_waits() const { return !contacts.empty(); }
	void stop(int bullet, int amount, const std::vector<Touch> &touches, bool is_news) {
		if ((int)slots.size() < amount) {
			slots.resize((size_t)amount);
		}
		slots[(size_t)bullet] = { (int)contacts.size(), (int)touches.size() };
		for (const Touch &touch : touches) {
			contacts.push_back({ bullet, is_news, true, touch });
		}
	}
	// Godot (or the collision culling) reported the overlap.
	void note_report(int bullet, uint64_t target, int shape) {
		if (contacts.empty() || bullet < 0 || bullet >= (int)slots.size()) {
			return;
		}
		const Slot &slot = slots[(size_t)bullet];
		for (int k = slot.begin; k < slot.begin + slot.count; ++k) {
			Contact &c = contacts[(size_t)k];
			if (c.touch.target == target && c.touch.shape == shape) {
				c.is_open = false;
			}
		}
	}
	// The next tick begins, the step has passed: nobody waits any more.
	// r_open: the contacts without a report.
	void end_waits(std::vector<Contact> &r_open) {
		r_open.clear();
		for (const Contact &c : contacts) {
			slots[(size_t)c.bullet] = Slot();
			if (c.is_open) {
				r_open.push_back(c);
			}
		}
		contacts.clear();
	}
	// Taken out, woken or put elsewhere.
	void forget_bullet(int bullet) {
		if (!contacts.empty() && bullet < (int)slots.size()) {
			const Slot &slot = slots[(size_t)bullet];
			for (int k = slot.begin; k < slot.begin + slot.count; ++k) {
				contacts[(size_t)k].is_open = false;
			}
		}
		if (!own.empty()) {
			own.erase(std::remove_if(own.begin(), own.end(), [&](const OwnReport &o) { return o.bullet == bullet; }), own.end());
		}
	}

	// ---- Hits the volley reported itself: Godot's late report of the same
	// overlap is no second hit. Kept until the two have parted.
	struct OwnReport {
		int bullet = 0;
		uint64_t target = 0;
		int shape = 0;
		int apart = 0; // ticks in a row without a touch
	};
	std::vector<OwnReport> own;
	void note_own(const Contact &c) { own.push_back({ c.bullet, c.touch.target, c.touch.shape, 0 }); }
	bool is_own(int bullet, uint64_t target, int shape) const {
		return !own.empty() && std::any_of(own.begin(), own.end(), [&](const OwnReport &o) { return o.bullet == bullet && o.target == target && o.shape == shape; });
	}

	// ---- The overlaps Godot reported and has not ended (one per target shape).
	void note_overlap(int bullet, uint64_t target, bool added) {
		const uint64_t key = pair_key(bullet, target);
		if (added) {
			++overlaps[key];
			return;
		}
		HashMap<uint64_t, int>::Iterator found = overlaps.find(key);
		if (found && --found->value <= 0) {
			overlaps.remove(found);
		}
	}
	// Reported since the last tick: counts until this tick's pass is done.
	void note_fresh_report(int bullet, uint64_t target) { fresh_reports.insert(pair_key(bullet, target)); }
	void forget_fresh_reports() { fresh_reports.clear(); }
	bool is_reported(int bullet, uint64_t target) const {
		const uint64_t key = pair_key(bullet, target);
		return overlaps.has(key) || fresh_reports.has(key) || std::any_of(own.begin(), own.end(), [&](const OwnReport &o) { return o.bullet == bullet && o.target == target; });
	}

	// A new life knows nothing.
	void reset() {
		note_new_life();
		contacts.clear();
		slots.clear();
		own.clear();
		fresh_reports.clear();
		if (!overlaps.is_empty()) {
			overlaps.clear();
		}
	}

private:
	struct Slot { // a bullet's contacts, next to each other
		int begin = 0;
		int count = 0;
	};
	static uint64_t pair_key(int bullet, uint64_t target) {
		uint64_t h = target ^ ((uint64_t)(uint32_t)bullet + 0x9E3779B97F4A7C15ull + (target << 6) + (target >> 2));
		h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
		h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
		return h ^ (h >> 31);
	}

	bool new_life = false;
	bool all_moved = false;
	std::vector<int> new_places;
	std::vector<Contact> contacts;
	std::vector<Slot> slots; // by bullet, empty until one stops
	HashMap<uint64_t, int> overlaps;
	HashSet<uint64_t> fresh_reports;
};

} // namespace BlastBullets2D
