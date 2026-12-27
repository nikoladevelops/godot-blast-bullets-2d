#pragma once

#include "zone/zone_shape2d.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class BulletVolley2D;

// The plain data a BulletZone2D, the factory's zone pass and the volleys hand
// each other (bullet_factory2d_zone.cpp, bullet_volley2d_zone.cpp).

// What a zone remembers of one volley's bullets: who is in it and where each
// came from. A bullet's epoch tells its lives apart.
struct ZoneMarks2D {
	struct Mark {
		uint64_t epoch = 0;
		ZoneShape2D::Side side = ZoneShape2D::SIDE_NONE;
	};
	int life_id = 0; // the volley's
	uint64_t pass = 0; // the last one that looked at it
	int inside = 0;
	std::vector<Mark> bullets;

	const Mark *find(int bullet, uint64_t epoch) const {
		if ((size_t)bullet >= bullets.size()) {
			return nullptr;
		}
		const Mark &mark = bullets[(size_t)bullet];
		return mark.side != ZoneShape2D::SIDE_NONE && mark.epoch == epoch ? &mark : nullptr;
	}
	void set(int bullet, int amount, uint64_t epoch, ZoneShape2D::Side side);
	void clear(int bullet);
};

// One volley a zone may look at: its live bullets in a box, how far the
// fastest flew since the last pass and how large the largest is.
struct ZoneVolley2D {
	BulletVolley2D *volley = nullptr; // read again by id after user code
	uint64_t id = 0;
	int life_id = 0;
	godot::Vector2 low;
	godot::Vector2 high;
	double longest_way = 0.0;
	double largest_radius = 0.0;
};

// One bullet meeting a zone.
struct ZoneTouch2D {
	int bullet = 0;
	uint64_t epoch = 0;
	bool fresh = true; // it came in just now (false: it is in the zone still)
	ZoneShape2D::Side side = ZoneShape2D::SIDE_NONE;
	godot::Vector2 at; // on the zone's edge; where it is when it began inside
	godot::Vector2 normal; // the way out there
};

struct ZoneCatch2D {
	ZoneVolley2D seen;
	std::vector<ZoneTouch2D> touches;
	std::vector<int> left;
};

// How a zone looks at the bullets in one pass.
struct ZoneLook2D {
	ZoneShape2D now;
	ZoneShape2D before; // where, and how large, it was in the last pass
	std::vector<ZoneShape2D> path; // today's size along the way between the two
	double shift = 0.0; // how far it moved and grew
	double turned = 0.0; // and turned, in radians (whole circles: 0)
	bool swept = false; // the whole way of a bullet since the last pass counts
	bool count_bullet_size = true;
	bool solid = false; // also the bullets that are in the zone still

	// longest_way: of any bullet it may meet.
	void set_path(const ZoneShape2D &p_before, const ZoneShape2D &p_now, double longest_way);
	// The zone along its way, close enough that nothing fits between two.
	std::vector<ZoneShape2D> stops() const;
	std::vector<ZoneShape2D> poses(int steps) const;
};

// What the zones a bullet is in do to its flight this tick.
struct ZoneField2D {
	godot::Vector2 pull; // px/s^2
	real_t speed_scale = 1.0;
};

struct ZoneFieldRules2D {
	ZoneShape2D shape;
	bool count_bullet_size = true;
	double pull = 0.0;
	double swirl = 0.0;
	godot::Vector2 wind; // global
	double speed_scale = 1.0;
};

} // namespace BlastBullets2D
