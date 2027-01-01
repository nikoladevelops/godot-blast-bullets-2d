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

Color saturate(const Color &color, double saturation) {
	if (saturation == 1.0) {
		return color;
	}
	const float gray = color.r * 0.3f + color.g * 0.59f + color.b * 0.11f;
	const auto moved = [&](float value) { return std::max(gray + (value - gray) * (float)saturation, 0.0f); };
	return Color(moved(color.r), moved(color.g), moved(color.b), color.a);
}

// How a layer takes the color of its bullet (BulletVolley2D's bullet colors).
enum Dye : int {
	DYE_HUE = 0, // its light and dark in the bullet's hue
	DYE_TINT = 1, // multiplied: textures, and what has no color to replace
	DYE_NONE = 2, // keep_colors
};

struct Row {
	Color colors[COLOR_STEPS];
	float brightest = 1.0f;
	int dye = DYE_HUE;
};

// A layer's gradient the way the shader reads it: the look's colors baked in,
// nothing over 1 (what is brighter moves into the layer's brightness).
Row bake_row(const LookLayerPlan2D &plan, const LookColoring2D &coloring) {
	Row row;
	const bool textured = look_picture_info2d(plan.picture).source == LookPictureInfo2D::TEXTURE;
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
			color = saturate(turn_hue(color, coloring.hue_shift_degrees), coloring.saturation);
		}
	}
	richest = 0.0f;
	for (const Color &color : row.colors) {
		richest = std::max(richest, color.get_s());
	}
	row.dye = plan.keep_colors ? DYE_NONE : (textured || richest < 0.15f ? DYE_TINT : DYE_HUE);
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

// Gives every layer with own code its place in `r_own` and takes the code away
// from a layer whose code draws no picture.
void collect_own_code(std::vector<LookLayerPlan2D> &r_plans, Ref<ShaderInclude> &r_whole, LookLibrary2D &library, LookOwnCode2D &r_own, std::vector<Ref<ShaderInclude>> &r_codes) {
	r_own = LookOwnCode2D();
	r_codes.clear();
	for (LookLayerPlan2D &plan : r_plans) {
		plan.own_code = -1;
		if (plan.shader.is_valid() && library.has_given_up_on(look_code_of2d(plan.shader))) {
			plan.shader.unref();
		}
		if (plan.shader.is_valid()) {
			const auto known = std::find(r_codes.begin(), r_codes.end(), plan.shader);
			if (known != r_codes.end()) {
				plan.own_code = (int)(known - r_codes.begin());
			} else if (look_code_defines2d(look_code_of2d(plan.shader), "look_picture")) {
				plan.own_code = (int)r_codes.size();
				r_codes.push_back(plan.shader);
				r_own.pictures.push_back(look_code_of2d(plan.shader));
			} else {
				library.complain(plan.shader, "has no function \"vec4 look_picture(vec2 spot, float time, float seed, inout float heat)\": the layer draws Soft.");
				plan.shader.unref();
			}
		}
	}
	if (r_whole.is_valid() && library.has_given_up_on(look_code_of2d(r_whole))) {
		r_whole.unref();
	}
	if (r_whole.is_valid()) {
		r_own.whole = look_code_of2d(r_whole);
		r_own.colors = look_code_defines2d(r_own.whole, "look_color");
		r_own.moves = look_code_defines2d(r_own.whole, "look_move");
		if (!r_own.colors && !r_own.moves) {
			library.complain(r_whole, "has neither \"vec4 look_color(vec4 color, vec2 spot, float time, float seed)\" nor \"vec2 look_move(vec2 spot, float time, float seed)\": the look is drawn without it.");
		}
	}
}

// Whether a piece of own code compiles with nothing next to it.
bool works_alone(const LookOwnCode2D &own, LookLibrary2D &library) {
	LookFeatures2D plain;
	plain.kinds = 1 << LookLayerPlan2D::BODY;
	plain.layers = 1;
	return LookLibrary2D::is_working(library.shader(plain, own));
}

