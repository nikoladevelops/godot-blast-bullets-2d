// The trail layers' drawing: every trail of a volley goes through one float
// buffer per shard, given to Godot once for everything that changed.

#include "bullet_volley/bullet_volley2d_internal.hpp"

#include <algorithm>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

// What a layer says about every bullet, read once per pass.
struct BulletVolley2D::TrailLook2D {
	bool drawn = false;
	bool has_scale = false;
	bool spins = false;
	bool tints = false;
	bool linear = false;
	Vector2 offset;
	Vector2 scale;
	double turn = 0.0; // radians
	double spin = 0.0; // radians per second
	double alpha = 1.0;
	Gradient *ramp = nullptr; // the layer holds it
	size_t bullets = 0; // that the bake has places for
};

// What depends on the phase too: the same for the whole volley unless the
// layer starts every bullet on a frame of its own.
struct BulletVolley2D::TrailMoment2D {
	int frame = -1; // -1: nothing to draw
	bool turned = false;
	Transform2D turn;
	Color tint = Color(1, 1, 1, 1);
	Color given = Color(1, 1, 1, 1); // the tint in the color space of the instances
};

BulletVolley2D::TrailLook2D BulletVolley2D::trail_look_of(const FXTrailBake &bake) const {
	TrailLook2D look;
	if (bake.layer.is_null() || bake.anim.empty() || bake.shards.empty() || !Math::is_finite(curves_elapsed_time) || (!(bake.anim.total > 0.0) && !bake.anim.held)) {
		return look;
	}
	const EffectLayerData2D &layer = *bake.layer.ptr();
	look.drawn = true;
	look.bullets = std::min({ bake.bullet_on.size(), bake.phase.size(), bake.bullet_shard.size(), bake.bullet_trail_transf.size(), bake.bullet_trail_tint.size() });
	look.offset = layer.offset;
	look.scale = layer.scale;
	look.has_scale = layer.scale != Vector2(1, 1) && layer.scale.is_finite();
	// Static rotation offset plus continuous spin.
	if (Math::is_finite(layer.rotation_degrees)) {
		look.turn = layer.rotation_degrees * Math::PI / 180.0;
	}
	look.spins = layer.spin_degrees_per_sec != 0.0 && Math::is_finite(layer.spin_degrees_per_sec);
	if (look.spins) {
		look.spin = layer.spin_degrees_per_sec * Math::PI / 180.0;
	}
	// Tint: ramp sample when set, plus the layer's fade envelope. Trails key
	// the envelope off volley age and remaining lifetime (per-bullet birth is
	// untracked by design): fade-in covers spawn, fade-out the volley end.
	// Infinite lifetimes skip fade-out like the volley tick does.
	const bool fades = layer.fade_in_sec > 0.0 || layer.fade_out_sec > 0.0;
	look.ramp = layer.color_ramp.ptr();
	look.tints = look.ramp != nullptr || fades;
	look.linear = bullet_factory != nullptr && bullet_factory->linear_colors;
	if (fades) {
		if (layer.fade_in_sec > 0.0 && curves_elapsed_time < layer.fade_in_sec) {
			look.alpha = curves_elapsed_time / layer.fade_in_sec;
		}
		if (!is_life_time_infinite && layer.fade_out_sec > 0.0 && Math::is_finite(current_life_time) && current_life_time < layer.fade_out_sec) {
			look.alpha = MIN(look.alpha, current_life_time / layer.fade_out_sec);
		}
		look.alpha = Math::clamp(look.alpha, 0.0, 1.0);
	}
	return look;
}

BulletVolley2D::TrailMoment2D BulletVolley2D::trail_moment_of(const FXTrailBake &bake, const TrailLook2D &look, double phase) const {
	TrailMoment2D moment;
	const double raw_age = curves_elapsed_time + phase;
	// The loop phase (0 for a held animation: its first frame shows).
	const double total = bake.anim.total;
	double age = 0.0;
	int frame = 0;
	if (total > 0.0) {
		age = raw_age - Math::floor(raw_age / total) * total;
		frame = bake.anim.frame_for_local(age);
	}
	if (frame < 0 || frame >= (int)bake.shards.size()) {
		return moment;
	}
	moment.frame = frame;
	// Spin reads the unwrapped clock (rotation is periodic, so fposmod keeps
	// it precise over long sessions); pooled reuse restarts the clock, hence
	// the spin, with it.
	double turn = look.turn;
	if (look.spins && Math::is_finite(raw_age)) {
		turn += look.spin * raw_age;
	}
	if (turn != 0.0 && Math::is_finite(turn)) {
		moment.turned = true;
		moment.turn = Transform2D(Math::fposmod(turn, Math::TAU), Vector2());
	}
	if (look.tints) {
		if (look.ramp != nullptr) {
			const Color sampled = look.ramp->sample(total > 0.0 ? (float)(age / total) : 0.0f);
			// A NaN/Inf ramp point would land in the instance color (and the
			// renderer): the white base stands instead.
			if (color_is_finite2d(sampled)) {
				moment.tint = sampled;
			}
		}
		moment.tint.a *= (float)look.alpha;
		moment.given = instance_color2d(moment.tint, look.linear);
	}
	return moment;
}

