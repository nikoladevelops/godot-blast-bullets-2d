#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int ROUND_STEPS = 24; // corners of a full circle

void append_arc(std::vector<Vector2> &points, const Vector2 &center, real_t radius, real_t from, real_t arc, int steps, bool closed) {
	for (int i = 0; i < steps + (closed ? 0 : 1); ++i) {
		const real_t a = from + arc * (real_t)i / (real_t)steps;
		points.push_back(center + Vector2(Math::cos(a), Math::sin(a)) * radius);
	}
}

} // namespace

real_t Hitbox2D::reach() const {
	const real_t scale = Math::max(pose.columns[0].length(), pose.columns[1].length());
	const Vector2 half = size * (real_t)0.5;
	return scale * (type == PhysicsServer2D::SHAPE_RECTANGLE ? half.length() : Math::max(half.x, half.y));
}

std::vector<Vector2> hitbox_outline2d(const Hitbox2D &box) {
	std::vector<Vector2> points;
	const Vector2 half = box.size * (real_t)0.5;
	switch (box.type) {
		case PhysicsServer2D::SHAPE_RECTANGLE:
			points = { Vector2(-half.x, -half.y), Vector2(half.x, -half.y), Vector2(half.x, half.y), Vector2(-half.x, half.y) };
			break;
		case PhysicsServer2D::SHAPE_CAPSULE: {
			// Two half circles and the straight sides between them.
			const real_t straight = Math::max((real_t)0.0, half.y - half.x);
			append_arc(points, Vector2(0, straight), half.x, 0, Math::PI, ROUND_STEPS / 2, false);
			append_arc(points, Vector2(0, -straight), half.x, Math::PI, Math::PI, ROUND_STEPS / 2, false);
		} break;
		default:
			append_arc(points, Vector2(), half.x, 0, Math::TAU, ROUND_STEPS, true);
			break;
	}
	return points;
}

Ref<ArrayMesh> hitbox_mesh2d(const Hitbox2D &box) {
	const std::vector<Vector2> points = hitbox_outline2d(box);
	PackedVector3Array corners;
	corners.resize((int64_t)(points.size() - 2) * 3);
	Vector3 *w = corners.ptrw();
	for (size_t i = 2; i < points.size(); ++i) {
		*w++ = Vector3(points[0].x, points[0].y, 0);
		*w++ = Vector3(points[i - 1].x, points[i - 1].y, 0);
		*w++ = Vector3(points[i].x, points[i].y, 0);
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = corners;
	Ref<ArrayMesh> mesh = memnew(ArrayMesh);
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

} // namespace BlastBullets2D
