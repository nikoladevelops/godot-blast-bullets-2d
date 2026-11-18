#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <godot_cpp/variant/vector2.hpp>

namespace BlastBullets2D {
using godot::Vector2;

// The overlaps a volley parks while its factory is paused (one per bullet,
// target and kind): O(1) find, add and remove through a hash index next to
// the list, and no cap (bounded by the bullets and the targets they touch).
// One logical overlap can span several shape pairs of the same target: every
// physics ADDED parks its target shape and a REMOVED ends only a parked one,
// so a multi-shape target keeps its parked overlap until the LAST parked pair
// leaves (one REMOVED must never cancel the replay of a pair still inside,
// and the REMOVED of a pair that began before the pause, already counted,
// ends nothing parked).
//
// A record parked MID-DRAIN (a pause requested by a handler of an earlier
// record) is a hit that already happened: no REMOVED cancels it, and it keeps
// the target motion snapshot taken when it was queued.
struct PausedOverlaps2D {
	struct Entry {
		int bullet_index = -1;
		int64_t target_id = 0;
		int type = 0; // BulletVolley2D::CollisionType
		uint64_t epoch = 0; // the bullet's collision epoch when it parked
		int pairs = 0; // shape pairs that started overlapping during the pause (= shapes.size())
		std::vector<int> shapes; // the target shape of each of those pairs
		int records = 0; // queued records parked mid-drain under this key
		// The first parked record's queue-time target motion (bounce math).
		bool snapshot = false;
		Vector2 velocity;
		bool velocity_valid = false;
		Vector2 position;
		bool position_valid = false;
		uint64_t physics_frame = 0; // when the position was read (bounce estimate span)
		// Records the resume replays: one per target in object mode; in shape
		// mode one per shape pair AND one per parked record (a record parked
		// mid-drain is a hit that already happened, a pair a new overlap of the
		// pause: different hits, each counts).
		int replays(bool by_object) const { return by_object ? 1 : (pairs + records > 0 ? pairs + records : 1); }
	};

	bool empty() const { return entries.empty(); }
	size_t size() const { return entries.size(); }
	// Read-only rows for debug_get_paused_overlaps (no mutation, no user code).
	const std::vector<Entry> &debug_rows() const { return entries; }

