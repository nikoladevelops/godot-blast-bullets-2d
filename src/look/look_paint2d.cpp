#include "look/look_paint2d.hpp"

#include "core/color_math2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/packed_vector4_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int COLOR_STEPS = 64;

Color turn_hue(const Color &color, double degrees) {
	if (degrees == 0.0) {
		return color;
	}
	Color out = color;
	out.set_h((float)Math::fposmod((double)color.get_h() + degrees / 360.0, 1.0));
	return out;
}

// `color` in the hue of `tone`, its light and dark kept. A layer without any
// color of its own (smoke, `gray`) is simply dyed.
Color dye(const Color &color, const Color &tone, bool gray) {
	Color out;
	if (gray) {
		out = Color(color.r * tone.r, color.g * tone.g, color.b * tone.b);
	} else {
		out.set_hsv(tone.get_h(), color.get_s() * tone.get_s(), color.get_v() * tone.get_v());
	}
	out.a = color.a * tone.a;
	return out;
}

struct Row {
	Color colors[COLOR_STEPS];
	float brightest = 1.0f;
};

// A layer's gradient the way the shader reads it: the look's colors baked in,
// nothing over 1 (what is brighter moves into the layer's brightness).
Row bake_row(const LookLayerPlan2D &plan, const LookColoring2D &coloring) {
	Row row;
	const bool textured = picture_is_texture2d(plan.picture);
	const bool fades = plan.kind == LookLayerPlan2D::TAIL || plan.kind == LookLayerPlan2D::PARTICLES;
	float richest = 0.0f;
	for (int i = 0; i < COLOR_STEPS; ++i) {
		const float at = (float)i / (COLOR_STEPS - 1);
		Color color = plan.gradient.is_valid() ? plan.gradient->sample(at) : Color(1, 1, 1, fades ? 1.0f - at * at : (textured ? 1.0f : 1.0f - 0.3f * at));
		if (!color_is_finite2d(color)) {
			color = Color(0, 0, 0, 0);
		}
		row.colors[i] = Color(std::max(color.r, 0.0f), std::max(color.g, 0.0f), std::max(color.b, 0.0f), std::clamp(color.a, 0.0f, 1.0f));
		richest = std::max(richest, row.colors[i].get_s());
	}
	if (!plan.keep_colors) {
		for (int i = 0; i < COLOR_STEPS; ++i) {
			Color &color = row.colors[i];
			if (coloring.gradient.is_valid() && coloring.gradient_mode == BulletLook2D::GRADIENT_IN_EACH_PICTURE) {
				const Color over = coloring.gradient->sample((float)i / (COLOR_STEPS - 1));
				color = Color(over.r, over.g, over.b, color.a * over.a);
			}
			if (coloring.recolor) {
				color = dye(color, coloring.color, richest < 0.15f);
			}
			color = turn_hue(color, coloring.hue_shift_degrees);
		}
	}
	for (const Color &color : row.colors) {
		row.brightest = std::max({ row.brightest, color.r, color.g, color.b });
	}
	for (Color &color : row.colors) {
		color = Color(color.r / row.brightest, color.g / row.brightest, color.b / row.brightest, color.a);
	}
	return row;
}

