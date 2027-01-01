#pragma once

#include "look/look_ghosts2d.hpp"

#include <memory>
#include <unordered_map>
#include <vector>

namespace BlastBullets2D {

// One LookBurst2D ready to be thrown: its paint, what is in the air of it and
// the settings a throw reads.
struct LookBurstStage2D {
	Ref<LookBurst2D> burst;
	LookGhosts2D ghosts;
	uint32_t serial = 0;
	uint32_t trigger_mask = 0; // bit = EffectLayerData2D trigger
	double every_sec = 0.0;
	double chance = 1.0;
	double delay_sec = 0.0;
	float scale = 1.0f; // negative: thrown backwards
	float y_sort_offset = 0.0f;
	Vector2 offset;
	double scatter = 0.0;
	uint64_t idle_since = 0;

	// How far from `ghost`'s place it goes off (its axes as long as the size).
	Vector2 place_off(const Vector2 &axis_x, const Vector2 &axis_y) const;
	void read(const LookColoring2D &coloring, double art, LookLibrary2D &library, const LookPaint2D::TextureBake &bake);
	bool is_thrown_now() const; // the dice of `chance`
};

// One BulletLook2D as a factory draws it, shared by every volley that wears it
// (with the same turn of the bullet's texture). Mesh and material objects stay
// the same through every edit of the look.
class LookStage2D {
public:
	Ref<BulletLook2D> look;
	double art = 0.0; // radians the bullet's texture is turned from its flight
	LookPaint2D flight;
	LookPaths2D paths; // where its bullets really flew
	LookGhosts2D afterglow;
	bool leaves_afterglow = false;
	std::vector<std::unique_ptr<LookBurstStage2D>> bursts;
	uint32_t trigger_mask = 0; // every burst's
	bool has_timed_bursts = false;
	uint32_t serial = 0;
	uint32_t parameter_serial = 0;
	uint64_t idle_since = 0;
	double paths_window = 0.0;

	LookStage2D() { afterglow.paths = &paths; }
	~LookStage2D() { afterglow.clear(); } // its paths go first
	void read(LookLibrary2D &library, const LookPaint2D::TextureBake &bake);
	void read_parameters(); // the user's own uniforms alone: no picture is baked
	void catch_up(LookLibrary2D &library, const LookPaint2D::TextureBake &bake);
	bool is_up_to_date() const { return serial == look->get_serial() && parameter_serial == look->get_parameter_serial(); }
	bool has_ghosts() const;
	// Everything it draws with: the flight, the afterglow, every burst.
	template <typename F>
	void each_paint(F &&fn) const {
		fn(flight);
		if (leaves_afterglow) {
			fn(afterglow.paint);
		}
		for (const std::unique_ptr<LookBurstStage2D> &burst : bursts) {
			fn(burst->ghosts.paint);
		}
	}
	template <typename F>
	void each_ghosts(F &&fn) {
		fn(afterglow);
		for (const std::unique_ptr<LookBurstStage2D> &burst : bursts) {
			fn(burst->ghosts);
		}
	}
};

// Everything one factory draws through looks: a stage per look in use, the
// bursts thrown by hand and the clock their ghosts age on (the bullets', so a
// frozen world freezes them too). Made with the first look.
//
// Hearing what a script changed in place inside a look or burst (refresh())
// runs its `changed` handlers: callers do that first (look_listen), before
// anything is built on the answer. Letting go of an unused look (upkeep) runs a
// script's farewell under the factory's guard. Nothing here runs user code
// otherwise.
class LookRenderer2D {
public:
	explicit LookRenderer2D(double detail);
	void set_detail(double value);

	std::shared_ptr<LookStage2D> stage_for(const Ref<BulletLook2D> &look, double art, const LookPaint2D::TextureBake &bake);
	LookBurstStage2D &burst_for(const Ref<LookBurst2D> &burst, const LookPaint2D::TextureBake &bake);

	// The world moves on by one step.
	void advance(double delta);
	// Looks edited since the last sweep are read again, unused ones dropped.
	bool needs_upkeep() const;
	void upkeep(const LookPaint2D::TextureBake &bake);
	// What was thrown is handed to Godot, what is over is put away.
	void hand_over(const Transform2D &world);
	// The places bullets noted since the last time.
	void upload_paths();
	// Everything in the air, for a factory that sorts by height.
	void draw_y_sorted(YSortStage2D &stage, const TextureSettings2D &settings) const {
		each_ghosts([&](const LookGhosts2D &ghosts) { ghosts.draw_y_sorted(stage, settings, clock_sec); });
	}
	// `back`: the part of the last step still to be shown (0 at its end).
	void draw_between(double back);
	double get_back() const { return drawn_back; }

	void follow_color_space(bool linear) {
		each_ghosts([linear](LookGhosts2D &ghosts) { ghosts.follow_color_space(linear); });
	}

	template <typename F>
	void each_paint(F &&fn) const {
		for (const std::shared_ptr<LookStage2D> &stage : stages) {
			fn(stage->flight);
		}
		each_ghosts([&fn](const LookGhosts2D &ghosts) { fn(ghosts.paint); });
	}

	double now_sec() const { return clock_sec; }
	double step_sec() const { return last_step_sec; }
	bool has_ghosts() const; // anything in the air
	int next_number() { return numbers = (numbers + 1) & 0xFFFF; }
	Dictionary describe() const;
	// Every path is somebody's: a flying bullet's (`flying`, per stage) or what
	// a gone one left in the air.
	bool debug_paths_add_up(const std::unordered_map<const LookStage2D *, int> &flying) const;

private:
	std::shared_ptr<LookLibrary2D> library;
	double detail;
	std::vector<std::shared_ptr<LookStage2D>> stages;
	std::vector<std::unique_ptr<LookBurstStage2D>> thrown; // by hand
	double clock_sec = 0.0;
	double last_step_sec = 0.0;
	double drawn_back = 0.0;
	uint64_t steps = 0;
	int numbers = 0;

	template <typename F>
	void each_ghosts(F &&fn) const {
		for (const std::shared_ptr<LookStage2D> &stage : stages) {
			stage->each_ghosts(fn);
		}
		for (const std::unique_ptr<LookBurstStage2D> &burst : thrown) {
			fn(burst->ghosts);
		}
	}
};

} // namespace BlastBullets2D
