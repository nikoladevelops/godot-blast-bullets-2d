#pragma once

#include "patterns/pattern_registry2d.hpp"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include <vector>

namespace BlastBullets2D {

// The generator frame's scale (and skew, mirroring) scales a pattern the way a
// Node2D scales its children, for every source whose geometry is relative to
// the frame (Children, Self and Path2D take their positions from nodes). The
// generators and the bake cache see r_unscaled (the frame's rotation and
// origin); the raw slots then take r_map (the frame's basis times its inverse
// rotation) around the origin: pattern_apply_frame_map2d. Returns false (no
// map) for a rigid frame, so unscaled generators stay bit-identical, and for a
// degenerate one (the generators' own checks report it).
inline bool pattern_split_frame_scale2d(int source, const godot::Transform2D &frame, godot::Transform2D &r_unscaled, godot::Transform2D &r_map) {
	using namespace godot;
	if (source == PATTERN_SHAPE_CHILDREN || source == PATTERN_SHAPE_SELF || source == PATTERN_SHAPE_PATH2D) {
		return false;
	}
	const Vector2 c0 = frame.columns[0];
	const Vector2 c1 = frame.columns[1];
	const real_t l0 = c0.x * c0.x + c0.y * c0.y;
	const real_t l1 = c1.x * c1.x + c1.y * c1.y;
	const real_t dot = c0.x * c1.x + c0.y * c1.y;
	const real_t det = c0.x * c1.y - c0.y * c1.x;
	const real_t eps = (real_t)1e-5;
	if (Math::abs(l0 - (real_t)1.0) < eps && Math::abs(l1 - (real_t)1.0) < eps && Math::abs(dot) < eps && det > (real_t)0.0) {
		return false; // rigid: the generators see the frame as it is
	}
	if (!frame.is_finite() || !(Math::abs(det) > (real_t)1e-12) || !Math::is_finite(det)) {
		return false;
	}
	const Vector2 origin = frame.columns[2];
	// A mirrored frame is read as a mirrored x axis (scale.x = -1, how a 2D
	// game turns a node to face left): its rotation comes from the y axis, so
	// a pattern that keeps its facing in the world (rain, line, wave...) is
	// mirrored left-right, not flipped upside down. Patterns that turn with
	// the frame get the same result either way (map * rotation = frame).
	const real_t rotation = det > (real_t)0.0 ? (real_t)Math::atan2(c0.y, c0.x) : (real_t)Math::atan2(c1.y, c1.x) - (real_t)(Math::PI * 0.5);
	const Transform2D basis(c0, c1, Vector2());
	Transform2D map = basis * Transform2D(-rotation, Vector2());
	map.columns[2] = Vector2();
	if (!map.is_finite()) {
		return false;
	}
	r_unscaled = Transform2D(rotation, origin);
	r_map = map;
	return true;
}

// A world aim point (or direction) moved into the unscaled frame the
// generators see: the inverse of the map around `origin`. After the map, an
// aimed slot then faces the real point exactly (the map turned it away under
// a non-uniform, skewed or mirrored frame). Unchanged when not invertible.
inline godot::Vector2 pattern_unmap_point2d(const godot::Vector2 &point, const godot::Vector2 &origin, const godot::Transform2D &map) {
	if (map.determinant() == (real_t)0.0) {
		return point; // singular in float32 (an extreme stretch): affine_inverse() would print an engine error
	}
	const godot::Vector2 q = origin + map.affine_inverse().basis_xform(point - origin);
	return q.is_finite() ? q : point;
}
inline godot::Vector2 pattern_unmap_direction2d(const godot::Vector2 &direction, const godot::Transform2D &map) {
	if (map.determinant() == (real_t)0.0) {
		return direction;
	}
	const godot::Vector2 q = map.affine_inverse().basis_xform(direction);
	return (q.is_finite() && q.length_squared() > (real_t)0.0) ? q.normalized() : direction;
}

// Maps raw slots generated in the unscaled frame: positions around `origin`,
// and each slot's basis (bullet size and facing follow the frame).
inline void pattern_apply_frame_map2d(std::vector<godot::Transform2D> &slots, const godot::Vector2 &origin, const godot::Transform2D &map) {
	for (godot::Transform2D &t : slots) {
		t.columns[0] = map.basis_xform(t.columns[0]);
		t.columns[1] = map.basis_xform(t.columns[1]);
		t.columns[2] = origin + map.basis_xform(t.columns[2] - origin);
	}
}

} // namespace BlastBullets2D
