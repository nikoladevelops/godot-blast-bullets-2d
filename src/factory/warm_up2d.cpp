#include "factory/warm_up2d.hpp"
#include "core/upright_quad2d.hpp"

#include "combat/bullet_explosion2d.hpp"
#include "combat/status_paint2d.hpp"
#include "core/transform_math2d.hpp"
#include "data/bullet_pickup_data2d.hpp"
#include "data/bullet_split_data2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "data/effect_layer_data2d.hpp"
#include "data/laser_data2d.hpp"
#include "data/laser_effect_data2d.hpp"
#include "look/look_instance2d.hpp"
#include "look/look_library2d.hpp"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/canvas_item_material.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

// ---- What there is to make ready ------------------------------------------------------

void WarmUpList2D::add_frames(const Ref<SpriteFrames> &of, const StringName &animation, bool whiten) {
	if (of.is_valid()) {
		frames.push_back({ of, animation, whiten });
	}
}

void WarmUpList2D::add_layer(const EffectLayerData2D &layer) {
	add_frames(layer.sprite_frames, layer.animation, layer.override_frame_color);
	materials.emplace_back(layer.material, DrawnAs2D::COLORED_BULLETS);
}

void WarmUpList2D::add_hits(const HitPayload2D &hits) {
	for (int64_t i = 0; i < hits.hit_statuses.size(); ++i) {
		add(hits.hit_statuses[i]);
	}
	add(hits.explosion);
}

bool WarmUpList2D::add(const Ref<Resource> &resource, bool colored) {
	Resource *given = resource.ptr();
	if (const BulletVolleyData2D *data = Object::cast_to<BulletVolleyData2D>(given)) {
		add_frames(data->shown_frames(), data->animation, false);
		colored = colored || data->wants_bullet_colors();
		const bool is_tinted = data->self_modulate != Color(1, 1, 1, 1) || data->modulate_ramp.is_valid() || data->fade_in_sec > 0.0 || data->fade_out_sec > 0.0;
		if (data->look.is_valid()) {
			looks.push_back({ data->look, data->texture_rotation_radians, colored, is_tinted });
		} else {
			if (is_tinted) {
				tinted.push_back(data->material);
			}
			materials.emplace_back(data->material, colored ? DrawnAs2D::COLORED_BULLETS : DrawnAs2D::BULLETS);
		}
		for (int64_t i = 0; i < data->effect_layers.size(); ++i) {
			const Ref<EffectLayerData2D> layer = data->effect_layers[i];
			if (layer.is_valid()) {
				add_layer(**layer);
			}
		}
		add_hits(data->hits);
		return true;
	}
	if (const BulletSplitData2D *data = Object::cast_to<BulletSplitData2D>(given)) {
		const TypedArray<BulletSplitStage2D> stages = data->get_stages();
		for (int64_t i = 0; i < stages.size(); ++i) {
			const Ref<BulletSplitStage2D> stage = stages[i];
			if (stage.is_valid() && stage->get_child_data().is_valid()) {
				add(stage->get_child_data(), colored); // the pieces keep their bullet's color
			}
		}
		return true;
	}
	if (BulletPickupData2D *data = Object::cast_to<BulletPickupData2D>(given)) {
		add(data->get_collect_effect());
		return add(data->volley_data());
	}
	if (const LaserData2D *data = Object::cast_to<LaserData2D>(given)) {
		add_frames(data->body_frames, StringName(), false);
		materials.emplace_back(data->body_material, DrawnAs2D::BEAM);
		if (data->body_look.is_valid()) {
			beam_looks.push_back(data->body_look);
		}
		if (data->lightning.is_valid()) {
			arcs.push_back(data->lightning);
		}
		for (const Ref<LaserSpriteLook2D> &sprite : data->looks) {
			if (sprite.is_valid()) {
				add_frames(sprite->frames, sprite->animation, false);
				materials.emplace_back(sprite->material, DrawnAs2D::SPRITE);
			}
		}
		for (int64_t i = 0; i < data->effects.size(); ++i) {
			const Ref<LaserEffectData2D> effect = data->effects[i];
			if (effect.is_valid()) {
				add(effect);
			}
		}
		add_hits(data->hits);
		return true;
	}
	if (const LaserEffectData2D *data = Object::cast_to<LaserEffectData2D>(given)) {
		if (data->effect.is_valid()) {
			add_layer(**data->effect);
		}
		if (data->burst.is_valid()) {
			bursts.push_back(data->burst);
		}
		return true;
	}
	if (BulletStatus2D *data = Object::cast_to<BulletStatus2D>(given)) {
		if (known.insert((uint64_t)data->get_instance_id()).second) {
			const BulletStatus2D::Settings &s = data->read();
			if (s.surface != BulletStatus2D::SURFACE_NONE && s.surface_strength > 0.0) {
				surfaces.emplace_back(data);
				// A shell uses INSTANCE_CUSTOM and its own shader variant.
				if (s.bullet_shell_scale > 0.0 && s.surface_cover > 0.0 && s.surface_color.a > 0.0f) {
					materials.emplace_back(StatusPaint2D::shell_material(Ref<BulletStatus2D>(data)), DrawnAs2D::LOOK_BULLETS);
				}
			}
			for (int64_t i = 0; i < s.bursts.size(); ++i) {
				add(s.bursts[i]);
			}
			add(s.end_explosion);
			add(s.death_explosion);
			add(s.bullet_split);
		}
		return true;
	}
	if (const BulletExplosion2D *data = Object::cast_to<BulletExplosion2D>(given)) {
		if (known.insert((uint64_t)data->get_instance_id()).second) {
			const BulletExplosion2D::Settings &s = data->read();
			for (int64_t i = 0; i < s.bursts.size(); ++i) {
				add(s.bursts[i]);
			}
			for (int64_t i = 0; i < s.statuses.size(); ++i) {
				add(s.statuses[i]);
			}
			add(s.fragments);
		}
		return true;
	}
	if (const EffectLayerData2D *data = Object::cast_to<EffectLayerData2D>(given)) {
		add_layer(*data);
		return true;
	}
	if (BulletLook2D *data = Object::cast_to<BulletLook2D>(given)) {
		looks.push_back({ Ref<BulletLook2D>(data), 0.0, colored, false });
		return true;
	}
	if (LookBurst2D *data = Object::cast_to<LookBurst2D>(given)) {
		bursts.emplace_back(data);
		return true;
	}
	if (LaserBodyLook2D *data = Object::cast_to<LaserBodyLook2D>(given)) {
		beam_looks.emplace_back(data);
		return true;
	}
	if (LaserLightning2D *data = Object::cast_to<LaserLightning2D>(given)) {
		arcs.emplace_back(data);
		return true;
	}
	return false;
}

