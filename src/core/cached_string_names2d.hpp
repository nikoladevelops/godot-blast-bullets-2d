#pragma once

#include <vector>

#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace BlastBullets2D {
using namespace godot;

// Hot-path StringNames, owned by the module lifetime instead of function-local
// statics. A static StringName is destroyed at library unload (atexit),
// after the engine has torn down its StringName table: a godot-cpp exit /
// hot-reload hazard. Created in initialize_*, freed in uninitialize_*.
struct CachedStringNames2D {
	const StringName linear_velocity = StringName("linear_velocity");
	const StringName velocity = StringName("velocity");
	const StringName constant_linear_velocity = StringName("constant_linear_velocity");
	// Signal / deferred-method / property names used on per-record and
	// per-expiry paths (a string literal builds a StringName = an interning
	// lookup across the extension boundary on EVERY call).
	const StringName area_entered = StringName("area_entered");
	const StringName body_entered = StringName("body_entered");
	const StringName bounce_area_entered = StringName("bounce_area_entered");
	const StringName bounce_body_entered = StringName("bounce_body_entered");
	const StringName collision_layer = StringName("collision_layer");
	const StringName oversampling_with_scale = StringName("oversampling_with_scale");
	const StringName life_time_over = StringName("life_time_over");
	const StringName bullet_split = StringName("bullet_split");
	const StringName bullet_clashed = StringName("bullet_clashed");
	const StringName escort_broke_away = StringName("escort_broke_away");
	const StringName escort_returned = StringName("escort_returned");
	const StringName escort_leader_lost = StringName("escort_leader_lost");
	const StringName bullet_status_started = StringName("bullet_status_started");
	const StringName bullet_status_ended = StringName("bullet_status_ended");
	const StringName volley_spawned = StringName("volley_spawned");
	const StringName sprite_animation_finished = StringName("sprite_animation_finished");
	const StringName texture_changed = StringName("texture_changed");
	const StringName bullet_homing_target_reached = StringName("bullet_homing_target_reached");
	const StringName volley_bullet_homing_target_reached = StringName("volley_bullet_homing_target_reached");
	const StringName bullet_grazed = StringName("bullet_grazed");
	const StringName bullet_graze_exited = StringName("bullet_graze_exited");
	// Laser signals (laser/laser_volley2d_tick.cpp: per contact and per hit).
	const StringName laser_fired = StringName("laser_fired");
	const StringName laser_phase_changed = StringName("laser_phase_changed");
	const StringName laser_pierce_started = StringName("laser_pierce_started");
	const StringName laser_pierce_ended = StringName("laser_pierce_ended");
	const StringName laser_hit = StringName("laser_hit");
	const StringName laser_wall_hit = StringName("laser_wall_hit");
	const StringName laser_finished = StringName("laser_finished");
	const StringName laser_despawned = StringName("laser_despawned");
	const StringName laser_grazed = StringName("laser_grazed");
	const StringName laser_graze_exited = StringName("laser_graze_exited");
	const StringName default_animation = StringName("default");
	// node_scan2d.hpp PREVIEW_META_KEY: checked per target candidate.
	const StringName preview_meta = StringName("blastbullets_pattern_preview");

	// What a user's shader reads per canvas item (combat/status_shader2d.cpp).
	const StringName status_instance[9] = { "bb_status_head", "bb_status_a0", "bb_status_b0", "bb_status_a1", "bb_status_b1", "bb_status_a2", "bb_status_b2", "bb_status_a3", "bb_status_b3" };

	// Every signal of the two pooled node classes, Godot's own included, read
	// from ClassDB on first use (node_baseline2d.hpp drop_signal_listeners2d).
	mutable std::vector<StringName> volley_signals;
	mutable std::vector<StringName> laser_signals;

	static inline CachedStringNames2D *singleton = nullptr;

	static void create() {
		if (singleton == nullptr) {
			singleton = memnew(CachedStringNames2D);
		}
	}
	static void destroy() {
		if (singleton != nullptr) {
			memdelete(singleton);
			singleton = nullptr;
		}
	}
	static const CachedStringNames2D &get() {
		// Lazily recreated if used before init (never expected): still owned
		// and freed by destroy(), never a static.
		create();
		return *singleton;
	}
};

} //namespace BlastBullets2D
