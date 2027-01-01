#include "combat/painted_pictures2d.hpp"

#include "actor/bullet_character2d.hpp"
#include "combat/status_shader2d.hpp"
#include "core/cached_string_names2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "look/look_library2d.hpp"

#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/atlas_texture.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <algorithm>
#include <unordered_map>

using namespace godot;

namespace BlastBullets2D {

namespace {

// By the id of the shader: what its uniforms say it is.
std::unordered_map<uint64_t, int> &known_shaders() {
	static std::unordered_map<uint64_t, int> known;
	return known;
}

// The material a picture is drawn with; `r_lender`: whose it is.
Ref<Material> material_of(CanvasItem &picture, CanvasItem *&r_lender) {
	r_lender = &picture;
	while (r_lender != nullptr && r_lender->get_use_parent_material()) {
		r_lender = Object::cast_to<CanvasItem>(r_lender->get_parent());
	}
	return r_lender != nullptr ? r_lender->get_material() : Ref<Material>();
}

CanvasItem *picture_with(uint64_t id) {
	return Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(id)));
}

} // namespace

int PaintedPictures2D::overlays = 0;

std::unordered_map<uint64_t, PaintedPictures2D::Picture> &PaintedPictures2D::all() {
	static std::unordered_map<uint64_t, Picture> pictures;
	return pictures;
}

PaintedPictures2D::Picture *PaintedPictures2D::find(uint64_t id) {
	const auto at = all().find(id);
	return at != all().end() ? &at->second : nullptr;
}

void PaintedPictures2D::look_again() {
	known_shaders().clear();
}

PaintedPictures2D::Kind PaintedPictures2D::kind_of(const Ref<Material> &material) {
	if (material.is_null()) {
		return KIND_PLAIN;
	}
	const ShaderMaterial *own = Object::cast_to<ShaderMaterial>(material.ptr());
	const Ref<Shader> shader = own != nullptr ? own->get_shader() : Ref<Shader>();
	if (shader.is_null()) {
		return KIND_OTHER;
	}
	const auto known = known_shaders().find((uint64_t)shader->get_instance_id());
	if (known != known_shaders().end()) {
		return (Kind)known->second;
	}
	bool calls = false;
	bool ours = false;
	bool overlay = false;
	const Array uniforms = shader->get_shader_uniform_list();
	for (int64_t i = 0; i < uniforms.size(); ++i) {
		const String name = ((Dictionary)uniforms[i])["name"];
		calls = calls || name == "bb_mid"; // (not bb_noise: Godot leaves out samplers that have a default)
		overlay = overlay || name == "bb_over";
		ours = ours || name == "bb_what" || (name == "bb_data" && status_uses_texture2d()); // (a copy of a painted sprite brings it along)
	}
	const Kind kind = (ours || (calls && overlay)) ? KIND_PLAIN : (calls ? KIND_CALLS : KIND_OTHER);
	known_shaders()[(uint64_t)shader->get_instance_id()] = kind;
	return kind;
}

