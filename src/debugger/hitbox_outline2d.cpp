#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

// Corners of a full circle: a small one looks round with half of them.
int round_steps(real_t radius) { return radius <= 8 ? 12 : 24; }

constexpr real_t RIM_PIXELS = 1.5;
constexpr int RIM_LAYERS = 2;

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
			const int steps = round_steps(half.x) / 2;
			append_arc(points, Vector2(0, straight), half.x, 0, Math::PI, steps, false);
			append_arc(points, Vector2(0, -straight), half.x, Math::PI, Math::PI, steps, false);
		} break;
		default:
			append_arc(points, Vector2(), half.x, 0, Math::TAU, round_steps(half.x), true);
			break;
	}
	return points;
}

// Over a glowing (HDR) bullet a see-through color drowns in white. The rim lies
// on top of the filling, layer on layer: next to opaque, whatever is under it.
Ref<ArrayMesh> hitbox_mesh2d(const Hitbox2D &box) {
	const std::vector<Vector2> points = hitbox_outline2d(box);
	const size_t count = points.size();
	const Vector2 half = box.size * (real_t)0.5;
	const real_t rim = Math::min(RIM_PIXELS, Math::min(half.x, half.y) * (real_t)0.35);
	std::vector<Vector2> inner;
	inner.reserve(count);
	for (const Vector2 &point : points) {
		// Shrunk, not inset: corner stays with corner, and a capsule's
		// shoulders are only a hair thinner.
		inner.push_back(Vector2(point.x * (half.x > 0 ? (half.x - rim) / half.x : 0), point.y * (half.y > 0 ? (half.y - rim) / half.y : 0)));
	}
	PackedVector3Array corners;
	corners.resize((int64_t)(count - 2 + count * 2 * (size_t)RIM_LAYERS) * 3);
	Vector3 *w = corners.ptrw();
	const auto triangle = [&w](const Vector2 &a, const Vector2 &b, const Vector2 &c) {
		*w++ = Vector3(a.x, a.y, 0);
		*w++ = Vector3(b.x, b.y, 0);
		*w++ = Vector3(c.x, c.y, 0);
	};
	for (size_t i = 2; i < count; ++i) {
		triangle(points[0], points[i - 1], points[i]);
	}
	for (int layer = 0; layer < RIM_LAYERS; ++layer) {
		for (size_t i = 0; i < count; ++i) {
			const size_t next = (i + 1) % count;
			triangle(points[i], points[next], inner[i]);
			triangle(points[next], inner[next], inner[i]);
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = corners;
	Ref<ArrayMesh> mesh = memnew(ArrayMesh);
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

} // namespace BlastBullets2D