// The shader for these layers. Own code that does not compile is left out (one
// error says which), so a typo never costs the bullets their picture.
Ref<Shader> settle_shader(std::vector<LookLayerPlan2D> &r_plans, const LookColoring2D &coloring, LookFeatures2D &r_features, LookLibrary2D &library) {
	Ref<ShaderInclude> whole = coloring.shader;
	LookOwnCode2D own;
	std::vector<Ref<ShaderInclude>> codes;
	const auto drop = [&r_plans](const std::vector<Ref<ShaderInclude>> &broken) {
		for (LookLayerPlan2D &plan : r_plans) {
			if (std::find(broken.begin(), broken.end(), plan.shader) != broken.end()) {
				plan.shader.unref();
			}
		}
	};
	Ref<Shader> shader; // MSVC leaks one that is declared in the loop (check_portability.py, 6)
	while (true) {
		collect_own_code(r_plans, whole, library, own, codes);
		String together; // of several pieces
		if (codes.size() + (whole.is_valid() ? 1 : 0) > 1) {
			for (const Ref<ShaderInclude> &code : codes) {
				together += look_code_of2d(code) + String("\n");
			}
			together += own.whole;
			if (library.has_given_up_on(together)) {
				drop(codes);
				whole.unref();
				collect_own_code(r_plans, whole, library, own, codes);
			}
		}
		r_features.kinds = 0;
		r_features.pictures = 0;
		for (LookLayerPlan2D &plan : r_plans) {
			if (look_picture_info2d(plan.picture).source == LookPictureInfo2D::OWN && plan.own_code < 0) {
				plan.picture = LookLayer2D::PICTURE_SOFT;
			}
			r_features.kinds |= 1 << plan.kind;
			if (plan.kind != LookLayerPlan2D::TAIL) {
				r_features.pictures |= 1ull << plan.picture;
			}
		}
		shader = library.shader(r_features, own);
		if (own.is_empty() || LookLibrary2D::is_working(shader)) {
			return shader;
		}
		std::vector<Ref<ShaderInclude>> broken;
		for (const Ref<ShaderInclude> &code : codes) {
			LookOwnCode2D alone;
			alone.pictures.push_back(look_code_of2d(code));
			if (!works_alone(alone, library)) {
				library.complain(code, "does not compile (Godot's own message is above): the layer draws Soft.");
				library.give_up_on(look_code_of2d(code));
				broken.push_back(code);
			}
		}
		bool whole_is_broken = false;
		if (own.colors || own.moves) {
			LookOwnCode2D alone = own;
			alone.pictures.clear();
			if (!works_alone(alone, library)) {
				library.complain(whole, "does not compile (Godot's own message is above): the look is drawn without it.");
				library.give_up_on(own.whole);
				whole.unref();
				whole_is_broken = true;
			}
		}
		if (broken.empty() && !whole_is_broken) {
			library.complain(codes.empty() ? whole : codes.front(), "does not compile together with the other shader code of the look (the same name in two of them?): the look is drawn without any of it.");
			library.give_up_on(together);
			broken = codes;
			whole.unref();
		}
		drop(broken);
	}
}

} // namespace

int LookPaint2D::MeshLayer::drawn(double detail) const {
	return decorative && detail < 1.0 ? std::max(1, (int)std::round(quads * detail)) : quads;
}

void LookPaint2D::set_detail(double value) {
	const double before = detail;
	detail = value;
	if (value == before || std::none_of(layout.begin(), layout.end(), [&](const MeshLayer &layer) { return layer.drawn(before) != layer.drawn(value); })) {
		return;
	}
	// All drawings hold this same generated mesh. Replacing its surface
	// normally emits changed, which could run scripts midway through the list.
	const bool blocked = mesh->is_blocking_signals();
	mesh->set_block_signals(true);
	build_mesh();
	mesh->set_block_signals(blocked);
}