bool PaintedPictures2D::show(CanvasItem &picture, StatusPaint2D &painter) {
	const uint64_t id = (uint64_t)picture.get_instance_id();
	{
		Picture &entry = all()[id];
		entry.id = id;
		if (std::find(entry.painters.begin(), entry.painters.end(), &painter) == entry.painters.end()) {
			entry.painters.push_back(&painter);
		}
		if (entry.painters.back() != &painter) {
			return true; // a newer one is seen
		}
	}
	CanvasItem *lender = nullptr;
	const Ref<Material> has = material_of(picture, lender);
	const Kind kind = kind_of(has);
	if (kind == KIND_PLAIN && (lender == &picture || has.is_valid())) {
		Picture *entry = find(id);
		take_away(*entry);
		if (lender != &picture) {
			return true; // painted along with whom it borrows from
		}
		entry->way = WAY_MATERIAL;
		if (has != painter.get_material()) {
			picture.set_material(painter.get_material());
		}
		return true;
	}
	if (kind == KIND_CALLS) {
		const Ref<Shader> shader = ((Ref<ShaderMaterial>)has)->get_shader();
		if (shader->get_default_texture_parameter("bb_noise").is_null()) {
			shader->set_default_texture_parameter("bb_noise", LookLibrary2D::get()->noise()); // (user code: `changed`)
		}
		Picture *entry = find(id);
		if (entry == nullptr || picture_with(id) == nullptr) {
			return true;
		}
		if (entry->way != WAY_SHADER) {
			take_away(*entry);
			entry->way = WAY_SHADER;
		}
		const std::array<Vector4, STATUS_INSTANCE_VECTORS2D> &numbers = painter.get_numbers();
		RenderingServer *server = RenderingServer::get_singleton();
		for (size_t i = 0; i < numbers.size(); ++i) {
			if (numbers[i] != entry->written[i]) {
				entry->written[i] = numbers[i];
				server->canvas_item_set_instance_shader_parameter(picture.get_canvas_item(), CachedStringNames2D::get().status_instance[i], numbers[i]);
			}
		}
		return true;
	}
	if (Object::cast_to<BulletCharacter2D>(&picture) || Object::cast_to<Sprite2D>(&picture) != nullptr || Object::cast_to<AnimatedSprite2D>(&picture) != nullptr || Object::cast_to<MeshInstance2D>(&picture) != nullptr) {
		Picture *entry = find(id);
		if (entry->way != WAY_OVERLAY) {
			take_away(*entry);
			entry->way = WAY_OVERLAY;
		}
		draw_over(id, painter.get_overlay_material()->get_rid());
		return true;
	}
	forget(id, painter);
	return false;
}

void PaintedPictures2D::take_away(Picture &entry) {
	if (entry.way == WAY_SHADER) {
		if (CanvasItem *picture = picture_with(entry.id)) {
			RenderingServer::get_singleton()->canvas_item_set_instance_shader_parameter(picture->get_canvas_item(), CachedStringNames2D::get().status_instance[0], Vector4());
		}
		entry.written.fill(Vector4());
	}
	if (entry.overlay.is_valid()) {
		RenderingServer::get_singleton()->free_rid(entry.overlay);
		entry.overlay = RID();
		entry.character_drawn = false;
		entry.overlay_material = RID();
		count_overlays(-1);
	}
	entry.way = WAY_NONE;
}

void PaintedPictures2D::forget(uint64_t picture_id, StatusPaint2D &painter) {
	Picture *entry = find(picture_id);
	if (entry == nullptr) {
		return;
	}
	entry->painters.erase(std::remove(entry->painters.begin(), entry->painters.end(), &painter), entry->painters.end());
	if (entry->painters.empty()) {
		take_away(*entry);
		all().erase(picture_id);
	}
}

void PaintedPictures2D::leave(uint64_t picture_id, StatusPaint2D &painter) {
	const Picture *before = find(picture_id);
	if (before == nullptr) {
		return;
	}
	const bool was_seen = before->painters.back() == &painter;
	const bool wore = before->way == WAY_MATERIAL;
	forget(picture_id, painter);
	CanvasItem *picture = picture_with(picture_id);
	if (picture == nullptr || !was_seen) {
		return;
	}
	if (const Picture *entry = find(picture_id)) {
		show(*picture, *entry->painters.back());
	} else if (wore && painter.is_ours(picture->get_material())) {
		picture->set_material(Ref<Material>());
	}
}

// ---- The second picture ------------------------------------------------------------