uint8_t to_byte(float value) {
	return (uint8_t)(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

} // namespace

// Every quad is a unit square around the middle; UV says which layer and which
// of its quads it is (look/look_shader2d.cpp, vertex()).
void LookPaint2D::build_mesh(const std::vector<LookLayerPlan2D> &plans) {
	PackedVector2Array points;
	PackedVector2Array uvs;
	PackedInt32Array indexes;
	for (size_t l = 0; l < plans.size(); ++l) {
		const LookLayerPlan2D &plan = plans[l];
		const Vector2 base((float)l * 2.0f, 0.0f);
		if (plan.mesh.is_valid() && plan.mesh->get_surface_count() > 0) {
			// The mesh's own shape, brought to the size of a unit square.
			const Array arrays = plan.mesh->surface_get_arrays(0);
			const Variant vertices = arrays[Mesh::ARRAY_VERTEX];
			PackedVector2Array corners;
			if (vertices.get_type() == Variant::PACKED_VECTOR3_ARRAY) {
				const PackedVector3Array solid = vertices;
				for (int64_t i = 0; i < solid.size(); ++i) {
					corners.push_back(Vector2(solid[i].x, -solid[i].y)); // up in 3D is up here
				}
			} else if (vertices.get_type() == Variant::PACKED_VECTOR2_ARRAY) {
				corners = vertices;
			}
			real_t reach = 0.0f;
			for (int64_t i = 0; i < corners.size(); ++i) {
				reach = std::max({ reach, Math::abs(corners[i].x), Math::abs(corners[i].y) });
			}
			if (corners.size() >= 3 && reach > 0.0f && Math::is_finite(reach)) {
				const PackedVector2Array mapped = arrays[Mesh::ARRAY_TEX_UV];
				const PackedInt32Array order = arrays[Mesh::ARRAY_INDEX];
				const int32_t first = (int32_t)points.size();
				for (int64_t i = 0; i < corners.size(); ++i) {
					const Vector2 place = corners[i] * (0.5f / reach);
					const Vector2 uv = mapped.size() == corners.size() ? mapped[i] : place + Vector2(0.5f, 0.5f);
					points.push_back(place);
					uvs.push_back(base + uv.clamp(Vector2(), Vector2(1, 1)));
				}
				const int64_t count = order.is_empty() ? corners.size() : order.size();
				for (int64_t i = 0; i + 2 < count; i += 3) {
					for (int64_t k = i; k < i + 3; ++k) {
						indexes.push_back(first + (int32_t)(order.is_empty() ? k : order[k]));
					}
				}
				continue;
			}
		}
		for (int q = 0; q < plan.quads; ++q) {
			const int32_t first = (int32_t)points.size();
			for (const Vector2 &corner : { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) }) {
				points.push_back(corner - Vector2(0.5f, 0.5f));
				uvs.push_back(base + Vector2(0.0f, (float)q * 2.0f) + corner);
			}
			for (const int32_t k : { 0, 1, 2, 0, 2, 3 }) {
				indexes.push_back(first + k);
			}
		}
	}
	mesh->clear_surfaces();
	if (points.is_empty()) {
		return;
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = points;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_INDEX] = indexes;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), Mesh::ARRAY_FLAG_USE_2D_VERTICES);
}