// ---- Drawing it once ------------------------------------------------------------------

namespace {
constexpr size_t MOST_KNOWN = 4096; // past it everything is new again: one more unseen drawing each
constexpr uint64_t FRAMES_SHOWN = 3;

// What a renderer compiles for a material: its shader, or how Godot's own is
// set up (0: the plain one).
uint64_t shader_of(const Ref<Material> &material) {
	if (const ShaderMaterial *painted = Object::cast_to<ShaderMaterial>(material.ptr())) {
		const Ref<Shader> shader = painted->get_shader();
		return shader.is_valid() ? (uint64_t)shader->get_instance_id() : 0;
	}
	if (const CanvasItemMaterial *plain = Object::cast_to<CanvasItemMaterial>(material.ptr())) {
		return (uint64_t)plain->get_blend_mode() * 8 + (uint64_t)plain->get_light_mode();
	}
	return 0;
}

Ref<Material> stand_in_for(const Ref<Material> &material) {
	if (const ShaderMaterial *painted = Object::cast_to<ShaderMaterial>(material.ptr())) {
		Ref<ShaderMaterial> own;
		own.instantiate();
		own->set_shader(painted->get_shader());
		return own;
	}
	const CanvasItemMaterial *plain = Object::cast_to<CanvasItemMaterial>(material.ptr());
	Ref<CanvasItemMaterial> own;
	own.instantiate();
	own->set_blend_mode(plain->get_blend_mode());
	own->set_light_mode(plain->get_light_mode());
	return own;
}

// Far outside, a thousandth of a pixel long and transparent.
const Vector2 NOWHERE(-1.0e6f, -1.0e6f);
constexpr float NEARLY_NOTHING = 1.0e-3f;
constexpr float FILLED = 4.0f; // pixels, as transparent
const Color UNSEEN(0.0f, 0.0f, 0.0f, 0.0f);

Ref<MultiMesh> one_unseen_bullet(const Ref<Mesh> &mesh, bool colored, bool look) {
	Ref<MultiMesh> bullets;
	bullets.instantiate();
	bullets->set_transform_format(MultiMesh::TRANSFORM_2D);
	bullets->set_use_colors(colored);
	bullets->set_use_custom_data(look);
	bullets->set_mesh(mesh);
	bullets->set_instance_count(1);
	PackedFloat32Array floats;
	floats.resize(8 + (colored ? 4 : 0) + (look ? 4 : 0));
	floats.fill(0.0f); // its color too
	float *out = floats.ptrw();
	write_look_pose2d(out, Vector2(NEARLY_NOTHING, 0.0f), Vector2(0.0f, NEARLY_NOTHING), NOWHERE, Vector2());
	if (look) {
		write_look_custom2d(out + (colored ? 12 : 8), Vector2(), 0.0f, false, 0);
	}
	bullets->set_buffer(floats);
	return bullets;
}

// As most pictures of a game are imported: four channels, no mipmaps.
Ref<Texture2D> clear_picture() {
	const Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image->fill(UNSEEN);
	return ImageTexture::create_from_image(image);
}

Ref<Mesh> flat_triangle(bool textured) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = PackedVector2Array({ Vector2(), Vector2(1, 0), Vector2(0, 1) });
	arrays[Mesh::ARRAY_COLOR] = PackedColorArray({ UNSEEN, UNSEEN, UNSEEN });
	arrays[Mesh::ARRAY_INDEX] = PackedInt32Array({ 0, 1, 2 });
	if (textured) {
		arrays[Mesh::ARRAY_TEX_UV] = PackedVector2Array({ Vector2(), Vector2(), Vector2() });
	}
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), Mesh::ARRAY_FLAG_USE_2D_VERTICES);
	return mesh;
}
} // namespace

