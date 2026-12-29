#pragma once

#include "combat/status_stack2d.hpp"

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// One flying bullet's status stack (plain data, owned by VolleyStatuses2D).
struct BulletStatusEntry2D {
	int bullet = 0;
	uint64_t epoch = 0;
	StatusStack2D stack;
	uint64_t pace_serial = 0;

	uint64_t serial_sum() const {
		uint64_t sum = 0;
		for (const ActiveStatus2D &one : stack.all()) {
			if (!one.is_over && one.status.is_valid()) {
				sum = sum * 1315423911ull + (uint64_t)one.status->get_serial();
			}
		}
		return sum;
	}
};

struct BulletStatusBurst2D {
	int bullet = 0;
	uint64_t epoch = 0;
	Ref<LookBurst2D> burst;
};

struct BulletStatusEndEvent2D {
	int bullet = 0;
	uint64_t epoch = 0;
	Ref<BulletStatus2D> status;
	uint64_t source_id = 0;
};

// The statuses of a volley, as plain data. Allocated only while at least one
// bullet of the volley carries a status (null = one pointer test per tick,
// nothing per bullet), dropped when the last status leaves or at release_life.
struct VolleyStatuses2D {
	std::vector<BulletStatusEntry2D> entries; // insertion order; bullet == -1 is a removed tombstone
	std::vector<int> slot; // per bullet, index into entries (-1 = none)
	std::vector<float> pace; // per bullet, 1.0f = normal
	std::vector<BulletStatusBurst2D> bursts; // queued during tick
	std::vector<BulletStatusEndEvent2D> ended; // timed out during tick
	std::vector<Ref<BulletStatus2D>> dropped; // finished fading; dropped under guard
	int live_entries = 0;

	BulletStatusEntry2D *find(int bullet) {
		if (bullet < 0 || bullet >= (int)slot.size()) {
			return nullptr;
		}
		const int k = slot[(size_t)bullet];
		return k >= 0 ? &entries[(size_t)k] : nullptr;
	}
	const BulletStatusEntry2D *find(int bullet) const {
		if (bullet < 0 || bullet >= (int)slot.size()) {
			return nullptr;
		}
		const int k = slot[(size_t)bullet];
		return k >= 0 ? &entries[(size_t)k] : nullptr;
	}
	void compact() {
		size_t write = 0;
		for (size_t read = 0; read < entries.size(); ++read) {
			if (entries[read].bullet < 0) {
				continue;
			}
			if (write != read) {
				entries[write] = std::move(entries[read]);
			}
			slot[(size_t)entries[write].bullet] = (int)write;
			++write;
		}
		entries.resize(write);
		live_entries = (int)write;
	}
	bool has_pending() const { return !bursts.empty() || !ended.empty() || !dropped.empty(); }
	bool is_empty() const { return live_entries == 0 && !has_pending(); }
};

} // namespace BlastBullets2D
