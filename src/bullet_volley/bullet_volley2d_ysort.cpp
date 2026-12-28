// The bullets' side of BulletFactory2D's Y-Sorting: what they look like, for the
// rows the factory draws in place of the volley's own canvas item.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "ysort/y_sort_stage2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

// Only the canvas item is hidden (with the trails below it): the node stays
// visible for every script that asks.
void BulletVolley2D::set_y_sorted(bool value) {
	if (y_sorted == value) {
		return;
	}
	y_sorted = value;
	y_sort_hide_item2d(this, value);
	if (is_active) {
		queue_upload();
	}
}

// Shown or hidden, in or out of the tree: Godot shows the item again.
void BulletVolley2D::y_sort_visibility_changed() {
	y_sort_hide_item2d(this, true);
	y_sort_touch();
}

void BulletVolley2D::y_sort_touch() const {
	if (y_sorted && bullet_factory != nullptr && factory_alive()) {
		bullet_factory->touch_y_sort();
	}
}

void BulletVolley2D::set_y_sort_offset(double value) {
	if (reject_pooled_handle("set_y_sort_offset")) {
		return;
	}
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error("BulletVolley2D: y_sort_offset must be finite, keeping the old value.");
		return;
	}
	y_sort_offset = value;
	y_sort_touch();
}

// The nodes riding on the bullets go to the rows of their bullets.
void BulletVolley2D::y_sort_seat_attachments(YSortStage2D &stage, const YSortSource2D &source) {
	for (const int i : *source.bullets) {
		BulletAttachment2D *attachment = i < (int)attachments.size() ? attachments[(size_t)i] : nullptr;
		if (attachment == nullptr) {
			continue;
		}
		if (attachment->y_sort_seat == nullptr) {
			attachment->y_sort_seat.reset(new YSortSeat2D(attachment));
		}
		const float *place = source.floats + (size_t)i * (size_t)source.stride;
		stage.seat(*attachment->y_sort_seat, Vector2(place[3] - (real_t)source.back * place[2], place[7] - (real_t)source.back * place[6]), source.to_root, source.offset + attachment->y_sort_offset);
	}
}

void BulletVolley2D::draw_y_sorted(YSortStage2D &stage, const Transform2D &to_root, bool to_linear) {
	if (!is_active || !y_sorted || multi.is_null() || (int)batch_buffer.size() != amount_bullets * buffer_stride || !is_visible_in_tree()) {
		return;
	}
	// By their index like in the volley's own MultiMesh: bullets on one spot
	// must not change places because another one died.
	const std::vector<int> &enabled = all_bullets_enabled_set.get_active_indexes();
	const bool in_order = std::is_sorted(enabled.begin(), enabled.end());
	if (!in_order) {
		y_sort_shown.clear();
		for (int i = 0; i < amount_bullets; ++i) {
			if (all_bullets_enabled_set.contains(i)) {
				y_sort_shown.push_back(i);
			}
		}
	}
	const std::vector<int> &shown = in_order ? enabled : y_sort_shown;
	const Transform2D node_global = get_global_transform();
	const Color tint = get_modulate();
	YSortLook2D drawn;
	const Ref<Mesh> mesh = multi->get_mesh();
	const Ref<Material> material = get_material();
	drawn.mesh = mesh.is_valid() && mesh == owned_quad_mesh ? stage.quad_of(owned_quad_mesh->get_size()) : mesh;
	drawn.texture = get_texture();
	drawn.material = material;
	drawn.settings = TextureSettings2D::of(this);
	drawn.z_index = get_z_index();
	drawn.z_as_relative = is_z_relative();
	drawn.light_mask = get_light_mask();
	drawn.visibility_layer = get_visibility_layer();
	drawn.has_custom_data = look_enabled;
	RenderingServer *rs = RenderingServer::get_singleton();
	TypedArray<Dictionary> own_numbers;
	if (worn == nullptr && Object::cast_to<ShaderMaterial>(material.ptr()) != nullptr) {
		own_numbers = rs->canvas_item_get_instance_shader_parameter_list(get_canvas_item());
		drawn.alone = own_numbers.is_empty() ? 0 : get_cached_instance_id();
	}
	YSortSource2D source;
	source.floats = batch_buffer.ptr();
	source.bullets = &shown;
	source.stride = buffer_stride;
	source.has_colors = colors_enabled;
	source.to_root = to_root * node_global;
	source.tint = tint * get_self_modulate();
	source.offset = y_sort_offset;
	source.back = worn != nullptr && bullet_factory->looks != nullptr ? bullet_factory->looks->get_back() : 0.0;
	const auto as_drawn = [to_linear](const Color &c) { return to_linear ? c.srgb_to_linear() : c; };
	source.tint = as_drawn(source.tint);
	stage.add(drawn, source, y_sort_hint);
	if (drawn.alone != 0) {
		for (int k = 0; k < own_numbers.size(); ++k) {
			const StringName name = Dictionary(own_numbers[k]).get("name", StringName());
			const Variant value = rs->canvas_item_get_instance_shader_parameter(get_canvas_item(), name);
			stage.each_item_of(drawn.alone, [&](const RID &item) { rs->canvas_item_set_instance_shader_parameter(item, name, value); });
		}
	}
	y_sort_seat_attachments(stage, source);
	// The trails go with their bullets.
	for (FXTrailBake &bake : fx_trail_bakes) {
		if ((int)bake.bullet_shard.size() != amount_bullets || (int)bake.bullet_trail_transf.size() != amount_bullets) {
			continue;
		}
		y_sort_trail_floats.resize((size_t)amount_bullets * 12);
		for (size_t s = 0; s < bake.shards.size(); ++s) {
			const FXShard2D *shard = bake.shards[s].get();
			if (shard == nullptr || !shard->is_visible()) {
				continue;
			}
			y_sort_trail_bullets.clear();
			for (const int i : shown) {
				if (bake.bullet_shard[(size_t)i] != (int)s) {
					continue;
				}
				y_sort_trail_bullets.push_back(i);
				float *w = y_sort_trail_floats.data() + (size_t)i * 12;
				write_multimesh_transform2d(w, bake.bullet_trail_transf[(size_t)i]);
				const Color c = bake.tinted && (int)bake.bullet_trail_tint.size() == amount_bullets ? bake.bullet_trail_tint[(size_t)i] : Color(1, 1, 1, 1);
				w[8] = c.r;
				w[9] = c.g;
				w[10] = c.b;
				w[11] = c.a;
			}
			YSortSource2D from = source;
			from.floats = y_sort_trail_floats.data();
			from.bullets = &y_sort_trail_bullets;
			from.stride = 12;
			from.back = source.back;
			from.has_colors = true;
			from.tint = as_drawn(tint * shard->modulate);
			from.places = source.floats;
			from.places_stride = buffer_stride;
			from.offset += bake.layer.is_valid() ? bake.layer->get_y_sort_offset() : 0.0;
			int hint = -1;
			YSortLook2D trail = stage.look_of(*shard, YSortKind2D::TRAIL, drawn.z_index, drawn.z_as_relative, drawn.settings);
			stage.add(trail, from, hint);
		}
	}
}

} // namespace BlastBullets2D
