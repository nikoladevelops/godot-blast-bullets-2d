#pragma once

#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BlastBullets2D {

// Shakes the camera the player looks through by moving its offset, and gives
// that back to the last digit. A script (or a tween) may move the same offset
// meanwhile: only what was added is taken away again.
class CameraShake2D {
public:
	// The strongest one counts: explosions side by side do not add up.
	void start(double px, double sec) {
		if (px * sec > 0.0 && px >= strength()) {
			from_px = px;
			total_sec = sec;
			left_sec = sec;
		}
	}
	bool is_on() const { return left_sec > 0.0 || camera_id != 0; }
	double strength() const {
		const double share = total_sec > 0.0 ? left_sec / total_sec : 0.0;
		return from_px * share * share;
	}

	void advance(double delta, double scale, godot::Camera2D *camera) {
		left_sec = std::max(0.0, left_sec - delta);
		clock_sec = std::fmod(clock_sec + delta, 600.0);
		const double px = strength() * scale;
		if (camera == nullptr || !(px > 0.0)) {
			stop_moving();
			return;
		}
		const uint64_t id = (uint64_t)camera->get_instance_id();
		if (camera_id != id) {
			stop_moving();
			camera_id = id;
			rest = camera->get_offset();
			added = godot::Vector2();
		}
		take_back(*camera);
		added = godot::Vector2((real_t)(px * std::sin(clock_sec * 71.0) * std::cos(clock_sec * 23.0)), (real_t)(px * std::sin(clock_sec * 83.0 + 1.3) * std::cos(clock_sec * 19.0)));
		camera->set_offset(rest + added);
		shown = camera->get_offset();
	}
	void stop() {
		left_sec = 0.0;
		stop_moving();
	}

private:
	double from_px = 0.0;
	double total_sec = 0.0;
	double left_sec = 0.0;
	double clock_sec = 0.0;
	uint64_t camera_id = 0;
	godot::Vector2 rest; // its own offset
	godot::Vector2 added;
	godot::Vector2 shown; // what we left it with

	void take_back(godot::Camera2D &camera) {
		const godot::Vector2 now = camera.get_offset();
		if (now != shown && added != godot::Vector2()) {
			rest = now - added; // somebody else moved it
		} else if (added == godot::Vector2()) {
			rest = now;
		}
	}
	void stop_moving() {
		godot::Camera2D *camera = camera_id != 0 ? godot::Object::cast_to<godot::Camera2D>(godot::ObjectDB::get_instance(godot::ObjectID(camera_id))) : nullptr;
		camera_id = 0;
		if (camera != nullptr) {
			take_back(*camera);
			camera->set_offset(rest);
		}
		added = godot::Vector2();
	}
};

} // namespace BlastBullets2D