// One bullet's trail in one layer, at `pose` (global). Runs no user code.
_ALWAYS_INLINE_ void BulletVolley2D::write_trail(FXTrailBake &bake, const TrailLook2D &look, const TrailMoment2D &moment, int bullet_index, const Transform2D &pose) {
	const size_t i = (size_t)bullet_index;
	const int frame = moment.frame;
	if (!pose.columns[2].is_finite()) {
		return;
	}
	// The facing without its size. Most bullets keep their heading: the
	// trigonometry runs only when it changed.
	TrailFacing2D &facing = trail_facings[i];
	if (!facing.is_of(pose.columns[0])) {
		facing.set(pose.columns[0], pose.get_rotation());
	}
	if (!Math::is_finite(facing.cosine)) {
		return;
	}
	const real_t c = facing.cosine;
	const real_t s = facing.sine;
	Transform2D trail(c, s, -s, c, pose.columns[2].x + (look.offset.x * c - look.offset.y * s), pose.columns[2].y + (look.offset.x * s + look.offset.y * c));
	if (look.has_scale) {
		trail.columns[0] *= look.scale.x;
		trail.columns[1] *= look.scale.y;
	}
	if (moment.turned) {
		trail = trail * moment.turn;
	}
	const Transform2D local = to_local_for_multimesh(trail);
	if (!local.columns[2].is_finite()) {
		return;
	}
	const int before = bake.bullet_shard[i];
	if (before != frame) {
		leave_trail_shard(bake, bullet_index);
		bake.bullet_shard[i] = frame;
		++bake.shard_refcount[(size_t)frame];
	}
	float *w = bake.floats[(size_t)frame].at(bullet_index);
	write_multimesh_transform2d(w, local);
	bake.bullet_trail_transf[i] = local;
	if (look.tints) {
		write_color2d(w + 8, moment.given);
		bake.bullet_trail_tint[i] = moment.tint;
		bake.tinted = true;
	} else if (bake.tinted) {
		whiten_trail_tints(bake); // the ramp and fade were switched off: plain instances again
	}
	if (!bake.shard_visible[(size_t)frame]) {
		bake.shard_visible[(size_t)frame] = 1;
		bake.shards[(size_t)frame]->set_visible(true);
	}
}

// Its place in the shard it rides is empty; nobody left on it: hidden, zero
// draw calls.
void BulletVolley2D::leave_trail_shard(FXTrailBake &bake, int bullet_index) {
	const int shard = bake.bullet_shard[(size_t)bullet_index];
	if (shard < 0 || shard >= (int)bake.shards.size()) {
		return;
	}
	float *w = bake.floats[(size_t)shard].at(bullet_index);
	std::fill(w, w + 8, 0.0f);
	bake.bullet_shard[(size_t)bullet_index] = -1;
	if (bake.shard_refcount[(size_t)shard] > 0 && --bake.shard_refcount[(size_t)shard] == 0) {
		bake.shard_visible[(size_t)shard] = 0;
		bake.shards[(size_t)shard]->set_visible(false);
	}
}

void BulletVolley2D::ready_trail_facings() {
	if ((int)trail_facings.size() != amount_bullets) {
		trail_facings.assign((size_t)MAX(amount_bullets, 0), TrailFacing2D());
	}
}

