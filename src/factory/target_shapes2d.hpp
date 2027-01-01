#pragma once

#include "core/round_box2d.hpp"

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// Where the shapes of the targets are, read from the physics server once per
// sweep and shared by every volley and laser that tests them without a query.
// Good until user code could have moved one.
class TargetShapes2D {
public:
	void begin(uint64_t sweep, uint64_t user_code) {
		if (sweep != read_sweep || user_code != read_user_code) {
			read_sweep = sweep;
			read_user_code = user_code;
			++stamp;
		}
	}
	const RoundBox2D &find(PhysicsServer2D *server, const RID &target, bool is_area, int shape) {
		if (slots.empty()) {
			slots.resize(SLOTS);
		}
		const uint64_t id = target.get_id();
		const uint64_t key = (id * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)(uint32_t)shape * 0xC2B2AE3D27D4EB4Full);
		Slot &slot = slots[(size_t)((key ^ (key >> 29)) & (SLOTS - 1))];
		if (slot.stamp != stamp || slot.id != id || slot.shape != shape) {
			slot.box = RoundBox2D::from_target(server, target, is_area, shape);
			slot.stamp = stamp;
			slot.id = id;
			slot.shape = shape;
		}
		return slot.box;
	}

private:
	static constexpr size_t SLOTS = 512; // a power of two; two shapes of one slot take turns
	struct Slot {
		uint64_t stamp = 0;
		uint64_t id = 0;
		int shape = 0;
		RoundBox2D box;
	};
	std::vector<Slot> slots;
	uint64_t stamp = 1;
	uint64_t read_sweep = UINT64_MAX;
	uint64_t read_user_code = UINT64_MAX;
};

} // namespace BlastBullets2D