bool PaintedPictures2D::read(CanvasItem &picture, Drawn &r_drawn) {
	Ref<Texture2D> texture;
	Vector2 offset;
	Vector2 size;
	bool centered = false;
	bool flip_h = false;
	bool flip_v = false;
	if (const Sprite2D *sprite = Object::cast_to<Sprite2D>(&picture)) {
		texture = sprite->get_texture();
		if (texture.is_null()) {
			return false;
		}
		r_drawn.clip = sprite->is_region_enabled() && sprite->is_region_filter_clip_enabled();
		const Rect2 whole = sprite->is_region_enabled() ? sprite->get_region_rect() : Rect2(Vector2(), texture->get_size());
		size = whole.size / Vector2((real_t)sprite->get_hframes(), (real_t)sprite->get_vframes());
		r_drawn.from = Rect2(whole.position + Vector2(sprite->get_frame_coords()) * size, size);
		offset = sprite->get_offset();
		centered = sprite->is_centered();
		flip_h = sprite->is_flipped_h();
		flip_v = sprite->is_flipped_v();
	} else if (const AnimatedSprite2D *animated = Object::cast_to<AnimatedSprite2D>(&picture)) {
		const Ref<SpriteFrames> frames = animated->get_sprite_frames();
		const StringName animation = animated->get_animation();
		if (frames.is_null() || !frames->has_animation(animation) || animated->get_frame() >= frames->get_frame_count(animation)) {
			return false;
		}
		texture = frames->get_frame_texture(animation, animated->get_frame());
		if (texture.is_null()) {
			return false;
		}
		size = texture->get_size();
		r_drawn.from = Rect2(Vector2(), size);
		offset = animated->get_offset();
		centered = animated->is_centered();
		flip_h = animated->is_flipped_h();
		flip_v = animated->is_flipped_v();
	} else if (const MeshInstance2D *instance = Object::cast_to<MeshInstance2D>(&picture)) {
		const Ref<Mesh> mesh = instance->get_mesh();
		texture = instance->get_texture();
		r_drawn.mesh_id = mesh.is_valid() ? (uint64_t)mesh->get_instance_id() : 0;
		r_drawn.texture_id = texture.is_valid() ? (uint64_t)texture->get_instance_id() : 0;
		return mesh.is_valid();
	}
	if (centered) {
		offset -= size * (real_t)0.5;
	}
	const Viewport *viewport = picture.get_viewport();
	if (viewport != nullptr && viewport->is_snap_2d_transforms_to_pixel_enabled()) { // as Godot draws it
		offset = (offset + Vector2(0.5, 0.5)).floor();
	}
	r_drawn.to = Rect2(offset, Vector2(flip_h ? -size.x : size.x, flip_v ? -size.y : size.y));
	r_drawn.texture_id = (uint64_t)texture->get_instance_id();
	if (const AtlasTexture *part = Object::cast_to<AtlasTexture>(texture.ptr())) {
		r_drawn.atlas = part->get_region();
	}
	return r_drawn.to.is_finite() && r_drawn.from.is_finite();
}

bool PaintedPictures2D::owns_overlay(uint64_t id, const RID &overlay) {
	const Picture *entry = find(id);
	return entry && entry->overlay == overlay;
}

RID PaintedPictures2D::begin_character_draw(uint64_t id, bool visible) {
	Picture *entry = find(id);
	if (!entry || !entry->overlay.is_valid()) {
		return {};
	}
	RenderingServer::get_singleton()->canvas_item_clear(entry->overlay);
	entry->character_drawn = visible;
	return entry->overlay;
}

