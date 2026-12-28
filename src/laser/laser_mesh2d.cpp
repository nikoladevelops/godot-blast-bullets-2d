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

// Between the last two sections of `values` as many more as there are shares.
template <typename T>
void spread(std::vector<T> &values, const std::vector<double> &shares, size_t across) {
	const size_t last = values.size() - across;
	const size_t more = shares.size() * across;
	values.resize(values.size() + more);
	for (size_t i = 0; i < across; ++i) {
		const T from = values[last - across + i];
		const T to = values[last + i];
		for (size_t k = 0; k < shares.size(); ++k) {
			values[last + k * across + i] = from.lerp(to, (real_t)shares[k]);
		}
		values[last + more + i] = to;
	}
}

} // namespace

void LaserMesh2D::join(int across) {
	const size_t size = (size_t)across;
	size_t section = points.size() - size;
	size_t sections = 1;
	if (cuts != nullptr) {
		shares.clear();
		cuts->between(grounds[section - size], grounds[section], [this](double share) { shares.push_back(share); });
		if (!shares.empty()) {
			sections += shares.size();
			if (uvs.size() == points.size()) {
				spread(uvs, shares, size);
			}
			spread(points, shares, size);
			spread(colors, shares, size);
			spread(grounds, shares, size);
		}
	}
	for (; sections > 0; --sections, section += size) {
		for (int i = 0; i + 1 < across; ++i) {
			const int32_t to = (int32_t)section + i;
			const int32_t from = to - across;
			const int32_t quad[6] = { from, from + 1, to, from + 1, to + 1, to };
			indices.insert(indices.end(), quad, quad + 6);
		}
	}
}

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
