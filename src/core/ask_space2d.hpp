#pragma once

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/project_settings.hpp>

namespace BlastBullets2D {

// Rays and shape questions to a physics space. With the project setting "Run On
// Separate Thread" Godot answers only inside of the physics step; anywhere else
// it prints an error and gives no space. Code that may run in a drawn frame (a
// gun without physics interpolation, a laser a script fires) asks here first
// and has a way to wait for the step.
inline bool physics_has_own_thread2d() {
	return (bool)godot::ProjectSettings::get_singleton()->get_setting("physics/2d/run_on_separate_thread", false);
}

inline bool may_ask_space2d() {
	return godot::Engine::get_singleton()->is_in_physics_frame() || !physics_has_own_thread2d();
}

// Nullptr without an error while nobody may ask.
inline godot::PhysicsDirectSpaceState2D *ask_space2d(const godot::RID &space) {
	return space.is_valid() && may_ask_space2d() ? godot::PhysicsServer2D::get_singleton()->space_get_direct_state(space) : nullptr;
}

} // namespace BlastBullets2D