void BulletVolley2D::write_trails(const std::vector<int> &bullets, double fraction) {
	if (fx_trail_bakes.empty() || (int)all_cached_instance_transforms.size() < amount_bullets) {
		return;
	}
	const bool between = fraction >= 0.0;
	if (between && (int)all_previous_instance_transf.size() < amount_bullets) {
		return;
	}
	ready_trail_facings();
	NodeInverseScope inverse_scope(this);
	for (FXTrailBake &bake : fx_trail_bakes) {
		const TrailLook2D look = trail_look_of(bake);
		if (!look.drawn) {
			continue;
		}
		const int limit = MIN(amount_bullets, (int)look.bullets);
		TrailMoment2D moment;
		if (!bake.own_phases) {
			moment = trail_moment_of(bake, look, 0.0);
		}
		for (const int i : bullets) {
			if (i < 0 || i >= limit || !bake.bullet_on[(size_t)i] || !all_bullets_enabled_set.contains(i)) {
				continue;
			}
			if (bake.own_phases) {
				moment = trail_moment_of(bake, look, bake.phase[(size_t)i]);
			}
			if (moment.frame < 0) {
				continue;
			}
			const Transform2D &now = all_cached_instance_transforms[(size_t)i];
			if (between) {
				write_trail(bake, look, moment, i, get_interpolated_transform(now, all_previous_instance_transf[(size_t)i], fraction));
			} else {
				write_trail(bake, look, moment, i, now);
			}
		}
	}
	trails_changed = true;
}

void BulletVolley2D::write_trail_instances(int bullet_index) {
	if (fx_trail_bakes.empty() || bullet_index < 0 || bullet_index >= amount_bullets || bullet_index >= (int)all_cached_instance_transforms.size() || !all_bullets_enabled_set.contains(bullet_index)) {
		return;
	}
	ready_trail_facings();
	for (FXTrailBake &bake : fx_trail_bakes) {
		const TrailLook2D look = trail_look_of(bake);
		if (!look.drawn || bullet_index >= (int)look.bullets || !bake.bullet_on[(size_t)bullet_index]) {
			continue;
		}
		const TrailMoment2D moment = trail_moment_of(bake, look, bake.phase[(size_t)bullet_index]);
		if (moment.frame >= 0) {
			write_trail(bake, look, moment, bullet_index, all_cached_instance_transforms[(size_t)bullet_index]);
		}
	}
	queue_trail_upload();
}

void BulletVolley2D::hide_trail_instances(int bullet_index) {
	if (fx_trail_bakes.empty() || bullet_index < 0 || bullet_index >= amount_bullets) {
		return;
	}
	for (FXTrailBake &bake : fx_trail_bakes) {
		if (bullet_index < (int)bake.bullet_shard.size()) {
			leave_trail_shard(bake, bullet_index);
		}
	}
	queue_trail_upload();
}

void BulletVolley2D::whiten_trail_tints(FXTrailBake &bake) {
	const Color white(1, 1, 1, 1);
	for (TrailFloats2D &floats : bake.floats) {
		for (int i = 0; i < amount_bullets; ++i) {
			write_color2d(floats.at(i) + 8, white);
		}
	}
	bake.bullet_trail_tint.assign(bake.bullet_trail_tint.size(), white);
	bake.tinted = false;
}

// The project switched HDR 2D: the frame is about to be drawn.
void BulletVolley2D::recolor_trails(bool linear) {
	for (FXTrailBake &bake : fx_trail_bakes) {
		for (size_t i = 0; bake.tinted && i < bake.bullet_shard.size() && i < bake.bullet_trail_tint.size(); ++i) {
			const int shard = bake.bullet_shard[i];
			if (shard >= 0 && shard < (int)bake.shards.size()) {
				write_color2d(bake.floats[(size_t)shard].at((int)i) + 8, instance_color2d(bake.bullet_trail_tint[i], linear));
				trails_changed = true;
			}
		}
	}
	if (trails_changed) {
		upload_trails();
	}
}

void BulletVolley2D::queue_trail_upload() {
	trails_changed = true;
	queue_drawing();
}

// Runs no user code.
void BulletVolley2D::upload_trails() {
	if (y_sorted) {
		return; // its rows draw them; set_y_sorted(false) asks again
	}
	trails_changed = false;
	for (FXTrailBake &bake : fx_trail_bakes) {
		for (size_t s = 0; s < bake.floats.size(); ++s) {
			TrailFloats2D &floats = bake.floats[s];
			if (floats.changed) {
				floats.changed = false;
				floats.write = nullptr; // Godot may share the array from here on
				bake.shards[s]->multimesh->set_buffer(floats.array);
			}
		}
	}
}

} // namespace BlastBullets2D
