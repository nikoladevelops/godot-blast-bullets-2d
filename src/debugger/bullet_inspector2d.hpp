#pragma once

#include "debugger/debugger_settings2d.hpp"
#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class BulletVolley2D;
class DebugPen2D;

// The debugger's card: everything there is to know about one bullet, the way
// it flew and what happened to it. The bullet is the one the mouse touched
// last (a flying one keeps the card until it is gone or the mouse touches
// another) or the one a script follows.
class BulletInspector2D {
public:
	void follow(const BulletVolley2D &volley, int bullet);
	void stop() { *this = BulletInspector2D(); }
	// The mouse does not choose bullets any more (a followed one stays).
	void leave_mouse() {
		if (!followed) {
			stop();
		}
	}
	bool has_bullet() const { return volley_id != 0; }
	// Whether it shows a bullet that is out without knowing how it ended.
	bool asks_what_happened(uint64_t volley, int &r_bullet) const {
		r_bullet = bullet;
		return volley == volley_id && !flying && events.empty();
	}

	// Once per frame: which bullet the mouse touches (`reach`: how close
	// counts, in units of the world). volleys: whose bullets are drawn.
	void look_at(const godot::Vector2 &mouse, real_t reach, const std::vector<uint64_t> &volleys, bool waiting_ones_too);
	// Once per frame: reads the bullet again. sec: real time.
	void refresh(double sec);
	// Once per tick, after the bullets moved: where the physics has it now.
	void note_place();
	// Something happened to a bullet (what a mark says).
	void note_event(uint64_t volley, int bullet, const godot::String &what);

	void draw(const godot::RID &item, const DebuggerSettings2D &look, const DebugPen2D &pen);
	// {volley, bullet, followed, gone, lines, path, card} or empty.
	godot::Dictionary readout() const;

private:
	uint64_t volley_id = 0; // 0: no bullet
	int bullet = -1;
	int life = 0;
	bool followed = false;
	bool flying = false;
	bool gone = false;
	double gone_sec = 0.0; // since it is gone
	Hitbox2D box;
	godot::PackedStringArray lines;
	std::vector<godot::String> events; // the last few, oldest first
	std::vector<godot::Vector2> path; // its places, tick by tick
	godot::Rect2 card; // where it was drawn, on the screen
	godot::Vector2 last_mouse;

	void take(const BulletVolley2D &volley, int p_bullet);
	// The volley while the bullet is still the one that was taken.
	const BulletVolley2D *subject() const;
};

} // namespace BlastBullets2D
