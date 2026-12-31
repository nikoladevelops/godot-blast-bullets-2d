#pragma once

#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace BlastBullets2D {

// Every quad the plugin draws a picture on is one of these. A QuadMesh is made
// for 3D, where y points up: in 2D it draws the picture upside down. With a
// negative height its corners change places and the picture stands as in its
// file, like on a Sprite2D (2D has no back faces, so nothing is left out).
inline godot::Vector2 upright_quad_size2d(const godot::Vector2 &size) {
	return godot::Vector2(size.x, -size.y);
}

inline godot::Ref<godot::QuadMesh> make_upright_quad2d(const godot::Vector2 &size) {
	godot::Ref<godot::QuadMesh> quad;
	quad.instantiate();
	quad->set_size(upright_quad_size2d(size));
	return quad;
}

} // namespace BlastBullets2D
