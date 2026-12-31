// Per-bullet colors: the MultiMesh color format (four more floats a bullet),
// seeding from spawn data and the runtime color API. Colors are stored in the
// batch buffer itself (floats 8..11 of each instance): the transform passes
// rewrite only the first 8 floats, so every upload carries the colors along
// at no extra cost. In an HDR 2D viewport they are linear there
// (core/instance_color2d.hpp) and `colors_as_set` keeps what was asked for.

#include "bullet_volley/bullet_volley2d_internal.hpp"

using namespace godot;

namespace BlastBullets2D {

static void write_color2d(float *at, const Color &c) {
	at[0] = c.r;
	at[1] = c.g;
	at[2] = c.b;
	at[3] = c.a;
}

// `w`: the start of the batch buffer.
void BulletVolley2D::write_bullet_color(float *w, int bullet_index, const Color &color) {
	if (colors_are_linear) {
		colors_as_set[(size_t)bullet_index] = color;
	}
	write_color2d(w + bullet_index * buffer_stride + 8, instance_color2d(color, colors_are_linear));
}

// The HDR 2D switch of the viewport was changed.
void BulletVolley2D::follow_color_space() {
	const bool linear = bullet_factory != nullptr && bullet_factory->linear_colors;
	if (colors_enabled && linear != colors_are_linear && (int)batch_buffer.size() == amount_bullets * buffer_stride) {
		const PackedColorArray colors = all_bullets_get_color(0, -1);
		colors_are_linear = linear;
		colors_as_set.assign(linear ? (size_t)amount_bullets : 0, Color(1, 1, 1, 1));
		float *w = batch_buffer.ptrw();
		for (int i = 0; i < amount_bullets; ++i) {
			write_bullet_color(w, i, colors[i]);
		}
		drawing_changed = true;
		if (is_active && multi.is_valid() && multi->get_instance_count() == amount_bullets) {
			upload_drawing(); // now: the frame is about to be drawn
		}
	}
	for (FXTrailBake &bake : fx_trail_bakes) {
		for (size_t i = 0; bake.tinted && i < bake.bullet_shard.size() && i < bake.bullet_trail_tint.size(); ++i) {
			const int shard = bake.bullet_shard[i];
			if (shard >= 0 && shard < (int)bake.shards.size() && bake.shards[(size_t)shard] != nullptr) {
				bake.shard_multimesh(shard)->set_instance_color((int)i, instance_color2d(bake.bullet_trail_tint[i], linear));
			}
		}
	}
}

void BulletVolley2D::set_up_instance_format(bool use_colors, bool use_look) {
	if (multi.is_null()) {
		return;
	}
	if (multi->is_using_colors() != use_colors || multi->is_using_custom_data() != use_look) {
		const int count = multi->get_instance_count();
		if (count > 0) {
			multi->set_instance_count(0); // Godot refuses a format change while instances exist
		}
		multi->set_use_colors(use_colors);
		multi->set_use_custom_data(use_look);
		if (count > 0) {
			multi->set_instance_count(count);
		}
	}
	colors_enabled = use_colors;
	look_enabled = use_look;
	buffer_stride = 8 + (use_colors ? 4 : 0) + (use_look ? 4 : 0);
}

void BulletVolley2D::seed_bullet_colors(const BulletVolleyData2D &data, const Color *span, float *w) {
	colors_are_linear = bullet_factory != nullptr && bullet_factory->linear_colors;
	colors_as_set.assign(colors_are_linear ? (size_t)amount_bullets : 0, Color(1, 1, 1, 1));
	if (span != nullptr) {
		for (int i = 0; i < amount_bullets; ++i) {
			write_bullet_color(w, i, span[i]);
		}
		return;
	}
	const PackedColorArray &colors = data.bullet_colors;
	const int size = colors.size();
	const bool tile = data.tile_bullet_colors;
	if (size > 0 && size < amount_bullets && !tile) {
		WarnOnce2D::warn(warn_data_id, 12u, size, amount_bullets, "BulletVolley2D: bullet_colors size (" + String::num_int64(size) + ") != bullets (" + String::num_int64(amount_bullets) + "); uncovered bullets are white" + String(" (check tile_bullet_colors to wrap, or provide one entry per bullet)."));
	}
	const Color white(1, 1, 1, 1);
	for (int i = 0; i < amount_bullets; ++i) {
		const int src = (tile && size > 0) ? (i % size) : i;
		write_bullet_color(w, i, src < size ? colors[src] : white);
	}
}

Color BulletVolley2D::get_bullet_color(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_color")) {
		return Color(1, 1, 1, 1);
	}
	if (!colors_enabled || (int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return Color(1, 1, 1, 1); // no per-bullet colors: every bullet is drawn untinted
	}
	if (colors_are_linear) {
		return colors_as_set[(size_t)bullet_index];
	}
	const float *r = batch_buffer.ptr() + bullet_index * buffer_stride + 8;
	return Color(r[0], r[1], r[2], r[3]);
}

void BulletVolley2D::set_bullet_color(int bullet_index, const Color &new_color) {
	if (!validate_bullet_index(bullet_index, "set_bullet_color")) {
		return;
	}
	if (!colors_enabled) {
		UtilityFunctions::push_error("set_bullet_color: this volley has no per-bullet colors (spawn it with BulletVolleyData2D.use_bullet_colors on), keeping the old color.");
		return;
	}
	if (!color_is_finite2d(new_color)) {
		UtilityFunctions::push_error("set_bullet_color: new_color must be finite, keeping the old color.");
		return;
	}
	if ((int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	write_bullet_color(batch_buffer.ptrw(), bullet_index, new_color);
	queue_upload();
}

PackedColorArray BulletVolley2D::all_bullets_get_color(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<PackedColorArray>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_color", [&](int i) { return get_bullet_color(i); });
}

void BulletVolley2D::all_bullets_set_color(const Color &new_color, int bullet_index_start, int bullet_index_end_inclusive) {
	// The range contract first (like every all_bullets_* method), then one
	// refusal for the whole call, not one per bullet.
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_color")) {
		return;
	}
	if (bullet_index_start > bullet_index_end_inclusive) {
		return;
	}
	if (!colors_enabled) {
		UtilityFunctions::push_error("all_bullets_set_color: this volley has no per-bullet colors (spawn it with BulletVolleyData2D.use_bullet_colors on), keeping the old colors.");
		return;
	}
	if (!color_is_finite2d(new_color)) {
		UtilityFunctions::push_error("all_bullets_set_color: new_color must be finite, keeping the old colors.");
		return;
	}
	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		set_bullet_color(i, new_color);
	}
}

void BulletVolley2D::all_bullets_set_colors(const PackedColorArray &new_colors, bool tile) {
	if (!colors_enabled) {
		UtilityFunctions::push_error("all_bullets_set_colors: this volley has no per-bullet colors (spawn it with BulletVolleyData2D.use_bullet_colors on), keeping the old colors.");
		return;
	}
	const int size = new_colors.size();
	for (int i = 0; i < size; ++i) {
		if (!color_is_finite2d(new_colors[i])) {
			UtilityFunctions::push_error("all_bullets_set_colors: new_colors must hold finite colors, keeping the old colors.");
			return;
		}
	}
	if (size == 0 || (int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	float *w = batch_buffer.ptrw();
	const int covered = tile ? amount_bullets : MIN(size, amount_bullets);
	for (int i = 0; i < covered; ++i) {
		const Color &c = new_colors[i % size];
		write_bullet_color(w, i, c);
	}
	queue_upload();
}

} // namespace BlastBullets2D