	bool contains(int bullet_index, int64_t target_id, int type) const {
		return index.find(Key{ bullet_index, target_id, type }) != index.end();
	}
	// One more overlapping shape pair of this target (a physics ADDED of its
	// shape `target_shape`). The first epoch of a life stays; a newer life
	// (the bullet was disabled and woken during the pause) replaces what the
	// old one parked, which the replay would drop by epoch anyway.
	void add(int bullet_index, int64_t target_id, int type, uint64_t epoch, int target_shape) {
		const Key key{ bullet_index, target_id, type };
		const auto found = index.find(key);
		if (found != index.end()) {
			Entry &entry = entries[found->second];
			if (epoch < entry.epoch) {
				return; // an older life: never replayed
			}
			if (epoch > entry.epoch) {
				restart_for_life(entry, epoch);
			}
			entry.shapes.push_back(target_shape);
			entry.pairs = (int)entry.shapes.size();
			return;
		}
		index.emplace(key, (uint32_t)entries.size());
		Entry entry;
		entry.bullet_index = bullet_index;
		entry.target_id = target_id;
		entry.type = type;
		entry.epoch = epoch;
		entry.shapes.push_back(target_shape);
		entry.pairs = 1;
		entries.push_back(entry);
	}
	// A queued record parked by a pause mid-drain: it describes an overlap the
	// set may already hold (the first entry, with its epoch, stays), and it is
	// not another shape pair of it. Shape mode queues one record per shape:
	// each is counted (replays()). The first record's motion snapshot stays.
	void add_record(int bullet_index, int64_t target_id, int type, uint64_t epoch, const Vector2 &velocity, bool velocity_valid, const Vector2 &position, bool position_valid, uint64_t physics_frame) {
		const Key key{ bullet_index, target_id, type };
		const auto found = index.find(key);
		Entry *entry = nullptr;
		if (found != index.end()) {
			entry = &entries[found->second];
			if (epoch < entry->epoch) {
				return; // an older life: never replayed
			}
			if (epoch > entry->epoch) {
				restart_for_life(*entry, epoch);
			}
		} else {
			index.emplace(key, (uint32_t)entries.size());
			Entry fresh;
			fresh.bullet_index = bullet_index;
			fresh.target_id = target_id;
			fresh.type = type;
			fresh.epoch = epoch;
			entries.push_back(fresh);
			entry = &entries.back();
		}
		++entry->records;
		if (!entry->snapshot) {
			entry->snapshot = true;
			entry->velocity = velocity;
			entry->velocity_valid = velocity_valid;
			entry->position = position;
			entry->position_valid = position_valid;
			entry->physics_frame = physics_frame;
		}
	}
	// The pair of target shape `target_shape` ended during the pause: the
	// overlap replays only after the last parked pair is gone. A pair that
	// was never parked (it began before the pause) ends nothing here.
	void remove(int bullet_index, int64_t target_id, int type, int target_shape) {
		const auto found = index.find(Key{ bullet_index, target_id, type });
		if (found == index.end()) {
			return;
		}
		const uint32_t slot = found->second;
		if (slot >= (uint32_t)entries.size()) {
			index.erase(found); // defensive: never index a desynced entry
			return;
		}
		Entry &entry = entries[slot];
		bool parked = false;
		for (size_t k = 0; k < entry.shapes.size(); ++k) {
			if (entry.shapes[k] == target_shape) {
				entry.shapes[k] = entry.shapes.back();
				entry.shapes.pop_back();
				parked = true;
				break;
			}
		}
		if (!parked) {
			return;
		}
		entry.pairs = (int)entry.shapes.size();
		if (entry.pairs > 0) {
			return;
		}
		if (entry.records > 0) {
			return; // a parked mid-drain record already happened: it still replays
		}
		index.erase(found);
		if (slot + 1 != (uint32_t)entries.size()) {
			entries[slot] = entries.back();
			const Entry &moved = entries[slot];
			index[Key{ moved.bullet_index, moved.target_id, moved.type }] = slot;
		}
		entries.pop_back();
	}
	void clear() {
		entries.clear();
		index.clear();
	}
	// Every parked overlap, in park order (swap-removes aside); the set is
	// empty afterwards.
	std::vector<Entry> take() {
		std::vector<Entry> out;
		out.swap(entries);
		index.clear();
		return out;
	}

private:
	// Drops what an older life of the bullet parked under this key.
	static void restart_for_life(Entry &entry, uint64_t epoch) {
		entry.epoch = epoch;
		entry.shapes.clear();
		entry.pairs = 0;
		entry.records = 0;
		entry.snapshot = false;
		entry.velocity = Vector2();
		entry.velocity_valid = false;
		entry.position = Vector2();
		entry.position_valid = false;
		entry.physics_frame = 0;
	}
	struct Key {
		int bullet_index;
		int64_t target_id;
		int type;
		bool operator==(const Key &other) const { return bullet_index == other.bullet_index && target_id == other.target_id && type == other.type; }
	};
	struct KeyHash {
		size_t operator()(const Key &k) const {
			uint64_t h = (uint64_t)k.target_id * 0x9E3779B97F4A7C15ull;
			h ^= ((uint64_t)(uint32_t)k.bullet_index << 2) ^ (uint64_t)(uint32_t)k.type;
			h ^= h >> 29;
			return (size_t)h;
		}
	};
	std::vector<Entry> entries;
	std::unordered_map<Key, uint32_t, KeyHash> index;
};

} // namespace BlastBullets2D
