// Splitting on the volley side: arming (the spawner's shared config, or
// split_set_data), the capture of a dying bullet (split_capture, called by
// every death path BEFORE the disable: the last disable pools this volley),
// the per-volley split timer, and seeding a child volley. The spawns
// themselves are the factory's (flush_splits in bullet_factory2d_split.cpp).

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/user_code_scope2d.hpp"

using namespace godot;

namespace BlastBullets2D {

// `config` by value: the assignment below drops the volley's previous config,
// whose Ref to its split chain is then the last one. A script resource's
// PREDELETE is user code that may free the caller whose member a `const &`
// parameter would alias (BulletSpawner2D::apply_volley_split passes
// split_shared), so the callee must own what it reads afterwards.
void BulletVolley2D::split_arm(std::shared_ptr<SplitConfig2D> config, const Ref<BulletVolleyData2D> &spawn_data, int depth, uint64_t shot_salt) {
	// Move the old values out first: letting the member assignment drop the
	// last Ref to an old split chain / spawn data runs script PREDELETE code
	// that may free this volley. The new values are written while the locals
	// keep the old ones alive; the locals drop at function end, after the
	// last read of `this`.
	std::shared_ptr<SplitConfig2D> previous_config = split_config;
	Ref<BulletVolleyData2D> previous_data = split_spawn_data;
	split_config = config;
	split_spawn_data = config != nullptr ? spawn_data : Ref<BulletVolleyData2D>();
	split_shot_salt = config != nullptr ? shot_salt : 0;
	split_depth = config != nullptr ? Math::max(0, depth) : 0;
	// What this life already spent stays spent (the timer of a chain that
	// fired, max_splits_per_bullet's counts): begin_life starts a life over.
	split_timer_idle_chain = nullptr;
	split_arming_cache.reset();
	split_arming_cache_serial = 0;
	// previous_data / previous_config drop here; nothing below touches `this`.
}

int BulletVolley2D::split_capture(int bullet_index, int cause, const Transform2D &pose) {
	const SplitConfig2D *config = split_config.get();
	if (config == nullptr || !config->enabled || config->split.is_null() || bullet_factory == nullptr || !factory_alive() || pickup_data.is_valid()) {
		return 0;
	}
	if (bullet_index < 0 || bullet_index >= amount_bullets || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_direction.size()) {
		return 0;
	}
	if (bullet_factory->get_is_tearing_down()) {
		return 0;
	}
	const Ref<BulletSplitStage2D> stage = config->split->get_stage_for_depth(split_depth);
	if (stage.is_null()) {
		return 0;
	}
	bool wanted = false;
	switch (cause) {
		case SPLIT_CAUSE_HIT:
			wanted = stage->split_on_hit;
			break;
		case SPLIT_CAUSE_LIFETIME_OVER:
			wanted = stage->split_on_lifetime_over;
			break;
		case SPLIT_CAUSE_TIMER:
			wanted = stage->split_after_sec > 0.0;
			break;
		case SPLIT_CAUSE_DESPAWN:
			wanted = stage->split_on_despawn;
			break;
		case SPLIT_CAUSE_CLEAR:
			wanted = stage->split_on_clear;
			break;
		case SPLIT_CAUSE_MANUAL:
			wanted = true;
			break;
		case SPLIT_CAUSE_BOUNCE:
			wanted = stage->split_on_bounce;
			break;
		case SPLIT_CAUSE_NON_LETHAL_HIT:
			wanted = stage->split_on_non_lethal_hit;
			break;
		case SPLIT_CAUSE_HOMING_REACHED:
			wanted = stage->split_on_homing_reached;
			break;
		case SPLIT_CAUSE_GRAZE:
			wanted = stage->split_on_graze;
			break;
		default:
			break;
	}
	if (!wanted) {
		return 0;
	}
	const Ref<BulletVolleyData2D> data = stage->child_data.is_valid() ? stage->child_data : split_spawn_data;
	if (data.is_null()) {
		return 0;
	}
	return split_capture_stage(bullet_index, cause, pose, split_config, stage, data, split_depth, split_shot_salt);
}

int BulletVolley2D::split_capture_stage(int bullet_index, int cause, const Transform2D &pose, const std::shared_ptr<SplitConfig2D> &config, const Ref<BulletSplitStage2D> &stage, const Ref<BulletVolleyData2D> &data, int depth, uint64_t shot_salt) {
	// A bullet that already split max_splits_per_bullet times (it survived
	// its earlier splits) splits no more; the limit only counts surviving
	// parents (a bullet that died splitting and was revived splits again).
	// Manual splits ignore the limit and the odds (the script decided).
	if (cause != SPLIT_CAUSE_MANUAL && stage->parent_survives && stage->max_splits_per_bullet > 0 && bullet_index < (int)split_counts.size() && (int64_t)split_counts[bullet_index] >= (int64_t)stage->max_splits_per_bullet) {
		return 0;
	}
	if (cause != SPLIT_CAUSE_MANUAL && stage->chance < 1.0) {
		if (stage->chance <= 0.0) {
			return 0;
		}
		const double roll = stage->seed != 0 ? split_seeded_unit(stage->seed, split_roll_salt(shot_salt, split_count_of(bullet_index)), depth, bullet_index, 0, SPLIT_ROLL_CHANCE) : UtilityFunctions::randf();
		if (roll >= (double)stage->chance) {
			return 0;
		}
	}
	if (!bullet_factory->split_has_room()) {
		++split_queue_block_total; // transient: the queue drains in a sweep
		return 0; // the queue is full: no split (counted and warned once)
	}
	SplitRequest2D request;
	request.config = config;
	request.stage = stage;
	request.data = data;
	request.stage_data = stage->child_data.is_valid();
	// A parent still growing in: full-size children. The drawn pose carries
	// the parent's texture rotation (cosmetic): stripped, so the children's
	// spawn applies a texture rotation once (like the tick's own strip).
	request.pose = full_grown2d(pose);
	if (cache_texture_rotation_radians != 0.0) {
		request.pose = request.pose.rotated_local(-cache_texture_rotation_radians);
	}
	request.direction = all_cached_direction[bullet_index];
	request.speed = all_cached_speed[bullet_index];
	request.max_speed = bullet_index < (int)all_cached_max_speed.size() ? all_cached_max_speed[bullet_index] : request.speed;
	request.acceleration = bullet_index < (int)all_cached_acceleration.size() ? all_cached_acceleration[bullet_index] : 0.0f;
	request.speed_factor = get_speed_factor(bullet_index);
	request.inherited_velocity = inherited_velocity_offset;
	if (bounce_frames_active && bullet_index < (int)all_bounce_frame.size()) {
		request.framed = true;
		request.frame_x = all_bounce_frame[bullet_index].x_axis;
		request.frame_y = all_bounce_frame[bullet_index].y_axis;
	}
	request.gun_mask = gun_mask;
	request.owner_id = owner_spawner_id;
	request.source_volley_id = get_instance_id();
	request.source_life = volley_generation;
	request.shot_salt = shot_salt;
	request.roll_salt = split_roll_salt(shot_salt, split_count_of(bullet_index));
	request.parent_key = get_pool_key();
	request.parent_index = bullet_index;
	request.child_depth = depth + 1;
	request.cause = cause;
	request.collision_count = bullet_index < (int)bullets_current_collision_count.size() ? bullets_current_collision_count[bullet_index] : 0;
	if (stage->keep_custom_data) {
		request.custom_data = bullet_get_custom_data(bullet_index);
	}
	if (stage->keep_homing) {
		// The target the bullet chases now: its own front, else the shared front.
		if (bullet_index < (int)all_homing_count.size() && bullet_index < (int)all_bullet_homing_targets.size() && all_homing_count[bullet_index] > 0 && !all_bullet_homing_targets[bullet_index].empty()) {
			request.homing = all_bullet_homing_targets[bullet_index].front();
		} else if (!shared_homing_deque.empty()) {
			request.homing = shared_homing_deque.front();
		}
		SplitRequest2D::HomingSteering &s = request.steering;
		s.smoothing = (use_per_bullet_homing_smoothing && bullet_index < (int)all_bullet_homing_smoothing.size()) ? all_bullet_homing_smoothing[bullet_index] : homing_smoothing;
		s.update_interval = homing_update_interval;
		s.distance_before_reached = homing_distance_before_reached;
		s.delay_sec = homing_delay_sec;
		s.duration_sec = homing_duration_sec;
		s.lose_range_px = homing_lose_range_px;
		s.reach_counts_bullet_size = homing_reach_counts_bullet_size;
		s.take_control = homing_take_control_of_texture_rotation;
		s.steered = homing_steers_bullet(bullet_index) || (bullet_index < (int)all_orbiting_status.size() && all_orbiting_status[bullet_index] != 0);
		s.auto_pop_shared = shared_homing_deque_auto_pop_after_target_reached;
		s.auto_pop_bullet = bullet_homing_auto_pop_after_target_reached;
		request.has_steering = true;
	}
	// The parent's own per-bullet settings (its entries of per-bullet arrays
	// or per-bullet writes), for every child that copies the parent's data.
	if (!request.stage_data) {
		if (bullet_index < (int)all_bullet_curves_data.size() && all_bullet_curves_data[bullet_index].is_valid()) {
			request.curves = all_bullet_curves_data[bullet_index];
		}
		if (bullet_index < (int)all_bullet_wobble_data.size() && all_bullet_wobble_data[bullet_index].is_valid()) {
			request.wobble = all_bullet_wobble_data[bullet_index];
		}
		if (bullet_index < (int)has_per_bullet_gravity.size() && has_per_bullet_gravity[bullet_index] && bullet_index < (int)all_gravity.size()) {
			request.gravity = all_gravity[bullet_index];
			request.has_gravity = true;
		}
		if (bullet_index < (int)has_per_bullet_rotation_data.size() && has_per_bullet_rotation_data[bullet_index] && bullet_index < (int)all_rotation_speed.size() && bullet_index < (int)all_max_rotation_speed.size() && bullet_index < (int)all_rotation_acceleration.size()) {
			request.rotation_speed = all_rotation_speed[bullet_index];
			request.max_rotation_speed = all_max_rotation_speed[bullet_index];
			request.rotation_acceleration = all_rotation_acceleration[bullet_index];
			request.has_rotation = true;
		}
		if (colors_enabled) {
			request.color = get_bullet_color(bullet_index);
			request.has_color = true;
		}
	}
	if (stage->keep_graze || stage->keep_sound || stage->keep_flock) {
		// One snapshot per arming change of this life, shared by its requests.
		if (split_arming_cache == nullptr || split_arming_cache_serial != split_arming_serial) {
			std::shared_ptr<SplitArming2D> arming(new SplitArming2D());
			for (int z = 0; z < graze_zone_slots && z < MAX_GRAZE_ZONES; ++z) {
				arming->graze_zones[z] = graze_zones[z];
			}
			arming->graze_slots = graze_zone_slots;
			arming->graze_detector = graze_detector;
			arming->graze_target_group = graze_target_group;
			arming->sound_effects = sound_effects;
			arming->sound_detector = sound_detector;
			arming->sound_listener_group = sound_listener_group;
			arming->sound_volume_offset_db = sound_volume_offset_db;
			arming->flock = flock_config;
			split_arming_cache = arming;
			split_arming_cache_serial = split_arming_serial;
		}
		request.arming = split_arming_cache;
	}
	bullet_factory->split_enqueue(std::move(request));
	if (cause == SPLIT_CAUSE_MANUAL && split_manual_tally != nullptr) {
		++*split_manual_tally;
	}
	if ((int)split_counts.size() != amount_bullets) {
		split_counts.assign(amount_bullets, 0);
	}
	static_assert(sizeof(split_counts[0]) >= sizeof(int32_t), "a split count holds every max_splits_per_bullet");
	if (split_counts[bullet_index] < (uint32_t)INT32_MAX) {
		++split_counts[bullet_index];
	}
	++split_record_total;
	// The split's own report, at the parent's pose (no user code: offers and
	// one-shot effects only).
	sound_fire(BulletSoundData2D::SOUND_ON_SPLIT, bullet_index, pose.get_origin());
	fire_event(EFFECT_ON_SPLIT, bullet_index, pose);
	fx_fire_oneshot(EFFECT_ON_SPLIT, bullet_index, pose);
	int flags = SPLIT_RECORDED;
	if (!stage->fire_death_effects) {
		flags |= SPLIT_SILENCE_DEATH;
	}
	if (stage->parent_survives && split_cause_survivable(cause)) {
		flags |= SPLIT_PARENT_SURVIVES;
	}
	return flags;
}

Ref<BulletVolleyData2D> BulletVolley2D::build_status_split_fallback_data() const {
	Ref<BulletVolleyData2D> data;
	data.instantiate();
	// Visuals and drawing
	data->look = get_look();
	data->sprite_frames = anim_source;
	data->animation = anim_name;
	data->texture_size = texture_size;
	data->texture_rotation_radians = cache_texture_rotation_radians;
	data->rotate_only_textures = rotate_only_textures;
	data->is_texture_rotation_permanent = cache_texture_rotation_permanent;
	data->z_index = get_z_index();
	data->y_sort_offset = y_sort_offset;
	data->light_mask = get_light_mask();
	data->visibility_layer = get_visibility_layer();
	data->self_modulate = fade_base_modulate;
	data->use_bullet_colors = colors_enabled;
	data->override_frame_color = anim_override_frame_color;
	data->scale_in_sec = scale_in_sec;
	data->scale_in_from = scale_in_from;
	data->fade_in_sec = fade_in_sec;
	data->fade_out_sec = fade_out_sec;
	data->modulate_ramp = fade_modulate_ramp;
	if (!look_enabled) {
		if (multi.is_valid()) {
			data->mesh = multi->get_mesh();
		}
		data->material = get_material();
		if (!applied_instance_shader_keys.empty()) {
			Dictionary params;
			for (const String &key : applied_instance_shader_keys) {
				params[key] = get_instance_shader_parameter(StringName(key));
			}
			data->instance_shader_parameters = params;
		}
	}
	// Lifetime
	data->is_life_time_infinite = is_life_time_infinite;
	data->max_life_time = max_life_time > 0.0 ? max_life_time : 1.0;
	data->is_life_time_over_signal_enabled = is_life_time_over_signal_enabled;
	data->ignore_despawn_bounds = ignore_despawn_bounds;
	// Motion, rotation, curves, wobble, gravity, drag
	data->shared_bullet_speed_data = shared_bullet_speed_data;
	data->shared_bullet_curves_data = shared_bullet_curves_data;
	data->adjust_direction_based_on_rotation = adjust_direction_based_on_rotation;
	data->shared_bullet_rotation_data = shared_bullet_rotation_data;
	data->stop_rotation_when_max_reached = stop_rotation_when_max_reached;
	data->shared_bullet_wobble_data = shared_bullet_wobble_data;
	data->gravity = gravity;
	data->gravity_delay_sec = gravity_delay_sec;
	data->gravity_duration_sec = gravity_duration_sec;
	data->linear_drag = linear_drag;
	// Shared movement pattern flags
	data->shared_movement_pattern_face_movement_direction = shared_movement_pattern_face_movement_direction;
	data->shared_movement_pattern_repeat = shared_movement_pattern_repeat;
	// Bounce and ricochet
	data->bounce_mask = bounce_mask;
	data->bounce_tilemap_layers = bounce_tilemap_layers;
	data->bounce_strength = (double)bounce_strength;
	data->bounce_push_assist = bounce_push_assist;
	data->bounce_charge_amplify = bounce_charge_amplify;
	data->bounce_hit_consumed = bounce_hit_consumed;
	data->bounce_max_count = bounce_max_count;
	data->bounce_mode = bounce_mode;
	data->bounce_rotate_texture = bounce_rotate_texture;
	data->bounce_rotation_smooth = (double)bounce_rotation_smooth;
	data->bounce_randomness_deg = (double)bounce_randomness_deg;
	data->bounce_cooldown_sec = (double)bounce_cooldown_sec;
	data->bounce_debounce_sec = (double)bounce_debounce_sec;
	// Homing
	data->homing_smoothing = (double)homing_smoothing;
	data->homing_update_interval = (double)homing_update_interval;
	data->homing_distance_before_reached = (double)homing_distance_before_reached;
	data->homing_reach_counts_bullet_size = homing_reach_counts_bullet_size;
	data->homing_take_control_of_texture_rotation = homing_take_control_of_texture_rotation;
	data->bullet_homing_auto_pop_after_target_reached = bullet_homing_auto_pop_after_target_reached;
	data->shared_homing_deque_auto_pop_after_target_reached = shared_homing_deque_auto_pop_after_target_reached;
	data->homing_delay_sec = (double)homing_delay_sec;
	data->homing_duration_sec = (double)homing_duration_sec;
	data->homing_lose_range_px = (double)homing_lose_range_px;
	// Collision, combat hits, custom data, attachments, effect layers
	if (physics_server != nullptr && area.is_valid()) {
		data->collision_layer = (int)get_collision_layer();
		data->collision_mask = (int)get_collision_mask();
	}
	data->collision_shape = cached_collision_shape;
	data->collision_shape_offset = cache_collision_shape_offset;
	data->monitorable = get_monitorable();
	data->continuous_collision = continuous_collision;
	data->emit_collision_signals = emit_collision_signals;
	data->collision_dedup_by_object = collision_dedup_by_object;
	data->bullet_max_collision_count = bullet_max_collision_count;
	data->shared_bullets_custom_data = shared_bullets_custom_data;
	data->hits = hits;
	data->shared_bullet_attachment = shared_attachment_scene;
	data->shared_bullet_attachment_offset = shared_attachment_offset;
	data->shared_bullet_attachment_stick_relative_to_bullet = shared_attachment_stick;
	if (!fx_data_layers.is_empty()) {
		data->effect_layers = fx_data_layers.duplicate();
	}
	return data;
}

bool BulletVolley2D::status_split_bullet(int bullet_index, const Ref<BulletSplitData2D> &status_split) {
	if (status_split.is_null() || pickup_data.is_valid() || bullet_factory == nullptr || !factory_alive() || bullet_factory->get_is_tearing_down()) {
		return false;
	}
	if (bullet_index < 0 || bullet_index >= amount_bullets || !all_bullets_enabled_set.contains(bullet_index) || bullet_index >= (int)all_cached_instance_transforms.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_direction.size()) {
		return false;
	}
	const Ref<BulletSplitStage2D> stage = status_split->get_stage_for_depth(0);
	if (stage.is_null()) {
		return false;
	}
	Ref<BulletVolleyData2D> data = stage->child_data;
	if (data.is_null()) {
		data = split_spawn_data;
	}
	if (data.is_null() && life_spawn_data_id != 0) {
		if (BulletVolleyData2D *origin = Object::cast_to<BulletVolleyData2D>(ObjectDB::get_instance(ObjectID(life_spawn_data_id)))) {
			data = Ref<BulletVolleyData2D>(origin);
		}
	}
	if (data.is_null()) {
		data = build_status_split_fallback_data();
	}
	std::shared_ptr<SplitConfig2D> config(new SplitConfig2D());
	config->split = status_split;
	const int flags = split_capture_stage(bullet_index, SPLIT_CAUSE_MANUAL, all_cached_instance_transforms[(size_t)bullet_index], config, stage, data, 0, (uint64_t)volley_generation);
	if (!(flags & SPLIT_RECORDED)) {
		return false;
	}
	disable_bullet_core(bullet_index, true, false, "split");
	return true;
}

bool BulletVolley2D::split_on_event(int bullet_index, int cause, const Transform2D &pose) {
	const int flags = split_capture(bullet_index, cause, pose);
	if (!(flags & SPLIT_RECORDED) || (flags & SPLIT_PARENT_SURVIVES)) {
		return false;
	}
	// The children replace it: no death effect of its own (it did not die),
	// On Split already fired. Attachment callbacks run inside.
	disable_bullet_core(bullet_index, true, false, "split");
	return true;
}

int BulletVolley2D::split_live_bullets(const std::vector<int> &indexes, int cause, int death_trigger) {
	// The stage decides whether the parents stay (no disable, no user code)
	// or leave through the batch disable (attachment callbacks run inside).
	const Ref<BulletSplitStage2D> stage = split_config != nullptr && split_config->split.is_valid() ? split_config->split->get_stage_for_depth(split_depth) : Ref<BulletSplitStage2D>();
	if (stage.is_valid() && stage->parent_survives && split_cause_survivable(cause)) {
		int recorded = 0;
		for (const int i : indexes) {
			if (i >= 0 && i < (int)all_cached_instance_transforms.size() && all_bullets_enabled_set.contains(i) && (split_capture(i, cause, all_cached_instance_transforms[i]) & SPLIT_RECORDED)) {
				++recorded;
			}
		}
		return recorded;
	}
	// Only the bullets that split leave (a lost roll, a reached
	// max_splits_per_bullet or a missing child data keeps the bullet).
	// A manual split leaves like a clear (On Clear): its own name in the log.
	disable_bullets_bulk(indexes, death_trigger, nullptr, cause, true, cause == SPLIT_CAUSE_MANUAL ? "split_manual" : "split");
	return -1; // the caller counts through the factory (the batch may free things)
}

void BulletVolley2D::split_check_timer() {
	if (split_config == nullptr || !split_config->enabled || split_config->split.is_null() || active_bullets_counter <= 0) {
		return;
	}
	// Most stages have no timer: remember that until the chain or any
	// split rules change (the lookup reads a script Array every tick).
	const BulletSplitData2D *chain = split_config->split.ptr();
	if (split_timer_fired_chain != 0 && split_timer_fired_chain == (uint64_t)chain->get_instance_id()) {
		return; // this chain's timer already fired this life
	}
	if (split_timer_idle_chain == chain && split_timer_idle_epoch == BulletSplitStage2D::rules_epoch) {
		return;
	}
	const Ref<BulletSplitStage2D> stage = chain->get_stage_for_depth(split_depth);
	if (stage.is_null() || stage->split_after_sec <= 0.0) {
		split_timer_idle_chain = chain;
		split_timer_idle_epoch = BulletSplitStage2D::rules_epoch;
		return;
	}
	if (curves_elapsed_time < (double)stage->split_after_sec) {
		return;
	}
	// Local copy: the batch mutates the live set and runs attachment callbacks.
	const std::vector<int> live = all_bullets_enabled_set.get_active_indexes();
	const uint64_t recorded_before = split_record_total;
	const uint64_t blocked_before = split_queue_block_total;
	// The batch's attachment callbacks (on_bullet_disable) are user code: they
	// may free this volley (or replace the chain the stamp below names). Both
	// ids are read BEFORE it, so nothing of the volley is touched unless the
	// same instance still owns its id (the id-revalidation pattern, §12.4).
	const uint64_t self_id = get_instance_id();
	const uint64_t chain_id = (uint64_t)chain->get_instance_id();
	split_live_bullets(live, SPLIT_CAUSE_TIMER, -1);
	if (user_code_freed2d(this, self_id)) {
		return; // a callback freed this volley: read nothing more from it
	}
	// Spend the timer unless the factory's queue refused capture at some
	// bullet: that rejection is transient (the flush drains it this sweep),
	// so the timer retries next tick instead of staying spent forever. A
	// deterministic rejection (a lost chance roll, max_splits reached,
	// missing child data) and a recorded split both spend it: the roll
	// must not be taken again every tick (one roll per bullet per life).
	if (split_record_total != recorded_before || split_queue_block_total == blocked_before) {
		split_timer_fired_chain = chain_id;
	}
}

void BulletVolley2D::split_seed_children(const SplitRequest2D &request, const Vector2 *directions, const real_t *speed_multipliers, int count) {
	const BulletSplitStage2D *stage = request.stage.ptr();
	if (stage == nullptr) {
		return;
	}
	// A bounced parent hands its mirror frame on (before the velocities below
	// compose the mirrored drift).
	if (request.framed) {
		ensure_bounce_frames();
		BounceFrame2D frame;
		frame.x_axis = request.frame_x;
		frame.y_axis = request.frame_y;
		for (int i = 0; i < Math::min(count, (int)all_bounce_frame.size()); ++i) {
			all_bounce_frame[i] = frame;
		}
		bounce_frames_active = true;
	}
	const int limit = Math::min(count, Math::min(amount_bullets, Math::min((int)all_cached_speed.size(), (int)all_cached_direction.size())));
	const bool has_max = (int)all_cached_max_speed.size() >= limit;
	const bool has_acceleration = (int)all_cached_acceleration.size() >= limit;
	const bool shared_speed_curve = shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid();
	for (int i = 0; i < limit; ++i) {
		const real_t m = speed_multipliers[i];
		real_t speed = all_cached_speed[i];
		real_t max_speed = has_max ? all_cached_max_speed[i] : speed;
		real_t acceleration = has_acceleration ? all_cached_acceleration[i] : 0.0f;
		switch (stage->speed_mode) {
			case BulletSplitStage2D::SPEED_MULTIPLY_PARENT:
				speed = request.speed * m;
				max_speed = request.max_speed * m;
				acceleration = request.acceleration * m;
				break;
			case BulletSplitStage2D::SPEED_FIXED:
				speed = stage->fixed_speed * m;
				// A top speed of 0 means no cap: keep it unlimited.
				if (max_speed > 0.0f) {
					max_speed = Math::max(max_speed, speed);
				}
				break;
			case BulletSplitStage2D::SPEED_FROM_SPAWN_DATA:
			default:
				speed *= m;
				max_speed *= m;
				acceleration *= m;
				break;
		}
		// An overflowing product keeps the spawn data's motion.
		if (Math::is_finite(speed) && Math::is_finite(max_speed) && Math::is_finite(acceleration)) {
			all_cached_speed[i] = speed;
			if (has_max) {
				all_cached_max_speed[i] = max_speed;
			}
			if (has_acceleration) {
				all_cached_acceleration[i] = acceleration;
			}
		}
		// A speed curve of the children: the stage's factor, on top of the
		// parent's own while they fly its curve.
		const real_t curve_factor = request.stage_data ? m : m * request.speed_factor;
		if (curve_factor != (real_t)1.0) {
			multiply_speed_factor(i, curve_factor);
		}
		if (shared_speed_curve) {
			all_cached_speed[i] = scaled_curve_speed(i, get_bullet_curves_movement_speed(shared_bullet_curves_data.ptr()));
		}
		all_cached_direction[i] = directions[i];
		refresh_cached_velocity(i);
	}
	// The parent's per-bullet settings, on every child.
	if (request.curves.is_valid() || request.wobble.is_valid() || request.has_gravity || request.has_rotation) {
		Ref<BulletRotationData2D> rotation;
		if (request.has_rotation) {
			rotation.instantiate();
			rotation->rotation_speed = request.rotation_speed;
			rotation->max_rotation_speed = request.max_rotation_speed;
			rotation->rotation_acceleration = request.rotation_acceleration;
		}
		for (int i = 0; i < limit; ++i) {
			if (request.curves.is_valid()) {
				bullet_set_curves_data(i, request.curves);
			}
			if (request.wobble.is_valid()) {
				bullet_set_wobble_data(i, request.wobble);
			}
			if (request.has_gravity) {
				bullet_set_gravity(i, request.gravity);
			}
			if (rotation.is_valid()) {
				set_bullet_rotation_data(i, rotation);
			}
		}
	}
	if (stage->keep_collision_count && request.collision_count > 0) {
		const int n = Math::min(limit, (int)bullets_current_collision_count.size());
		for (int i = 0; i < n; ++i) {
			bullets_current_collision_count[i] = request.collision_count;
		}
	}
	if (stage->keep_custom_data && request.custom_data.is_valid()) {
		for (int i = 0; i < limit; ++i) {
			bullet_set_custom_data(i, request.custom_data);
		}
	}
	const SplitArming2D *arming = request.arming.get();
	if (arming != nullptr) {
		if (stage->keep_graze && arming->graze_slots > 0) {
			graze_arm(arming->graze_zones, arming->graze_slots, arming->graze_detector, arming->graze_target_group);
		}
		if (stage->keep_sound && !arming->sound_effects.empty()) {
			sound_release();
			sound_effects = arming->sound_effects;
			sound_detector = arming->sound_detector;
			sound_listener_group = arming->sound_listener_group;
			sound_volume_offset_db = arming->sound_volume_offset_db;
			sound_mask_epoch = BulletSoundData2D::mask_epoch - 1; // recompute the mask below
			sound_refresh_mask();
			++split_arming_serial;
		}
		if (stage->keep_flock && arming->flock != nullptr) {
			flock_set_config(arming->flock);
		}
	}
}

bool BulletVolley2D::split_set_data(const Ref<BulletSplitData2D> &split, const Ref<BulletVolleyData2D> &child_spawn_data) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("split_set_data")) {
		return false;
	}
	if (split.is_null()) {
		UtilityFunctions::push_error("split_set_data: split must be a BulletSplitData2D (split_clear() stops splitting), nothing changed.");
		return false;
	}
	if (pickup_data.is_valid()) {
		UtilityFunctions::push_error("split_set_data: pickups never split, nothing changed.");
		return false;
	}
	const Ref<BulletVolleyData2D> data = child_spawn_data.is_valid() ? child_spawn_data : split_spawn_data;
	if (data.is_null()) {
		UtilityFunctions::push_error("split_set_data: this volley has no spawn data to copy (pass child_spawn_data), nothing changed.");
		return false;
	}
	std::shared_ptr<SplitConfig2D> config(new SplitConfig2D());
	config->split = split;
	// A script call starts a fresh chain: generation 0 (children re-armed
	// this way split by the chain's first stage).
	split_arm(config, data, 0, (uint64_t)volley_generation);
	return true;
}

