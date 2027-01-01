// Looks and bursts: what every volley with a BulletLook2D shares (LookRenderer2D)
// and play_burst.

#include "core/color_math2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/instance_color2d.hpp"
#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "sprite/frame_image2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::set_look_detail(double value) {
	if (!Math::is_finite(value) || value < 0.0 || value > 1.0) {
		reject_property2d<BulletFactory2D>("look_detail", "must be finite and between 0 and 1");
		return;
	}
	if (assign_if_changed2d(look_detail, value) && looks != nullptr) {
		looks->set_detail(value);
	}
}

LookRenderer2D &BulletFactory2D::look_renderer() {
	if (looks == nullptr) {
		looks.reset(new LookRenderer2D(look_detail));
	}
	return *looks;
}

bool BulletFactory2D::look_listen(const std::function<void()> &refresh) {
	const LifeWatch watch = watch_life();
	guarded_user_call2d(this, emit_guard, refresh);
	return !watch.died();
}

bool BulletFactory2D::look_listen(const Ref<BulletLook2D> &look) {
	const Ref<BulletLook2D> held = look; // a handler may take it out of the spawn data
	return look_listen([&]() { held->refresh(); });
}

std::shared_ptr<LookStage2D> BulletFactory2D::look_stage_for(const Ref<BulletLook2D> &look, double art) {
	fx_ensure_effects_container(); // where its ghosts are drawn
	FrameImageReader2D reader;
	return look_renderer().stage_for(look, art, [&](const Ref<Texture2D> &texture) { return frame_cache.drawable(texture, reader); });
}

bool BulletFactory2D::look_add_ghost(LookGhosts2D &ghosts, const LookGhost2D &ghost, const Resource &named) {
	Node2D *container = sprite_effects_container.get();
	if (container != nullptr && looks != nullptr) { // a script may have freed it: the next look brings a new one
		touch_y_sort();
		debugger_first_draw(ghosts.paint.material, DrawnAs2D::COLORED_LOOK_BULLETS, &named);
		LookGhost2D drawn = ghost;
		drawn.color = instance_color2d(ghost.color, linear_colors);
		return ghosts.add(container, drawn, looks->now_sec());
	}
	return false;
}

double BulletFactory2D::look_step_sec() const {
	return looks != nullptr ? looks->step_sec() : 0.0;
}

// Places bullets noted reach Godot at the end of the sweep, or of the frame
// outside one (a shot, a teleport).
void BulletFactory2D::look_paths_changed() {
	if (!sweep_running && !paths_upload_queued) {
		paths_upload_queued = true;
		callable_mp_safe(this, &BulletFactory2D::look_upload_paths).call_deferred();
	}
}

void BulletFactory2D::look_upload_paths() {
	paths_upload_queued = false;
	if (looks != nullptr) {
		looks->upload_paths();
	}
}

bool BulletFactory2D::play_burst(const Ref<LookBurst2D> &burst, const Vector2 &position, double rotation, const Vector2 &size, const Vector2 &velocity, const Color &color, int z_index) {
	const auto refuse = [](const char *why) {
		UtilityFunctions::push_error(String("BulletFactory2D.play_burst: ") + why);
		return false;
	};
	if (burst.is_null()) {
		return refuse("burst is null, nothing plays.");
	}
	if (!position.is_finite() || !is_finite_real2d(rotation) || !velocity.is_finite() || !color_is_finite2d(color)) {
		return refuse("position, rotation, velocity and color must be finite, nothing plays.");
	}
	if (!size.is_finite() || !(size.x > 0.0f) || !(size.y > 0.0f)) {
		return refuse("size must be finite and > 0, nothing plays.");
	}
	if (z_index < RenderingServer::CANVAS_ITEM_Z_MIN || z_index > RenderingServer::CANVAS_ITEM_Z_MAX) {
		return refuse("z_index must be between -4096 and 4096, nothing plays.");
	}
	if (is_tearing_down || !is_inside_tree()) {
		return refuse("the factory is not in the scene tree, nothing plays.");
	}
	return throw_burst(burst, Transform2D((real_t)rotation, position), size, velocity, color, z_index, 0.0);
}

bool BulletFactory2D::throw_burst(const Ref<LookBurst2D> &burst, const Transform2D &pose, const Vector2 &size, const Vector2 &velocity, const Color &color, int z_index, double y_sort_offset) {
	const Ref<LookBurst2D> held = burst; // a handler may let go of it
	if (!look_listen([&]() { held->refresh(); }) || !is_inside_tree()) {
		return false;
	}
	fx_ensure_effects_container();
	FrameImageReader2D reader;
	LookBurstStage2D &stage = look_renderer().burst_for(held, [&](const Ref<Texture2D> &texture) { return frame_cache.drawable(texture, reader); });
	if (!stage.is_thrown_now()) {
		return false;
	}
	LookGhost2D ghost;
	ghost.axis_x = pose.columns[0] * size.x;
	ghost.axis_y = pose.columns[1] * size.y;
	const Vector2 position = pose.get_origin() + stage.place_off(ghost.axis_x, ghost.axis_y);
	ghost.axis_x *= stage.scale;
	ghost.axis_y *= stage.scale;
	ghost.origin = position;
	ghost.delay_sec = stage.delay_sec;
	ghost.wake = wake_of2d(velocity);
	ghost.seed = (int)(CosmeticRng2D::next_u32() % LOOK_SEEDS2D);
	ghost.number = looks->next_number();
	ghost.color = color;
	ghost.z_index = z_index;
	ghost.y_sort_offset = stage.y_sort_offset + (float)y_sort_offset;
	look_add_ghost(stage.ghosts, ghost, **held);
	const Ref<BulletSoundData2D> sound = held->get_sound();
	if (sound.is_valid() && stage.delay_sec > 0.0) {
		play_sound_later(sound, position, stage.delay_sec);
	} else if (sound.is_valid()) {
		play_sound(sound, position);
	}
	return true;
}

bool BulletFactory2D::look_sweep_begins(double delta, const bool &alive) {
	looks->advance(capped_volley_delta(delta, time_scale));
	if (looks->needs_upkeep()) {
		guarded_user_call2d(this, emit_guard, [&]() {
			FrameImageReader2D reader;
			looks->upkeep([&](const Ref<Texture2D> &texture) { return frame_cache.drawable(texture, reader); });
		});
	}
	return sweep_may_continue(alive);
}

void BulletFactory2D::look_sweep_ends() {
	if (looks == nullptr) {
		return;
	}
	const Node2D *container = sprite_effects_container.get();
	if (container != nullptr) {
		looks->hand_over(container->get_global_transform());
	}
	if (is_y_sorting && looks->has_ghosts()) {
		touch_y_sort(); // some may be over
	}
	if (!use_physics_interpolation) {
		looks->draw_between(0.0);
	}
}

// The looks' last Refs may run a script's farewell, which finds none here.
void BulletFactory2D::drop_looks() {
	warmed_frames.clear();
	warmed_gifts.clear();
	warmed_flash.fill(false);
	status_bodies.clear();
	warmed_surfaces.clear();
	warmed_picture = 0;
	if (looks != nullptr || !draw_warm_up.is_empty()) {
		guarded_user_call2d(this, emit_guard, [&]() {
			const std::unique_ptr<LookRenderer2D> gone = std::move(looks);
			draw_warm_up.clear();
		});
	}
}

Dictionary BulletFactory2D::debug_get_look_stats() const {
	return looks != nullptr ? looks->describe() : Dictionary();
}

} // namespace BlastBullets2D
