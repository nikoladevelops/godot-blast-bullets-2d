// Physics interpolation: previous-frame transforms and the per-render-frame
// visual pass (interpolate_bullet_visuals) BulletFactory2D runs when
// use_physics_interpolation is on.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/safe_callable2d.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

void BulletVolley2D::draw_bullet(int bullet_index) {
	if ((int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	float *w = batch_buffer.ptrw() + bullet_index * buffer_stride;
	if (look_enabled) {
		// Moved by hand it still glides there, like any step (a jump was noted).
		VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
		const Vector2 &place = all_cached_instance_transforms[(size_t)bullet_index].columns[2];
		b.step += place - b.last;
		b.last = place;
		const Transform2D node_global = get_global_transform();
		const bool usable = is_transform_invertible_safe(node_global) && node_global != Transform2D();
		look_write(bullet_index, w, usable ? node_global.affine_inverse() : Transform2D(), !usable);
	} else {
		write_multimesh_transform2d(w, to_local_for_multimesh(all_cached_instance_transforms[(size_t)bullet_index]));
	}
	queue_upload();
}

void BulletVolley2D::hide_bullet(int bullet_index) {
	if ((int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	// The transform only: a parked bullet woken later keeps its color.
	float *w = batch_buffer.ptrw() + bullet_index * buffer_stride;
	std::fill(w, w + 8, 0.0f);
	queue_upload();
}

void BulletVolley2D::queue_upload() {
	drawing_changed = true;
	if (upload_queued) {
		return;
	}
	upload_queued = true;
	if (bullet_factory != nullptr && factory_alive() && bullet_factory->upload_after_sweep(get_cached_instance_id())) {
		return;
	}
	callable_mp_safe(this, &BulletVolley2D::upload_queued_drawing).call_deferred();
}

void BulletVolley2D::upload_queued_drawing() {
	upload_queued = false;
	// A hidden volley (drained, pooled) waits for its wake or its next life.
	if (drawing_changed && is_active && multi.is_valid() && multi->get_instance_count() == amount_bullets) {
		upload_drawing();
	}
}

// Runs no user code.
void BulletVolley2D::upload_drawing() {
	drawing_changed = false;
	if (y_sorted && bullet_factory != nullptr && factory_alive()) {
		bullet_factory->touch_y_sort(); // it draws them (bullet_volley2d_ysort.cpp)
		return;
	}
	multi->set_buffer(batch_buffer);
}

void BulletVolley2D::interpolate_bullet_visuals(double fraction_override) {
	if (!bullet_factory || !bullet_factory->use_physics_interpolation) {
		return;
	}
	if (!multi.is_valid()) {
		return;
	}
	if ((int)all_cached_instance_transforms.size() != amount_bullets || (int)all_previous_instance_transf.size() != amount_bullets) {
		return;
	}
	const int stride = buffer_stride;
	if ((int)batch_buffer.size() != amount_bullets * stride) {
		return;
	}
	double fraction = fraction_override >= 0.0 ? Math::min(fraction_override, 1.0) : Engine::get_singleton()->get_physics_interpolation_fraction();
	// Degenerate node global (zero scale) has no inverse: skip the frame
	// instead of writing a non-finite buffer (see to_local_for_multimesh).
	const Transform2D node_global = get_global_transform();
	if (!is_transform_invertible_safe(node_global)) {
		return;
	}
	const bool node_is_identity = node_global.columns[0] == Vector2(1, 0) && node_global.columns[1] == Vector2(0, 1) && node_global.columns[2] == Vector2(0, 0);
	const Transform2D multimesh_inv = node_is_identity ? Transform2D() : node_global.affine_inverse();

	if (look_enabled) {
		if (look->turned) { // the shader moves them between two ticks, but cannot turn them
			look_draw_turns(fraction);
		}
	} else {
		float *w = batch_buffer.ptrw();
		for (int i = 0; i < amount_bullets; ++i) {
			Transform2D t;
			if (all_bullets_enabled_set.contains(i)) {
				const Transform2D blended = get_interpolated_transform(all_cached_instance_transforms[i], all_previous_instance_transf[i], fraction);
				if (node_is_identity) {
					t = blended;
				} else {
					const Transform2D local = multimesh_inv * blended;
					t = converted_pose_safe2d(local) ? local : blended;
				}
			} else {
				t = zero_transform;
			}
			write_multimesh_transform2d(w + i * stride, t);
		}
		upload_drawing();
	}
	if (!given_attachments && fx_trail_bakes.empty()) {
		return;
	}
	const auto &active_bullet_indexes = all_bullets_enabled_set.get_active_indexes();
	// The attachment write below emits NOTIFICATION_TRANSFORM_CHANGED, which is
	// user code: its handler may free this volley/factory or mutate the active
	// set. Walk a snapshot and re-check liveness after every call.
	const uint64_t self_id = get_instance_id();
	std::vector<int> &active = interp_active_scratch;
	active.assign(active_bullet_indexes.begin(), active_bullet_indexes.end());
	for (int i : active) {
		if (i < 0 || i >= amount_bullets || i >= (int)attachments.size() || i >= (int)attachment_transforms.size() || i >= (int)all_previous_attachment_transf.size()) {
			continue;
		}
		if (!attachments[i])
			continue;
		const Transform2D &at = get_interpolated_transform(attachment_transforms[i], all_previous_attachment_transf[i], fraction);
		attachments[i]->set_global_transform(at);
		if (!survived_user_code(self_id)) {
			return;
		}
	}
	// Trail shards follow the lerped bullet pose (same derivation as the
	// physics tick, so trails never lag the rendered bullets by a step).
	// Frame routing still keys off the physics clock (discrete, no lerp
	// needed); one-shot shards are static and need nothing here.
	if (!fx_trail_bakes.empty() && (int)all_cached_instance_transforms.size() == amount_bullets && (int)all_previous_instance_transf.size() == amount_bullets) {
		NodeInverseScope trail_inverse_scope(this);
		for (int i : active) {
			if (i < 0 || i >= amount_bullets || !all_bullets_enabled_set.contains(i)) {
				continue;
			}
			const Transform2D lerped_global = get_interpolated_transform(all_cached_instance_transforms[i], all_previous_instance_transf[i], fraction);
			write_trail_from_global(i, lerped_global);
		}
	}
}

// The shader moves a dressed bullet between two ticks (`back`) but knows only
// how it is turned at the end of the tick.
void BulletVolley2D::look_draw_turns(double fraction) {
	const Transform2D node_global = get_global_transform();
	const bool is_identity = node_global == Transform2D();
	const Transform2D to_local = is_identity ? Transform2D() : node_global.affine_inverse();
	float *w = batch_buffer.ptrw();
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		const Transform2D &now = all_cached_instance_transforms[(size_t)i];
		const Transform2D &before = all_previous_instance_transf[(size_t)i];
		if (now.columns[0] == before.columns[0] && now.columns[1] == before.columns[1]) {
			continue;
		}
		const Transform2D between = get_interpolated_transform(now, before, fraction);
		const Vector2 axis_x = to_local.basis_xform(between.columns[0]) * texture_size.x;
		const Vector2 axis_y = to_local.basis_xform(between.columns[1]) * texture_size.y;
		float *at = w + i * buffer_stride;
		at[0] = axis_x.x;
		at[1] = axis_y.x;
		at[4] = axis_x.y;
		at[5] = axis_y.y;
	}
	upload_drawing();
}

void BulletVolley2D::update_all_previous_transforms_for_interpolation() {
	if (!bullet_factory || !bullet_factory->use_physics_interpolation) {
		return;
	}
	if ((int)all_previous_instance_transf.size() != amount_bullets || (int)all_previous_attachment_transf.size() != amount_bullets) {
		return;
	}

	std::copy_n(all_cached_instance_transforms.begin(), amount_bullets, all_previous_instance_transf.begin());
	if (given_attachments) { // attaching one notes its own first pose
		std::copy_n(attachment_transforms.begin(), amount_bullets, all_previous_attachment_transf.begin());
	}
}

_ALWAYS_INLINE_ Transform2D BulletVolley2D::get_interpolated_transform(const Transform2D &curr_transf, const Transform2D &prev_transf, double fraction) {
	// Fast path: an unchanged basis (no spin/steer this tick - most
	// bullets) only needs the origin lerped. Exact, and skips 2 atan2,
	// ~6 sqrt and a sincos per bullet per rendered frame.
	if (curr_transf.columns[0] == prev_transf.columns[0] && curr_transf.columns[1] == prev_transf.columns[1]) {
		Transform2D out = curr_transf;
		out.columns[2] = prev_transf.columns[2].lerp(curr_transf.columns[2], fraction);
		return out;
	}
	Transform2D turned;
	if (blend_small_turn2d(prev_transf, curr_transf, (real_t)fraction, turned)) {
		return turned; // a spinning or steering bullet: seven times cheaper than below
	}
	// Interpolate position
	Vector2 prev_pos = prev_transf.get_origin();
	Vector2 curr_pos = curr_transf.get_origin();
	Vector2 interpolated_pos = prev_pos.lerp(curr_pos, fraction);

	// Interpolate rotation
	double prev_rot = prev_transf.get_rotation();
	double curr_rot = curr_transf.get_rotation();
	double interpolated_rot = godot::Math::lerp_angle(prev_rot, curr_rot, fraction);

	// Preserve scale (lerped): the old Transform2D(rot, pos) form reset
	// scaled bullets to scale 1 every interpolated frame (flicker).
	Vector2 interpolated_scale = prev_transf.get_scale().lerp(curr_transf.get_scale(), fraction);
	Transform2D out(interpolated_rot, interpolated_pos);
	out.set_scale(interpolated_scale);
	return out;
}

// The same blend the render pass draws with, whatever the order of the nodes
// in the frame.
Transform2D BulletVolley2D::get_bullet_drawn_transform(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_drawn_transform")) {
		return Transform2D();
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return Transform2D();
	}
	const Transform2D &now = all_cached_instance_transforms[bullet_index];
	if (bullet_factory == nullptr || !bullet_factory->is_physics_interpolation_active() || bullet_index >= (int)all_previous_instance_transf.size()) {
		return now;
	}
	return get_interpolated_transform(now, all_previous_instance_transf[bullet_index], bullet_factory->get_drawn_fraction());
}

} // namespace BlastBullets2D