void LookPaint2D::paint(const std::vector<LookLayerPlan2D> &all, const LookColoring2D &coloring, int mode, LookLibrary2D &library, const TextureBake &bake) {
	if (mesh.is_null()) {
		mesh.instantiate();
		material.instantiate();
	}
	std::vector<LookLayerPlan2D> plans;
	for (const LookLayerPlan2D &plan : all) {
		// A tail needs a flight behind it, a bullet's own texture a bullet.
		if (mode == LookFeatures2D::BURST && (plan.kind == LookLayerPlan2D::TAIL || plan.picture == LookLayer2D::PICTURE_BULLET_TEXTURE)) {
			continue;
		}
		if (mode == LookFeatures2D::AFTERGLOW && plan.picture == LookLayer2D::PICTURE_BULLET_TEXTURE) {
			continue;
		}
		if ((int)plans.size() == LookPaint2D::MAX_LAYERS) {
			UtilityFunctions::push_warning("BulletLook2D: a look or burst draws at most ", (int64_t)LookPaint2D::MAX_LAYERS, " layers, the rest is left out.");
			break;
		}
		plans.push_back(plan);
	}

	quads = 0;
	lasts_sec = 0.0;
	LookFeatures2D features;
	features.mode = mode;
	features.layers = std::max((int)plans.size(), 1);
	features.gradient_mode = coloring.gradient.is_valid() ? coloring.gradient_mode : 0;
	features.hue = coloring.hue_random_degrees != 0.0 || coloring.hue_cycle_degrees != 0.0;
	std::vector<Ref<Texture2D>> own_textures;
	const int rows = features.layers + (features.gradient_mode > 0 ? 1 : 0);
	PackedByteArray pixels;
	pixels.resize((int64_t)rows * COLOR_STEPS * 4);
	pixels.fill(255);
	uint8_t *pixel = pixels.ptrw();
	PackedVector4Array numbers;
	numbers.resize((int64_t)features.layers * LOOK_ROW_COUNT);
	PackedInt32Array what;
	what.resize((int64_t)features.layers * 4);
	what.fill(0);
	uint64_t now_shape = 1469598103934665603ull;
	const auto mix = [&now_shape](uint64_t value) {
		now_shape = (now_shape ^ value) * 1099511628211ull;
	};

	for (size_t l = 0; l < plans.size(); ++l) {
		const LookLayerPlan2D &plan = plans[l];
		features.kinds |= 1 << plan.kind;
		int slot = 0;
		if (plan.kind != LookLayerPlan2D::TAIL) {
			features.pictures |= 1u << plan.picture;
		}
		features.hue = features.hue || plan.v[LOOK_ROW_LIGHT][2] != 0.0f;
		if (plan.picture == LookLayer2D::PICTURE_OWN_TEXTURE) {
			const Ref<Texture2D> drawn = plan.texture.is_valid() ? bake(plan.texture) : Ref<Texture2D>(library.shapes());
			const auto known = std::find(own_textures.begin(), own_textures.end(), drawn);
			slot = (int)(known - own_textures.begin());
			if (known == own_textures.end()) {
				if (slot == LookFeatures2D::MAX_OWN_TEXTURES) {
					UtilityFunctions::push_warning("BulletLook2D: a look or burst draws at most ", (int64_t)LookFeatures2D::MAX_OWN_TEXTURES, " different own textures (put several pictures into one with texture_columns and texture_rows).");
					--slot;
				} else {
					own_textures.push_back(drawn);
				}
			}
		}
		const Row row = bake_row(plan, coloring);
		for (const Color &color : row.colors) {
			*pixel++ = to_byte(color.r);
			*pixel++ = to_byte(color.g);
			*pixel++ = to_byte(color.b);
			*pixel++ = to_byte(color.a);
		}
		for (int r = 0; r < LOOK_ROW_COUNT; ++r) {
			const float *v = plan.v[r];
			numbers.set((int64_t)l * LOOK_ROW_COUNT + r, Vector4(r == LOOK_ROW_LIGHT ? v[0] * row.brightest : v[0], v[1], v[2], v[3]));
		}
		what.set((int64_t)l * 4, plan.kind);
		what.set((int64_t)l * 4 + 1, plan.picture);
		what.set((int64_t)l * 4 + 2, plan.quads);
		what.set((int64_t)l * 4 + 3, slot);
		quads += plan.quads;
		mix((uint64_t)plan.kind << 32 | (uint64_t)plan.quads);
		mix(plan.mesh.is_valid() ? plan.mesh->get_instance_id() : 0);

		const float *life = plan.v[LOOK_ROW_LIFE];
		switch (plan.kind) {
			case LookLayerPlan2D::PARTICLES:
				lasts_sec = std::max(lasts_sec, LOOK_CLOCK_SEC2D / (double)life[0]);
				break;
			case LookLayerPlan2D::TAIL:
				lasts_sec = std::max(lasts_sec, 1.0);
				break;
			case LookLayerPlan2D::SATELLITES:
				lasts_sec = std::max(lasts_sec, 0.4);
				break;
			default:
				lasts_sec = std::max(lasts_sec, 0.1);
		}
	}
	if (features.gradient_mode > 0) {
		pixel = pixels.ptrw() + (int64_t)features.layers * COLOR_STEPS * 4;
		for (int i = 0; i < COLOR_STEPS; ++i) {
			Color color = coloring.gradient->sample((float)i / (COLOR_STEPS - 1));
			color = turn_hue(coloring.recolor ? dye(color, coloring.color, false) : color, coloring.hue_shift_degrees);
			*pixel++ = to_byte(color.r);
			*pixel++ = to_byte(color.g);
			*pixel++ = to_byte(color.b);
			*pixel++ = 255;
		}
	}
	features.own_textures = (int)own_textures.size();

	if (now_shape != shape) {
		build_mesh(plans);
		shape = now_shape;
	}
	material->set_shader(library.shader(features));
	material->set_shader_parameter("layer", numbers);
	material->set_shader_parameter("what", what);
	material->set_shader_parameter("colors", ImageTexture::create_from_image(Image::create_from_data(COLOR_STEPS, rows, false, Image::FORMAT_RGBA8, pixels)));
	material->set_shader_parameter("color_rows", (double)rows);
	material->set_shader_parameter("look", Vector4((real_t)coloring.size, (real_t)Math::deg_to_rad(coloring.hue_random_degrees), (real_t)Math::deg_to_rad(std::round(coloring.hue_cycle_degrees / 360.0 * LOOK_CLOCK_SEC2D) * 360.0 / LOOK_CLOCK_SEC2D), (real_t)coloring.brightness));
	material->set_shader_parameter("sweep", Vector4((real_t)coloring.gradient_length, (real_t)(std::round(coloring.gradient_speed * LOOK_CLOCK_SEC2D) / LOOK_CLOCK_SEC2D), (real_t)coloring.gradient_random, 0));
	material->set_shader_parameter("shapes", library.shapes());
	material->set_shader_parameter("noise", library.noise());
	for (size_t i = 0; i < own_textures.size(); ++i) {
		material->set_shader_parameter(vformat("own_%d", (int64_t)i), own_textures[i]);
	}
}

void LookPaint2D::set_flash(double sec, double from, double to) {
	material->set_shader_parameter("flash", Vector4((real_t)sec, (real_t)from, (real_t)to, 0));
	lasts_sec = std::max(lasts_sec, sec);
}

} // namespace BlastBullets2D
