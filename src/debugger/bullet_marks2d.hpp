#pragma once

#include "debugger/debugger_settings2d.hpp"
#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class DebugPen2D;

enum class BulletMarkKind2D : uint8_t {
	HIT, // it hit something (a bullet's hit, a clash, a laser's hit)
	BOUNCE,
	GONE, // it left without hitting: expired, cleared, out of the bounds...
};

// Where something happened to a bullet: its hitbox at that moment and what it was.
struct BulletMark2D {
	Hitbox2D box;
	BulletMarkKind2D kind = BulletMarkKind2D::HIT;
	godot::String text;
	double left_sec = 0.0;
};

// The debugger's marks: outlines that stay where a bullet hit, bounced or
// left, and fade. They age in bullet time, so a frozen world keeps them.
class BulletMarks2D {
public:
	// A mark that could not be drawn (a pose past float32) is dropped.
	void add(const Hitbox2D &box, BulletMarkKind2D kind, const godot::String &text, double sec);
	void age(double sec);
	bool empty() const { return marks.empty(); }
	void clear() {
		marks.clear();
		words = godot::Array();
	}
	// Outlines with a light filling, faded by what is left of `full_sec`.
	void draw(const godot::RID &item, const DebuggerSettings2D &look, const DebugPen2D *labels);
	// Tests: {kind, text, transform, shape, size, left_sec} each, oldest first.
	godot::Array readout() const;
	// Tests: what the last drawing wrote, {text, room} each (on the screen).
	const godot::Array &written() const { return words; }

private:
	void draw_labels(const godot::RID &item, const DebuggerSettings2D &look, const DebugPen2D &pen);
	std::vector<BulletMark2D> marks;
	godot::Array words;
};

} // namespace BlastBullets2D
