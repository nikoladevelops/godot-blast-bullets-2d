#pragma once

#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/variant/rid.hpp>

namespace BlastBullets2D {
using namespace godot;

// The shape query the bullets' stops at targets share (one per factory: a
// query and a box per volley would be made for every fast shot).
class SweepQuery2D {
public:
	SweepQuery2D() = default;
	SweepQuery2D(const SweepQuery2D &) = delete;
	SweepQuery2D &operator=(const SweepQuery2D &) = delete;
	~SweepQuery2D() {
		if (box_shape.is_valid() && PhysicsServer2D::get_singleton() != nullptr) {
			PhysicsServer2D::get_singleton()->free_rid(box_shape);
		}
	}

	const Ref<PhysicsShapeQueryParameters2D> &query() {
		if (parameters.is_null()) {
			parameters.instantiate();
			box_shape = PhysicsServer2D::get_singleton()->rectangle_shape_create();
		}
		return parameters;
	}
	// The next query asks for a box of these half extents.
	void set_box(const Vector2 &half_extents, const Transform2D &pose) {
		PhysicsServer2D::get_singleton()->shape_set_data(box_shape, half_extents);
		parameters->set_shape_rid(box_shape);
		parameters->set_transform(pose);
	}

private:
	Ref<PhysicsShapeQueryParameters2D> parameters;
	RID box_shape;
};

} // namespace BlastBullets2D
