#include "laser/laser_mesh2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <cstring>

namespace BlastBullets2D {

namespace {

template <typename Packed, typename T>
Packed packed_copy(const std::vector<T> &from) {
	Packed out;
	out.resize((int64_t)from.size());
	if (!from.empty()) {
		std::memcpy(out.ptrw(), from.data(), from.size() * sizeof(T));
	}
	return out;
}

} // namespace

void LaserMesh2D::draw_on(const RID &item, const RID &texture) const {
	if (indices.empty()) {
		return;
	}
	RenderingServer::get_singleton()->canvas_item_add_triangle_array(item, packed_copy<PackedInt32Array>(indices), packed_copy<PackedVector2Array>(points), packed_copy<PackedColorArray>(colors), packed_copy<PackedVector2Array>(uvs), PackedInt32Array(), PackedFloat32Array(), texture);
}

Dictionary LaserMesh2D::describe() const {
	Dictionary out;
	out["points"] = packed_copy<PackedVector2Array>(points);
	out["uvs"] = packed_copy<PackedVector2Array>(uvs);
	out["colors"] = packed_copy<PackedColorArray>(colors);
	out["indices"] = packed_copy<PackedInt32Array>(indices);
	return out;
}

} // namespace BlastBullets2D
