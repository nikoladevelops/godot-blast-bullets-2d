#include "core/round_box2d.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

using namespace godot;

namespace BlastBullets2D {

RoundBox2D RoundBox2D::from_target(PhysicsServer2D *server, const RID &target, bool is_area, int shape_index) {
	// (A shape that is not there any more: nothing known.)
	if (shape_index < 0 || shape_index >= (is_area ? server->area_get_shape_count(target) : server->body_get_shape_count(target))) {
		return RoundBox2D();
	}
	const RID shape = is_area ? server->area_get_shape(target, shape_index) : server->body_get_shape(target, shape_index);
	const PhysicsServer2D::ShapeType type = server->shape_get_type(shape);
	const Variant data = server->shape_get_data(shape);
	const Transform2D pose = is_area
			? server->area_get_transform(target) * server->area_get_shape_transform(target, shape_index)
			: (Transform2D)server->body_get_state(target, PhysicsServer2D::BODY_STATE_TRANSFORM) * server->body_get_shape_transform(target, shape_index);
	switch (type) {
		case PhysicsServer2D::SHAPE_CIRCLE:
			return from_shape(type, Vector2((real_t)data, 0.0), pose);
		case PhysicsServer2D::SHAPE_RECTANGLE:
			return data.get_type() == Variant::VECTOR2 ? from_shape(type, data, pose) : RoundBox2D();
		case PhysicsServer2D::SHAPE_CAPSULE: {
			if (data.get_type() != Variant::VECTOR2) {
				return RoundBox2D();
			}
			// Height and radius in whatever order: a capsule is at least as high
			// as it is wide.
			const Vector2 v = data;
			return from_shape(type, Vector2(MIN(v.x, v.y), MAX(v.x, v.y)), pose);
		}
		case PhysicsServer2D::SHAPE_CONVEX_POLYGON:
		case PhysicsServer2D::SHAPE_CONCAVE_POLYGON: {
			if (data.get_type() != Variant::PACKED_VECTOR2_ARRAY) {
				return RoundBox2D();
			}
			const PackedVector2Array points = data;
			if (points.is_empty()) {
				return RoundBox2D();
			}
			Vector2 lo = points[0];
			Vector2 hi = lo;
			for (const Vector2 &p : points) {
				lo = Vector2(MIN(lo.x, p.x), MIN(lo.y, p.y));
				hi = Vector2(MAX(hi.x, p.x), MAX(hi.y, p.y));
			}
			return from_bounds(Rect2(lo, hi - lo), pose);
		}
		default:
			return RoundBox2D();
	}
}

} // namespace BlastBullets2D