// (A texture of a script answers with user code: the entry is looked up after.)
bool PaintedPictures2D::draw_over(uint64_t id, const RID &material) {
	CanvasItem *picture = picture_with(id);
	Drawn now;
	const bool character = picture && Object::cast_to<BulletCharacter2D>(picture);
	const bool seen = picture != nullptr && (character || (picture->is_visible_in_tree() && read(*picture, now)));
	picture = picture_with(id);
	Picture *entry = find(id);
	if (entry == nullptr || entry->way != WAY_OVERLAY) {
		return false;
	}
	RenderingServer *server = RenderingServer::get_singleton();
	if (!seen || picture == nullptr) {
		if (entry->overlay.is_valid() && entry->drawn.texture_id + entry->drawn.mesh_id != 0) {
			entry->drawn = Drawn();
			server->canvas_item_clear(entry->overlay);
		}
		return false;
	}
	const bool is_new = !entry->overlay.is_valid();
	if (is_new) {
		entry->overlay = server->canvas_item_create();
		entry->drawn = Drawn();
		entry->light_mask = -1;
		server->canvas_item_set_parent(entry->overlay, picture->get_canvas_item());
		server->canvas_item_set_draw_index(entry->overlay, -1); // below the picture's children
		count_overlays(1);
	}
	if (material.is_valid() && entry->overlay_material != material) {
		entry->overlay_material = material;
		server->canvas_item_set_material(entry->overlay, material);
	}
	const TextureSettings2D settings = TextureSettings2D::of(picture);
	if (is_new || !(settings == entry->settings)) {
		entry->settings = settings;
		settings.give_to(entry->overlay);
	}
	const Color tint = picture->get_self_modulate(); // (the other one is handed down)
	if (is_new || tint != entry->tint) {
		entry->tint = tint;
		server->canvas_item_set_self_modulate(entry->overlay, tint);
	}
	if (entry->light_mask != picture->get_light_mask()) {
		entry->light_mask = picture->get_light_mask();
		server->canvas_item_set_light_mask(entry->overlay, (int32_t)entry->light_mask);
	}
	if (character) {
		if (is_new) {
			picture->queue_redraw();
		}
		return true;
	}
	if (now == entry->drawn) {
		return true;
	}
	entry->drawn = now;
	const RID overlay = entry->overlay;
	server->canvas_item_clear(overlay);
	const Texture2D *texture = Object::cast_to<Texture2D>(now.texture_id != 0 ? ObjectDB::get_instance(ObjectID(now.texture_id)) : nullptr);
	if (now.mesh_id != 0) {
		const Mesh *mesh = Object::cast_to<Mesh>(ObjectDB::get_instance(ObjectID(now.mesh_id)));
		server->canvas_item_add_mesh(overlay, mesh->get_rid(), Transform2D(), Color(1, 1, 1), texture != nullptr ? texture->get_rid() : RID());
	} else if (texture != nullptr) {
		texture->draw_rect_region(overlay, now.to, now.from, Color(1, 1, 1), false, now.clip);
	}
	return true;
}

void PaintedPictures2D::count_overlays(int delta) {
	overlays += delta;
	RenderingServer *server = RenderingServer::get_singleton();
	const Callable before_frame = callable_mp_static(&PaintedPictures2D::follow);
	if (overlays == 1 && delta > 0) {
		server->connect("frame_pre_draw", before_frame);
	} else if (overlays == 0) {
		server->disconnect("frame_pre_draw", before_frame);
	}
}

// Animations run between two physics frames: the paint shows the frame that is
// drawn now. Gone pictures take their overlay along.
void PaintedPictures2D::follow() {
	run_user_code2d([]() {
		std::vector<uint64_t> ids;
		for (const auto &[id, one] : all()) {
			if (one.overlay.is_valid()) {
				ids.push_back(id);
			}
		}
		for (const uint64_t id : ids) {
			if (picture_with(id) != nullptr) {
				draw_over(id, RID());
			} else if (Picture *entry = find(id)) {
				take_away(*entry);
			}
		}
	});
}

Array PaintedPictures2D::describe(const StatusPaint2D &painter) {
	Array found;
	for (const auto &[id, one] : all()) {
		if (one.painters.back() != &painter || one.way == WAY_NONE) {
			continue;
		}
		Dictionary info;
		info["picture"] = picture_with(id);
		info["way"] = one.way == WAY_MATERIAL ? "material" : (one.way == WAY_SHADER ? "shader" : "overlay");
		if (one.way == WAY_OVERLAY) {
			info["to"] = one.drawn.to;
			info["from"] = one.drawn.from;
			info["drawn"] = (one.character_drawn && picture_with(id) && picture_with(id)->is_visible_in_tree()) || one.drawn.texture_id + one.drawn.mesh_id != 0;
		}
		found.push_back(info);
	}
	return found;
}

} // namespace BlastBullets2D
