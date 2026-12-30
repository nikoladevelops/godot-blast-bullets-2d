#pragma once

#include "combat/status_paint2d.hpp"
#include "combat/status_stack2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/node.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;

// Where the particles of a status come from: the middle of who has it, how
// large it is and in front of what they are drawn.
struct StatusSpot2D {
	Vector2 at;
	double size = 32.0;
	int z_index = 0;
};

// The statuses of a node: what it has, painted over its pictures, thrown around
// it, and slowing the guns under it. BulletHurtbox2D has one, the factory one
// per node a script gave a status to. Whoever owns it passes the damage on.
// Several may share a body (weak points): its guns follow them all, a picture
// shows whoever came last.
class StatusCarrier2D {
public:
	StatusStack2D stack;

	StatusCarrier2D() = default;
	~StatusCarrier2D();
	StatusCarrier2D(const StatusCarrier2D &) = delete;
	StatusCarrier2D &operator=(const StatusCarrier2D &) = delete;

	// The pictures of `body`: itself, or everything under it that draws (without
	// the parts that have a life of their own). None: its parent's.
	// `borrowers`: also those that use their parent's material.
	static std::vector<CanvasItem *> pictures_of(Node &body, bool borrowers = false);
	static StatusSpot2D spot_of(Node &body);

	// All of these run user code (resources' and nodes' signals): the owner
	// guards them.
	void look_again(); // the body has other pictures now, or other shaders
	void paint(Node &body, const Color &flash);
	// False: that ended the factory.
	static bool throw_bursts(BulletFactory2D &factory, const std::vector<Ref<LookBurst2D>> &bursts, const StatusSpot2D &spot);
	void take_off();
	int worn_count() const { return (int)worn.size(); }
	const StatusPaint2D &get_painter() const { return painter; }

	// The guns under `body` (as it is now) shoot this much slower; 1 gives them
	// their speed back. No user code.
	void slow_guns(Node &body, double rate);

private:
	StatusPaint2D painter;
	bool pictures_known = false;
	std::vector<uint64_t> pictures;
	std::vector<uint64_t> worn; // the nodes that show our paint, or will again after a newer one's
	bool refusal_said = false;
	double guns_rate = 1.0;
	std::vector<uint64_t> slowed_guns;
	std::vector<uint64_t> guns_now; // scratch

	void dress(CanvasItem &picture);
	void release_guns();
};

} // namespace BlastBullets2D