void BulletVolley2D::split_clear() {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("split_clear")) {
		return;
	}
	split_arm(nullptr, Ref<BulletVolleyData2D>(), 0);
}

Ref<BulletSplitData2D> BulletVolley2D::split_get_data() const {
	if (split_config == nullptr || !split_config->enabled) {
		return Ref<BulletSplitData2D>();
	}
	return split_config->split;
}

int BulletVolley2D::split_get_depth() const {
	return split_depth;
}

bool BulletVolley2D::split_bullet(int bullet_index) {
	if (!validate_bullet_index(bullet_index, "split_bullet") || reject_pooled_handle("split_bullet")) {
		return false;
	}
	if (!all_bullets_enabled_set.contains(bullet_index)) {
		return false;
	}
	return all_bullets_split(bullet_index, bullet_index) > 0;
}

int BulletVolley2D::all_bullets_split(int bullet_index_start, int bullet_index_end_inclusive) {
	if (reject_pooled_handle("all_bullets_split")) {
		return 0;
	}
	std::vector<int> picked;
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_split", [&](int i) {
		if (all_bullets_enabled_set.contains(i)) {
			picked.push_back(i);
		}
	});
	// A bullet that cannot split stays (never cleared for nothing).
	if (picked.empty() || !split_possible_now()) {
		return 0;
	}
	const std::shared_ptr<bool> life = factory_life;
	// Counts this call's own splits: attachment callbacks inside the batch
	// may split other bullets (which are theirs to count).
	int tally = 0;
	int *const outer_tally = split_manual_tally;
	split_manual_tally = &tally;
	const uint64_t self_id = get_instance_id();
	const int kept = split_live_bullets(picked, SPLIT_CAUSE_MANUAL, EFFECT_ON_CLEAR);
	if (!user_code_freed2d(this, self_id)) {
		split_manual_tally = outer_tally;
	}
	if (kept >= 0) {
		return kept; // the parents stayed: no user code ran
	}
	if (life != nullptr && !*life) {
		return 0; // a callback freed the factory
	}
	return tally;
}

bool BulletVolley2D::split_possible_now() const {
	if (split_config == nullptr || !split_config->enabled || split_config->split.is_null() || bullet_factory == nullptr || !factory_alive() || pickup_data.is_valid()) {
		return false;
	}
	const Ref<BulletSplitStage2D> stage = split_config->split->get_stage_for_depth(split_depth);
	return stage.is_valid() && (stage->child_data.is_valid() || split_spawn_data.is_valid());
}

} // namespace BlastBullets2D
