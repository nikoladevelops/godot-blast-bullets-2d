#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <vector>

namespace BlastBullets2D {

// One bullet's hitbox where the physics has it. size is the full size: a
// circle's diameter twice, a capsule's diameter and height (upright).
struct Hitbox2D {
	godot::PhysicsServer2D::ShapeType type = godot::PhysicsServer2D::SHAPE_CIRCLE;
	godot::Vector2 size;
	godot::Transform2D pose;

	bool same_shape(const Hitbox2D &other) const { return type == other.type && size == other.size; }
	// The radius of the circle around it, as scaled by its pose.
	real_t reach() const;
};

// Its outline around its own center: a convex polygon.
std::vector<godot::Vector2> hitbox_outline2d(const Hitbox2D &box);

// The same, filled.
godot::Ref<godot::ArrayMesh> hitbox_mesh2d(const Hitbox2D &box);

} // namespace BlastBullets2D
