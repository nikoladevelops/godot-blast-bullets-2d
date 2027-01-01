// The bullets' side of BulletLook2D: a few numbers per bullet and tick from
// which the shader (look/look_shader2d.cpp) draws everything it wears, and the
// ghosts (bursts, afterglow) it leaves with the factory's LookRenderer2D.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/upright_quad2d.hpp"

using namespace godot;

namespace BlastBullets2D {

namespace {

// A bullet that stands still for a tick (a hit-stop) keeps pointing where it
// flew: a step too short to see.
constexpr real_t STANDING_STEP = 0.004f;

// One tick of a bullet: where it went, its eased velocity, its clock.
void follow_bullet2d(VolleyLook2D::Bullet &b, const Vector2 &place, float delta, float per_sec, float ease) {
	const float move_x = place.x - b.last.x;
	const float move_y = place.y - b.last.y;
	b.last = place;
	if (delta <= 0.0f) {
		const float stood = std::sqrt((float)(b.step.x * b.step.x + b.step.y * b.step.y));
		if (move_x != 0.0f || move_y != 0.0f) {
			b.step = Vector2(move_x, move_y);
		} else if (stood > STANDING_STEP) {
			b.step *= STANDING_STEP / stood;
		}
		return;
	}
	b.step = Vector2(move_x, move_y);
	float vx = move_x * per_sec;
	float vy = move_y * per_sec;
	if (!(vx * vx + vy * vy <= LOOK_FASTEST_WAKE2D * LOOK_FASTEST_WAKE2D)) {
		const Vector2 slower = fastest_wake2d(b.step);
		vx = (float)slower.x;
		vy = (float)slower.y;
	}
	const float wx = b.wake.x + (vx - b.wake.x) * ease;
	const float wy = b.wake.y + (vy - b.wake.y) * ease;
	b.wake = Vector2(wx, wy);
	b.clock_sec += delta;
	if (b.clock_sec >= (float)LOOK_CLOCK_SEC2D) {
		b.clock_sec = std::fmod(b.clock_sec, (float)LOOK_CLOCK_SEC2D);
		++b.clock_turns; // a tick is at most 10 s, shorter than one turn
	}
}

bool is_finite_pose2d(const Vector2 &ax, const Vector2 &ay, const Vector2 &origin) {
	return Math::is_finite(ax.x + ax.y + ay.x + ay.y + origin.x + origin.y);
}

} // namespace

Vector2 BulletVolley2D::look_quad_size(const BulletVolleyData2D &data) {
	const Ref<SpriteFrames> frames = data.shown_frames();
	if (frames.is_valid() || (data.texture_size.x > 0.0f && data.texture_size.y > 0.0f)) {
		return resolve_quad_size(frames, data.animation, data.texture_size);
	}
	// Nothing says how big it is but what it hits with.
	Vector2 size(CollisionShapeHelper2D::DEFAULT_CIRCLE_RADIUS * 2.0f, CollisionShapeHelper2D::DEFAULT_CIRCLE_RADIUS * 2.0f);
	if (data.collision_shape.is_valid() && CollisionShapeHelper2D::is_valid_data(data.collision_shape)) {
		if (const CircleShape2D *circle = Object::cast_to<CircleShape2D>(data.collision_shape.ptr())) {
			size = Vector2(1, 1) * circle->get_radius() * 2.0f;
		} else if (const CapsuleShape2D *capsule = Object::cast_to<CapsuleShape2D>(data.collision_shape.ptr())) {
			size = Vector2(capsule->get_radius() * 2.0f, capsule->get_height());
		} else if (const RectangleShape2D *rectangle = Object::cast_to<RectangleShape2D>(data.collision_shape.ptr())) {
			size = rectangle->get_size();
		}
	}
	return Vector2(data.texture_size.x > 0.0f ? data.texture_size.x : size.x, data.texture_size.y > 0.0f ? data.texture_size.y : size.y);
}

void BulletVolley2D::look_begin_bullet(int bullet_index) {
	VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	b.last = all_cached_instance_transforms[(size_t)bullet_index].columns[2];
	b.step = Vector2();
	b.wake = wake_of2d(all_cached_velocity[(size_t)bullet_index]);
	b.clock_sec = 0.0f;
	b.clock_turns = 0;
	b.seed = (uint16_t)(CosmeticRng2D::next_u32() % LOOK_SEEDS2D);
}

// A look that leaves something behind knows where its bullets flew.
void BulletVolley2D::look_begin_path(VolleyLook2D::Bullet &b) {
	look->end_path(b);
	if (worn->paths.is_used() && b.last.is_finite()) {
		b.path = worn->paths.begin(b.last, b.clock_sec);
		bullet_factory->look_paths_changed();
	}
}

void BulletVolley2D::look_note_jump(int bullet_index) {
	if (bullet_index >= (int)look->bullets.size()) {
		return; // the volley is still being set up
	}
	VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	b.last = all_cached_instance_origin[(size_t)bullet_index];
	b.step = Vector2();
	look->catch_up_paths();
	if (b.path != 0 && b.last.is_finite()) {
		b.path = worn->paths.jump(b.path, b.last, b.clock_sec);
		if (factory_alive()) {
			bullet_factory->look_paths_changed();
		}
	}
}

// Reads the look (user code: its script, its signals, its textures) and puts it
// on: at the end of begin_life or in flight.
void BulletVolley2D::look_put_on(const Ref<BulletLook2D> &new_look, const Ref<Mesh> &plain_mesh, const Ref<Material> &plain_material) {
	const Ref<Mesh> mesh = plain_mesh; // the caller's may be the fields written here
	const Ref<Material> material = plain_material;
	std::shared_ptr<LookStage2D> stage;
	if (new_look.is_valid() && bullet_factory != nullptr && factory_alive()) {
		stage = bullet_factory->look_stage_for(new_look, cache_texture_rotation_radians);
	}
	if (look == nullptr) {
		look.reset(new VolleyLook2D());
	}
	const bool was_dressed = worn != nullptr;
	look->end_paths();
	const std::shared_ptr<LookStage2D> old = std::move(look->stage); // drops last: its look's farewell is user code
	look->stage = stage;
	worn = stage.get();
	if (look_enabled != (worn != nullptr)) {
		// Another MultiMesh format: the colors move over, the rest is redrawn.
		PackedColorArray colors;
		if (colors_enabled) {
			colors = all_bullets_get_color(0, -1);
		}
		set_up_instance_format(colors_enabled, worn != nullptr);
		batch_buffer.resize((int64_t)amount_bullets * buffer_stride);
		if (colors_enabled) {
			all_bullets_set_colors(colors, false);
		}
	}
	if (worn != nullptr) {
		look->bullets.resize((size_t)amount_bullets);
		for (int i = 0; i < amount_bullets; ++i) {
			if (!was_dressed) {
				look_begin_bullet(i);
			}
			// During begin_life nobody is in the live set yet: all of them fly.
			if (!is_active || all_bullets_enabled_set.contains(i)) {
				look_begin_path(look->bullets[(size_t)i]);
			}
		}
		look->plain_mesh = mesh;
		look->plain_material = material;
		multi->set_mesh(worn->flight.mesh);
	} else {
		look->bullets.clear();
		look->plain_mesh.unref();
		look->plain_material.unref();
	}
	if (worn == nullptr && mesh.is_valid()) {
		multi->set_mesh(mesh);
	} else if (worn == nullptr) {
		if (owned_quad_mesh.is_null()) {
			owned_quad_mesh.instantiate();
		}
		owned_quad_mesh->set_size(upright_quad_size2d(texture_size));
		multi->set_mesh(owned_quad_mesh);
	}
	look_redraw_all();
	const Ref<Material> drawn_with = worn != nullptr ? Ref<Material>(worn->flight.material) : material;
	run_user_code2d([&]() { set_material(drawn_with); }); // Godot's property_list_changed
}

Ref<Mesh> BulletVolley2D::get_plain_mesh() const {
	const Ref<Mesh> mesh = worn != nullptr ? look->plain_mesh : (multi.is_valid() ? multi->get_mesh() : Ref<Mesh>());
	return mesh == owned_quad_mesh ? Ref<Mesh>() : mesh;
}

Ref<Material> BulletVolley2D::get_plain_material() const {
	return worn != nullptr ? look->plain_material : get_material();
}

void BulletVolley2D::look_forget() {
	worn = nullptr;
	Ref<Mesh> mesh; // drop last: a script's farewell is user code
	Ref<Material> material;
	if (look != nullptr) {
		look->end_paths();
		std::swap(mesh, look->plain_mesh);
		std::swap(material, look->plain_material);
		const std::shared_ptr<LookStage2D> old = std::move(look->stage);
		look->stage.reset();
	}
	if (look_enabled != fired_in_look) {
		// Dressed or undressed in flight: back into the bucket it came from,
		// or every such shot would miss the pool and fill another bucket.
		set_up_instance_format(colors_enabled, fired_in_look);
		batch_buffer.resize((int64_t)amount_bullets * buffer_stride);
		batch_buffer.fill(0.0f);
	}
}

void BulletVolley2D::look_redraw_all() {
	if ((int)all_cached_instance_transforms.size() != amount_bullets || (int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	const Transform2D node_global = get_global_transform();
	const bool is_identity = node_global == Transform2D() || !is_transform_invertible_safe(node_global);
	const Transform2D to_local = is_identity ? Transform2D() : node_global.affine_inverse();
	float *w = batch_buffer.ptrw();
	// During begin_life nobody is in the live set yet: all of them are drawn.
	const bool all_new = !is_active;
	for (int i = 0; i < amount_bullets; ++i) {
		float *at = w + i * buffer_stride;
		if (!all_new && !all_bullets_enabled_set.contains(i)) {
			std::fill(at, at + 8, 0.0f);
		} else if (worn != nullptr) {
			look_write(i, at, to_local, is_identity);
		} else {
			write_multimesh_transform2d(at, to_local_for_multimesh(all_cached_instance_transforms[(size_t)i]));
		}
	}
	upload_drawing();
}

void BulletVolley2D::look_write(int bullet_index, float *w, const Transform2D &to_local, bool is_identity) const {
	const Transform2D &pose = all_cached_instance_transforms[(size_t)bullet_index];
	const VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	Vector2 axis_x = pose.columns[0] * texture_size.x;
	Vector2 axis_y = pose.columns[1] * texture_size.y;
	Vector2 origin = pose.columns[2];
	Vector2 step = b.step;
	if (!is_identity) {
		const Vector2 local_x = to_local.basis_xform(axis_x);
		const Vector2 local_y = to_local.basis_xform(axis_y);
		const Vector2 local_origin = to_local.xform(origin);
		if (is_finite_pose2d(local_x, local_y, local_origin)) {
			axis_x = local_x;
			axis_y = local_y;
			origin = local_origin;
			step = to_local.basis_xform(step);
		}
	}
	write_look_pose2d(w, axis_x, axis_y, origin, step);
	write_look_custom2d(w + buffer_stride - 4, b.wake, b.clock_sec, b.clock_turns != 0, b.seed);
	if (worn->paths.is_used()) {
		look->catch_up_paths();
		LookPaths2D::write_code(w + buffer_stride - 4, b.path);
	}
}

// The end of a dressed volley's tick, in place of the plain transforms.
void BulletVolley2D::look_tick(double delta) {
	if (worn == nullptr || (int)look->bullets.size() != amount_bullets || (int)batch_buffer.size() != amount_bullets * buffer_stride) {
		return;
	}
	const Transform2D node_global = get_global_transform();
	if (!is_transform_invertible_safe(node_global)) {
		return;
	}
	const bool is_identity = node_global == Transform2D();
	const Transform2D to_local = is_identity ? Transform2D() : node_global.affine_inverse();
	const bool interpolates = bullet_factory != nullptr && bullet_factory->use_physics_interpolation && (int)all_previous_instance_transf.size() == amount_bullets;
	const float step_sec = (float)delta;
	const float per_sec = step_sec > 0.0f ? 1.0f / step_sec : 0.0f;
	const float ease = 1.0f - std::exp(-step_sec / LOOK_WAKE_SEC2D);
	LookPaths2D &paths = worn->paths;
	const bool has_paths = paths.is_used() && factory_alive();
	look->catch_up_paths();
	const double world_step = has_paths ? bullet_factory->look_step_sec() : 0.0;
	const float share = world_step > 0.0 ? (float)(delta / world_step) : 1.0f;
	bool turned = false;
	float *w = batch_buffer.ptrw();
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		const Transform2D &pose = all_cached_instance_transforms[(size_t)i];
		VolleyLook2D::Bullet &b = look->bullets[(size_t)i];
		if (has_paths) {
			if (b.path == 0) {
				look_begin_path(b);
			}
			if (b.path != 0 && step_sec > 0.0f) {
				paths.follow(b.path, b.last, pose.columns[2], b.clock_sec, step_sec, share);
				if (b.clock_sec + step_sec >= (float)LOOK_CLOCK_SEC2D) {
					paths.turn_clock_back(b.path, (float)LOOK_CLOCK_SEC2D * std::floor((b.clock_sec + step_sec) / (float)LOOK_CLOCK_SEC2D));
				}
			}
		}
		follow_bullet2d(b, pose.columns[2], step_sec, per_sec, ease);
		look_write(i, w + i * buffer_stride, to_local, is_identity);
		if (interpolates && !turned) {
			const Transform2D &before = all_previous_instance_transf[(size_t)i];
			turned = pose.columns[0] != before.columns[0] || pose.columns[1] != before.columns[1];
		}
	}
	look->turned = turned;
	if (turned) {
		drawing_changed = true; // this frame's look_draw_turns uploads it
	} else {
		upload_drawing();
	}
	if (worn->has_timed_bursts && delta > 0.0) {
		look_throw_timed(delta);
	}
}

void BulletVolley2D::look_throw_timed(double delta) {
	for (const std::unique_ptr<LookBurstStage2D> &burst : worn->bursts) {
		if (!(burst->every_sec > 0.0)) {
			continue;
		}
		for (const int i : all_bullets_enabled_set.get_active_indexes()) {
			// Neighbors do not throw in step.
			const VolleyLook2D::Bullet &b = look->bullets[(size_t)i];
			// Only the shader clock wraps. A burst can span a turn or
			// fall on the very tick the clock starts over.
			const double age = (double)b.clock_turns * LOOK_CLOCK_SEC2D + b.clock_sec;
			const double at = age / burst->every_sec + (double)b.seed / LOOK_SEEDS2D;
			if (std::floor(at) != std::floor(at - std::min(delta, age) / burst->every_sec) && burst->is_thrown_now()) {
				look_throw(*burst, i, all_cached_instance_transforms[(size_t)i]);
			}
		}
	}
}

LookGhost2D BulletVolley2D::look_ghost_of(int bullet_index, const Transform2D &at) const {
	LookGhost2D ghost;
	ghost.axis_x = at.columns[0] * texture_size.x;
	ghost.axis_y = at.columns[1] * texture_size.y;
	ghost.origin = at.columns[2];
	ghost.color = get_modulate() * get_self_modulate();
	if (colors_enabled) {
		ghost.color *= get_bullet_color(bullet_index);
	}
	ghost.z_index = get_z_index();
	ghost.z_as_relative = is_z_relative();
	ghost.visibility_layer = (int)get_visibility_layer();
	ghost.light_mask = get_light_mask();
	ghost.y_sort_offset = (float)y_sort_offset;
	return ghost;
}

void BulletVolley2D::look_throw_all(int trigger, int bullet_index, const Transform2D &at) {
	if (bullet_index < 0 || bullet_index >= amount_bullets || !is_finite_pose2d(at.columns[0], at.columns[1], at.columns[2])) {
		return;
	}
	for (const std::unique_ptr<LookBurstStage2D> &burst : worn->bursts) {
		if ((burst->trigger_mask & (1u << trigger)) != 0 && burst->is_thrown_now()) {
			look_throw(*burst, bullet_index, at);
		}
	}
}

void BulletVolley2D::look_throw(LookBurstStage2D &burst, int bullet_index, const Transform2D &at) {
	if (bullet_factory == nullptr || !factory_alive() || bullet_factory->looks == nullptr) {
		return;
	}
	LookGhost2D ghost = look_ghost_of(bullet_index, at);
	ghost.wake = wake_of2d(all_cached_velocity[(size_t)bullet_index]);
	const real_t speed = ghost.wake.length();
	Vector2 front = ghost.axis_x;
	Vector2 aside = ghost.axis_y;
	if (speed > 0.0f) {
		// Along the flight, however the bullet is turned (the shader takes the
		// turn of its texture off again).
		const Vector2 along = (ghost.wake / speed).rotated(worn->art);
		const real_t side = front.x * aside.y - front.y * aside.x < 0.0f ? -1.0f : 1.0f;
		front = along * front.length();
		aside = Vector2(-along.y, along.x) * (aside.length() * side);
	}
	ghost.origin += burst.place_off(front, aside);
	ghost.axis_x = front * burst.scale;
	ghost.axis_y = aside * burst.scale;
	ghost.delay_sec = burst.delay_sec;
	ghost.y_sort_offset += burst.y_sort_offset;
	ghost.seed = (int)(CosmeticRng2D::next_u32() % LOOK_SEEDS2D);
	ghost.number = bullet_factory->looks->next_number();
	bullet_factory->look_add_ghost(burst.ghosts, ghost, **worn->look);
	const Ref<BulletSoundData2D> sound = burst.burst->get_sound();
	if (sound.is_valid() && sound->get_enabled() && burst.delay_sec > 0.0) {
		bullet_factory->play_sound_later(sound, ghost.origin, burst.delay_sec, sound_volume_offset_db, sound_listener_spec(), amount_bullets);
	} else if (sound.is_valid() && sound->get_enabled()) {
		bullet_factory->sound_offer(sound.ptr(), ghost.origin, sound_volume_offset_db, sound_listener_spec(), amount_bullets); // it stays where the burst is
	}
}

// The bullet is gone; its sparks and smoke are still in the air (`afterglow`).
void BulletVolley2D::look_bullet_leaves(int bullet_index, bool afterglow) {
	if (worn == nullptr || bullet_index >= (int)look->bullets.size()) {
		return;
	}
	VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	look->catch_up_paths();
	if (!afterglow || !worn->leaves_afterglow || bullet_factory == nullptr || !factory_alive() || (worn->paths.is_used() && b.path == 0)) {
		look->end_path(b);
		return;
	}
	LookGhost2D ghost = look_ghost_of(bullet_index, all_cached_instance_transforms[(size_t)bullet_index]);
	ghost.wake = b.wake;
	ghost.clock_sec = b.clock_sec;
	ghost.is_old = b.clock_turns != 0;
	ghost.seed = b.seed; // the dice it flew with
	ghost.path = b.path;
	if (bullet_factory->look_add_ghost(worn->afterglow, ghost, **worn->look)) {
		b.path = 0; // the ghost's now
	} else {
		look->end_path(b);
	}
}

void BulletVolley2D::set_look(const Ref<BulletLook2D> &new_look) {
	if (reject_pooled_handle("set_look")) {
		return;
	}
	if (multi.is_null() || (int)all_cached_instance_transforms.size() != amount_bullets) {
		UtilityFunctions::push_error("set_look: this volley was never spawned through BulletFactory2D, nothing changed.");
		return;
	}
	const GuardedScope2D guard(this, emit_guard);
	const int life = volley_generation;
	const uint64_t self_id = get_instance_id();
	const Ref<BulletLook2D> held = new_look;
	if (held.is_valid() && (!factory_alive() || !bullet_factory->look_listen(held) || is_queued_for_deletion() || volley_generation != life || life_released)) {
		return; // a `changed` handler of the look ended this life
	}
	if (held != get_look()) {
		look_put_on(held, get_plain_mesh(), get_plain_material());
		if (is_active && !user_code_freed2d(this, self_id)) {
			hint_first_draw();
		}
	}
}

// Is the first of its kind drawn without a warm-up? (BulletFactory2D::debugger_first_draw)
void BulletVolley2D::hint_first_draw() const {
	if (bullet_factory == nullptr || !factory_alive() || !bullet_factory->debugger_listens()) {
		return;
	}
	const Ref<Material> material = get_material();
	const Resource *named = worn != nullptr ? (const Resource *)worn->look.ptr() : material.ptr();
	const DrawnAs2D plain = colors_enabled ? DrawnAs2D::COLORED_BULLETS : DrawnAs2D::BULLETS;
	const DrawnAs2D dressed = colors_enabled ? DrawnAs2D::COLORED_LOOK_BULLETS : DrawnAs2D::LOOK_BULLETS;
	bullet_factory->debugger_first_draw(material, worn != nullptr ? dressed : plain, named);
}

Ref<BulletLook2D> BulletVolley2D::get_look() const {
	return worn != nullptr ? worn->look : Ref<BulletLook2D>();
}

Dictionary BulletVolley2D::debug_get_bullet_look_info(int bullet_index) const {
	Dictionary out;
	if (!validate_bullet_index(bullet_index, "debug_get_bullet_look_info") || worn == nullptr) {
		return out;
	}
	const VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	out["step"] = b.step;
	out["wake"] = b.wake;
	out["clock_sec"] = b.clock_sec;
	out["seed"] = b.seed;
	out["is_old"] = b.clock_turns != 0;
	out["has_path"] = b.path != 0;
	return out;
}

Vector2 BulletVolley2D::debug_get_look_path_place(int bullet_index, double sec_ago) const {
	if (!validate_bullet_index(bullet_index, "debug_get_look_path_place") || worn == nullptr) {
		return Vector2();
	}
	const VolleyLook2D::Bullet &b = look->bullets[(size_t)bullet_index];
	return worn->paths.place_at(look->path_epoch == worn->paths.get_epoch() ? b.path : 0, b.last, b.clock_sec, b.clock_sec - (float)sec_ago);
}

} // namespace BlastBullets2D