void DrawWarmUp2D::draw_once(CanvasItem *parent, const Ref<Material> &material, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh) {
	draw(parent, material, as, at_once, mesh, false);
}

void DrawWarmUp2D::fill_once(CanvasItem *parent, const Ref<Shader> &shader, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh) {
	Ref<ShaderMaterial> painted;
	painted.instantiate();
	painted->set_shader(shader);
	draw(parent, painted, as, at_once, mesh, true);
}

// In the middle of what the player sees now, wherever the camera went.
void DrawWarmUp2D::place(const CanvasItem *parent, const Item &item) {
	if (!item.fills || !parent->is_inside_tree()) {
		return;
	}
	const Transform2D shown = parent->get_global_transform_with_canvas();
	if (shown.determinant() != 0.0f) {
		RenderingServer::get_singleton()->canvas_item_set_transform(item.item, shown.affine_inverse() * Transform2D(0.0f, parent->get_viewport_rect().get_center()));
	}
}

void DrawWarmUp2D::draw(CanvasItem *parent, const Ref<Material> &material, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh, bool fills) {
	if (drawn.size() >= MOST_KNOWN) {
		drawn.clear();
	}
	const uint64_t shader = shader_of(material);
	if (!drawn.emplace(shader, (uint8_t)as).second) {
		return;
	}
#ifdef DEBUG_ENABLED
	prepared.emplace(shader, (uint8_t)as);
#endif
	RenderingServer *rs = RenderingServer::get_singleton();
	Item made;
	made.since = Engine::get_singleton()->get_process_frames();
	made.waits = !at_once;
	made.item = rs->canvas_item_create();
	rs->canvas_item_set_visible(made.item, at_once);
	rs->canvas_item_set_parent(made.item, parent->get_canvas_item());
	rs->canvas_item_set_interpolated(made.item, false);
	// It stands outside of every screen: Godot must not leave it out for that.
	const AABB everywhere = never_culled_aabb2d();
	rs->canvas_item_set_custom_rect(made.item, true, Rect2(everywhere.position.x, everywhere.position.y, everywhere.size.x, everywhere.size.y));
	made.fills = fills;
	const Vector2 at = fills ? Vector2() : NOWHERE;
	const float size = fills ? FILLED : NEARLY_NOTHING;
	place(parent, made);
	if (shader != 0) {
		made.material = stand_in_for(material);
		if (fills) {
			Object::cast_to<ShaderMaterial>(made.material.ptr())->set_shader_parameter("bb_noise", LookLibrary2D::get()->noise());
		}
		rs->canvas_item_set_material(made.item, made.material->get_rid());
	}
	if (fills && (as == DrawnAs2D::SPRITE || as == DrawnAs2D::TEXTURED_POLYGON || as == DrawnAs2D::MESH)) {
		made.picture = clear_picture();
	}
	const RID picture = made.picture.is_valid() ? made.picture->get_rid() : RID();
	switch (as) {
		case DrawnAs2D::BULLETS:
		case DrawnAs2D::COLORED_BULLETS:
		case DrawnAs2D::LOOK_BULLETS:
		case DrawnAs2D::COLORED_LOOK_BULLETS: {
			made.mesh = mesh;
			if (made.mesh.is_null()) {
				made.mesh = make_upright_quad2d(Vector2(1, 1));
			}
			made.bullets = one_unseen_bullet(made.mesh, as == DrawnAs2D::COLORED_BULLETS || as == DrawnAs2D::COLORED_LOOK_BULLETS,
					as == DrawnAs2D::LOOK_BULLETS || as == DrawnAs2D::COLORED_LOOK_BULLETS);
			rs->canvas_item_add_multimesh(made.item, made.bullets->get_rid());
		} break;
		case DrawnAs2D::BEAM: {
			const Vector2 right(NEARLY_NOTHING, 0.0f);
			const Vector2 down(0.0f, NEARLY_NOTHING);
			rs->canvas_item_add_triangle_array(made.item, PackedInt32Array({ 0, 1, 2 }), PackedVector2Array({ NOWHERE, NOWHERE + right, NOWHERE + down }), PackedColorArray({ UNSEEN, UNSEEN, UNSEEN }), PackedVector2Array({ Vector2(), Vector2(), Vector2() }));
		} break;
		case DrawnAs2D::SPRITE:
			if (fills) {
				rs->canvas_item_add_texture_rect(made.item, Rect2(at, Vector2(size, size)), picture);
			} else {
				rs->canvas_item_add_rect(made.item, Rect2(at, Vector2(size, size)), UNSEEN);
			}
			break;
		case DrawnAs2D::CIRCLE:
			rs->canvas_item_add_circle(made.item, at, size, UNSEEN);
			break;
		case DrawnAs2D::POLYGON:
		case DrawnAs2D::TEXTURED_POLYGON:
			made.mesh = flat_triangle(as == DrawnAs2D::TEXTURED_POLYGON);
			rs->canvas_item_add_mesh(made.item, made.mesh->get_rid(), Transform2D(0.0f, Vector2(size, size), 0.0f, at), UNSEEN, picture);
			break;
		case DrawnAs2D::MESH:
			made.mesh = mesh;
			if (made.mesh.is_null()) {
				made.mesh = make_upright_quad2d(Vector2(1, 1));
			}
			if (fills) { // a mesh has its own size
				const AABB box = made.mesh->get_aabb();
				const float longest = std::max(box.size.x, box.size.y);
				const float scale = longest > 0.0f ? size / longest : size;
				rs->canvas_item_add_mesh(made.item, made.mesh->get_rid(), Transform2D(0.0f, Vector2(scale, scale), 0.0f, -scale * Vector2(box.position.x, box.position.y)), UNSEEN, picture);
				break;
			}
			rs->canvas_item_add_mesh(made.item, made.mesh->get_rid(), Transform2D(0.0f, Vector2(NEARLY_NOTHING, NEARLY_NOTHING), 0.0f, NOWHERE), UNSEEN);
			break;
		case DrawnAs2D::KINDS:
			break;
	}
	items.push_back(std::move(made));
}