// Every quad is a unit square around the middle; UV says which layer and which
// of its quads it is (look/look_shader2d.cpp, vertex()).
void LookPaint2D::build_mesh() {
	PackedVector2Array points;
	PackedVector2Array uvs;
	PackedInt32Array indexes;
	for (size_t l = 0; l < layout.size(); ++l) {
		const MeshLayer &plan = layout[l];
		const Vector2 base((float)l * 2.0f, 0.0f);
		if (plan.custom) {
			// The mesh's own shape, brought to the size of a unit square.
			const Array &arrays = *plan.custom;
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
		const int count = plan.drawn(detail);
		for (int i = 0; i < count; ++i) {
			// Keep the last original slot of each interval. The last particle
			// wraps to age zero first when a bullet is born.
			const int q = count == plan.quads ? i : (int)((int64_t)(i + 1) * plan.quads / count) - 1;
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
		if (plan.picture == LookLayer2D::PICTURE_OWN_TEXTURE && plan.texture.is_null()) {
			plans.back().picture = LookLayer2D::PICTURE_SOFT; // nothing chosen yet
		}
	}

	quads = 0;
	lasts_sec = 0.0;
	streams_sec = 0.0;
	LookFeatures2D features;
	features.mode = mode;
	features.layers = std::max((int)plans.size(), 1);
	features.gradient_mode = coloring.gradient.is_valid() ? coloring.gradient_mode : 0;
	features.hue = coloring.hue_random_degrees != 0.0 || coloring.hue_cycle_degrees != 0.0;
	for (const LookLayerPlan2D &plan : plans) {
		features.hue = features.hue || plan.v[LOOK_ROW_LIGHT][2] != 0.0f;
		if (plan.kind == LookLayerPlan2D::TAIL) {
			streams_sec = std::max(streams_sec, 1.0);
		} else if (plan.kind == LookLayerPlan2D::PARTICLES && plan.v[LOOK_ROW_MORE][3] < 1.0f) {
			streams_sec = std::max(streams_sec, LOOK_CLOCK_SEC2D / (double)plan.v[LOOK_ROW_LIFE][0]);
		}
	}
	features.leaves_behind = streams_sec > 0.0;
	std::vector<Ref<Texture2D>> own_textures;
	std::vector<int> texture_slots;
	for (const LookLayerPlan2D &plan : plans) {
		int slot = 0;
		if (plan.picture == LookLayer2D::PICTURE_OWN_TEXTURE) {
			const Ref<Texture2D> drawn = bake(plan.texture);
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
		texture_slots.push_back(slot);
	}
	features.own_textures = (int)own_textures.size();
	const Ref<Shader> shader = settle_shader(plans, coloring, features, library);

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
		what.set((int64_t)l * 4 + 1, plan.own_code >= 0 ? 200 + plan.own_code : look_picture_number2d(plan.picture));
		what.set((int64_t)l * 4 + 2, plan.quads);
		what.set((int64_t)l * 4 + 3, texture_slots[l] + 8 * row.dye);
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
			color = saturate(turn_hue(coloring.recolor ? dye(color, coloring.color, false) : color, coloring.hue_shift_degrees), coloring.saturation);
			*pixel++ = to_byte(color.r);
			*pixel++ = to_byte(color.g);
			*pixel++ = to_byte(color.b);
			*pixel++ = 255;
		}
	}
	if (material->get_shader() != shader) {
		material->set_shader(shader);
	}
	if (now_shape != shape) {
		layout.clear();
		layout.reserve(plans.size());
		for (const LookLayerPlan2D &plan : plans) {
			layout.push_back({ plan.quads, plan.kind == LookLayerPlan2D::PARTICLES || plan.kind == LookLayerPlan2D::SATELLITES, std::nullopt });
			if (plan.mesh.is_valid() && plan.mesh->get_surface_count() > 0) {
				layout.back().custom = plan.mesh->surface_get_arrays(0);
			}
		}
		build_mesh();
		shape = now_shape;
	}
	material->set_shader_parameter("bb_layer", numbers);
	material->set_shader_parameter("bb_what", what);
	material->set_shader_parameter("bb_colors", ImageTexture::create_from_image(Image::create_from_data(COLOR_STEPS, rows, false, Image::FORMAT_RGBA8, pixels)));
	material->set_shader_parameter("bb_color_rows", (double)rows);
	material->set_shader_parameter("bb_look", Vector4((real_t)coloring.size, (real_t)Math::deg_to_rad(coloring.hue_random_degrees), (real_t)Math::deg_to_rad(std::round(coloring.hue_cycle_degrees / 360.0 * LOOK_CLOCK_SEC2D) * 360.0 / LOOK_CLOCK_SEC2D), (real_t)coloring.brightness));
	material->set_shader_parameter("bb_sweep", Vector4((real_t)coloring.gradient_length, (real_t)(std::round(coloring.gradient_speed * LOOK_CLOCK_SEC2D) / LOOK_CLOCK_SEC2D), (real_t)coloring.gradient_random, 0));
	material->set_shader_parameter("bb_shapes", library.shapes());
	material->set_shader_parameter("bb_noise", library.noise());
	for (size_t i = 0; i < own_textures.size(); ++i) {
		material->set_shader_parameter(vformat("bb_own_%d", (int64_t)i), own_textures[i]);
	}
}

void LookPaint2D::set_flash(double sec, double from, double to) {
	material->set_shader_parameter("bb_flash", Vector4((real_t)sec, (real_t)from, (real_t)to, 0));
	lasts_sec = std::max(lasts_sec, sec);
}

void LookPaint2D::set_parameters(const Dictionary &parameters) {
	for (const StringName &name : parameters_set) {
		if (!parameters.has(name) && !parameters.has(String(name))) {
			material->set_shader_parameter(name, Variant());
		}
	}
	parameters_set.clear();
	const Array names = parameters.keys();
	for (int64_t i = 0; i < names.size(); ++i) {
		material->set_shader_parameter(names[i], parameters[names[i]]);
		parameters_set.push_back(names[i]);
	}
}

} // namespace BlastBullets2D