void DrawWarmUp2D::step(const CanvasItem *parent) {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	std::vector<Item> over; // dropped last: a farewell may ask for more
	for (size_t i = 0; i < items.size();) {
		Item &item = items[i];
		if (!item.waits && frame - item.since >= FRAMES_SHOWN) {
			RenderingServer::get_singleton()->free_rid(item.item);
			over.push_back(std::move(item));
			items.erase(items.begin() + (ptrdiff_t)i);
			continue;
		}
		if (item.waits && frame != last_turn) {
			last_turn = frame;
			item.waits = false;
			item.since = frame;
			RenderingServer::get_singleton()->canvas_item_set_visible(item.item, true);
		}
		if (!item.waits) {
			place(parent, item);
		}
		++i;
	}
}

void DrawWarmUp2D::forget(uint64_t shader) {
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	std::vector<Item> over;
	for (size_t i = 0; i < items.size();) {
		Item &item = items[i];
		if (shader_of(item.material) == shader && (item.waits || item.since == frame)) {
			RenderingServer::get_singleton()->free_rid(item.item);
			over.push_back(std::move(item));
			items.erase(items.begin() + (ptrdiff_t)i);
			continue;
		}
		++i;
	}
}

void DrawWarmUp2D::clear() {
	std::vector<Item> over;
	over.swap(items);
	drawn.clear();
	for (const Item &item : over) {
		RenderingServer::get_singleton()->free_rid(item.item);
	}
}

} // namespace BlastBullets2D
