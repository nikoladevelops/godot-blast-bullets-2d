// LaserVolley2D lifecycle (begin_life / release_life, PREDELETE), the
// script API and the baked animations. The per-tick beam work lives in
// laser_volley2d_tick.cpp, drawing in laser_volley2d_render.cpp; the factory
// side (spawn, tick, pool, signals) in factory/bullet_factory2d_lasers.cpp.

#include "laser/laser_volley2d.hpp"

#include "core/live_object2d.hpp"
#include "core/physics_flush2d.hpp"
#include "laser/laser_geometry2d.hpp"
#include "targets/bullet_targets2d.hpp"

#include "bullet_spawner/laser_spawner2d.hpp"
#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/cached_string_names2d.hpp"
#include "core/color_math2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/node_baseline2d.hpp"
#include "core/signal_route2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "factory/graze_detector2d.hpp"

#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <limits>

using namespace godot;

namespace BlastBullets2D {

// ---- Baked animations ---------------------------------------------------------------

// One LaserData2D animation property under the shared SpriteFrames rules
// (sprite/sprite_anim2d.hpp): its "default" animation, else the first one
// with frames (lasers have no animation name to pick). Frames are optional:
// none assigned draws nothing. A laser bakes per shot, so each problem of a
// SpriteFrames is reported once per resource and property.
static void bake_laser_animation(const Ref<SpriteFrames> &sprite_frames, const StringName &animation, int slot, const char *property, FrameTextureCache2D *cache, SpriteAnim2D &out) {
	out.clear();
	if (sprite_frames.is_null()) {
		return;
	}
	const uint64_t id = (uint64_t)sprite_frames->get_instance_id();
	String prefix = String("LaserData2D.") + property;
	// Kind in the high bits, frame in the low ones: one report per problem.
	auto first_report = [&](int64_t kind, int64_t frame) {
		return WarnOnce2D::first(id, 26u, slot, kind * 65536 + frame);
	};
	const SpriteAnimChoice2D choice = resolve_sprite_animation2d(sprite_frames, animation);
	if (!choice.usable()) {
		if (first_report(0, 0)) {
			UtilityFunctions::push_error(prefix + ": sprite_frames has no animation with frames.");
		}
		return;
	}
	if (choice.pick == SpriteAnimPick2D::FELL_BACK && first_report(5, 0)) {
		UtilityFunctions::push_error(prefix + ": missing animation '" + String(animation) + "', falling back to '" + String(choice.anim) + "'.");
	}
	SpriteAnimBakeOptions2D options;
	options.cache = cache;
	SpriteAnimBakeReport2D report;
	const bool baked_ok = bake_sprite_animation2d(sprite_frames, choice.anim, options, out, report);
	String anim_text = prefix + ": animation '" + String(choice.anim) + "'";
	if (report.bad_speed && first_report(1, 0)) {
		UtilityFunctions::push_error(anim_text + " has invalid speed, using 1 fps.");
	}
	for (int frame : report.bad_duration_frames) {
		if (first_report(2, frame)) {
			UtilityFunctions::push_error(anim_text + " frame " + String::num_int64(frame) + " has non-finite duration, using 0.");
		}
	}
	if (report.null_frame >= 0 && first_report(3, report.null_frame)) {
		UtilityFunctions::push_error(anim_text + " frame " + String::num_int64(report.null_frame) + " has null texture.");
	}
	if (report.atlas_unreadable_frame >= 0 && first_report(4, report.atlas_unreadable_frame)) {
		UtilityFunctions::push_warning(anim_text + " frame " + String::num_int64(report.atlas_unreadable_frame) + " is an AtlasTexture whose region cannot be read, drawing its whole atlas.");
	}
	if (!baked_ok) {
		out.clear();
	}
}

FrameTextureCache2D *LaserVolley2D::live_frame_cache() const {
	return factory != nullptr && factory_life != nullptr && *factory_life ? &factory->frame_cache : nullptr;
}

// The looks of `d` on this laser: the body and the five point animations
// (baked again only when a look changed: LaserData2D::looks_serial), each
// look's canvas item (z order, material), the body material, the draw order
// and the body's texture repeat. Applied at begin_life and on every tick
// (O(1) when nothing changed), so data edits reach a laser in flight; a
// script's own material on the node stays until the data's changes.
bool LaserVolley2D::apply_looks(const LaserData2D &d, bool force) {
	const bool looks_changed = force || applied_looks_serial != d.looks_serial;
	const bool material_changed = force || applied_material != d.body_material;
	if (looks_changed || material_changed) {
		// Replacing a look (or the material) drops the old Ref, and a script
		// look's PREDELETE is user code that may free this laser or the
		// factory: the drops run under the emit guard (a free of this laser
		// is refused and queued) and the factory's cache is looked up again
		// before every bake (release_life does the same).
		const uint64_t self_id = get_instance_id();
		const uint32_t life = life_id;
		guarded_user_call2d(this, emit_guard, [&]() {
			if (looks_changed) {
				applied_looks_serial = d.looks_serial;
				bake_laser_animation(d.body_frames, StringName(), 0, "body_frames", live_frame_cache(), anim_body);
				for (int slot = 0; slot < LaserData2D::LOOK_SLOT_COUNT; ++slot) {
					LookLayer2D &layer = look_layers[slot];
					layer.look = d.looks[slot];
					if (layer.look.is_valid()) {
						bake_laser_animation(layer.look->frames, layer.look->animation, slot + 1, LaserData2D::look_property(slot), live_frame_cache(), layer.anim);
					} else {
						layer.anim.clear();
					}
				}
				configure_look_layers();
				lightning_layer.look = d.lightning;
				configure_lightning();
				body_layer.look = d.body_look;
				configure_body_look();
			}
			if (material_changed) {
				applied_material = d.body_material;
				set_material(d.body_material);
			}
		});
		if (!alive_after_user_code(self_id, life)) {
			return false;
		}
		if (factory != nullptr && factory_life != nullptr && *factory_life && factory->debugger_listens()) {
			each_material([this](const Ref<Material> &material, DrawnAs2D as, const Resource *named) { factory->debugger_first_draw(material, as, named); });
		}
	}
	if (force || applied_z_index != d.z_index) {
		applied_z_index = d.z_index;
		set_z_index(d.z_index);
	}
	if (force || applied_body_mode != (int)d.body_mode) {
		applied_body_mode = (int)d.body_mode;
		set_texture_repeat(d.body_mode == LaserData2D::BODY_TILE ? TEXTURE_REPEAT_ENABLED : TEXTURE_REPEAT_PARENT_NODE);
	}
	return true;
}

// ---- Look layers ----------------------------------------------------------------

void LaserVolley2D::configure_look_layers() {
	RenderingServer *rs = RenderingServer::get_singleton();
	bool any = false;
	for (const LookLayer2D &layer : look_layers) {
		any = any || layer.look.is_valid();
	}
	if (any && !look_layers[0].item.is_valid()) {
		// All five at once, in slot order: equal z draws charge, muzzle, tip,
		// pierce, wall impact (each over the body, which is the node's own).
		for (LookLayer2D &layer : look_layers) {
			layer.item = rs->canvas_item_create();
			rs->canvas_item_set_parent(layer.item, get_canvas_item());
		}
	}
	if (!look_layers[0].item.is_valid()) {
		return;
	}
	const TextureSettings2D settings = look_texture_settings();
	for (LookLayer2D &layer : look_layers) {
		const LaserSpriteLook2D *look = layer.look.ptr();
		layer.z_index = look != nullptr ? look->z_index : 0;
		layer.z_as_relative = look != nullptr ? look->z_as_relative : true;
		layer.material = look != nullptr ? look->material : Ref<Material>();
		rs->canvas_item_set_z_index(layer.item, layer.z_index);
		rs->canvas_item_set_z_as_relative_to_parent(layer.item, layer.z_as_relative);
		configure_canvas_item(layer.item, layer.material);
		settings.give_to(layer.item);
	}
}

// The node's own filter when it names one (a plain Node parent breaks the
// inheritance anyway: the project default otherwise).
TextureSettings2D LaserVolley2D::look_texture_settings() const {
	const TextureFilter filter = get_texture_filter();
	TextureSettings2D out;
	if (filter != TEXTURE_FILTER_PARENT_NODE) {
		out.filter = (RenderingServer::CanvasItemTextureFilter)filter;
	}
	return out;
}

// Long arcs repeat their texture, thin ones show it many times smaller.
TextureSettings2D LaserVolley2D::lightning_texture_settings() {
	return { RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, RenderingServer::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED };
}

void LaserVolley2D::configure_canvas_item(const RID &item, const Ref<Material> &material) const {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_set_material(item, material.is_valid() ? material->get_rid() : RID());
	rs->canvas_item_set_light_mask(item, get_light_mask());
	rs->canvas_item_set_visibility_layer(item, get_visibility_layer());
}

void LaserVolley2D::configure_lightning() {
	LightningLayer2D &layer = lightning_layer;
	if (layer.look.is_null()) {
		layer.texture.unref();
		layer.material.unref();
		if (layer.item.is_valid()) {
			configure_canvas_item(layer.item, Ref<Material>());
		}
		return;
	}
	layer.texture = layer.look->texture_in_use();
	FrameTextureCache2D *cache = live_frame_cache();
	if (cache != nullptr && layer.texture.is_valid()) {
		// An AtlasTexture draws its region here too, never its whole sheet.
		FrameImageReader2D reader;
		const Ref<Texture2D> drawable = cache->drawable(layer.texture, reader);
		if (drawable.is_valid()) {
			layer.texture = drawable;
		}
	}
	layer.material = layer.look->material_in_use();
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!layer.item.is_valid()) {
		layer.item = rs->canvas_item_create();
		rs->canvas_item_set_parent(layer.item, get_canvas_item());
		rs->canvas_item_set_draw_index(layer.item, -1); // the looks are at 0
		lightning_texture_settings().give_to(layer.item);
	}
	configure_canvas_item(layer.item, layer.material);
	if (layer.seed == 0) {
		// Two statements: in one, every compiler rolls in an order of its own.
		const uint64_t high = CosmeticRng2D::next_u32();
		layer.seed = (high << 32) | CosmeticRng2D::next_u32() | 1u;
	}
}

// Where in the picture a laser's beams start.
static double picture_place(uint32_t roll) {
	return (double)(roll % 4096u) * 0.173;
}

void LaserVolley2D::configure_body_look() {
	BodyLookLayer2D &layer = body_layer;
	layer.material = layer.look.is_valid() ? Ref<Material>(layer.look->material_in_use()) : Ref<Material>();
	if (layer.look.is_valid() && !layer.item.is_valid()) {
		RenderingServer *rs = RenderingServer::get_singleton();
		layer.item = rs->canvas_item_create();
		rs->canvas_item_set_parent(layer.item, get_canvas_item());
		rs->canvas_item_set_draw_index(layer.item, -2); // the lightning is at -1
		layer.place = picture_place(CosmeticRng2D::next_u32());
	}
	if (layer.look.is_valid() && owner_spawner_id != 0) {
		// Beams of one spawner that take over from each other show one picture
		// that goes on.
		layer.place = picture_place((uint32_t)((owner_spawner_id * 0x9E3779B97F4A7C15ull) >> 40));
	}
	if (layer.item.is_valid()) {
		configure_canvas_item(layer.item, layer.material);
	}
}

void LaserVolley2D::clear_look_layers() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (body_layer.item.is_valid()) {
		rs->canvas_item_clear(body_layer.item);
	}
	if (lightning_layer.item.is_valid()) {
		rs->canvas_item_clear(lightning_layer.item);
	}
	if (!look_layers[0].item.is_valid()) {
		return;
	}
	for (const LookLayer2D &layer : look_layers) {
		rs->canvas_item_clear(layer.item);
	}
}

void LaserVolley2D::free_look_layers() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (lightning_layer.item.is_valid()) {
		rs->free_rid(lightning_layer.item);
	}
	if (lightning_layer.flares.is_valid()) {
		rs->free_rid(lightning_layer.flares);
	}
	lightning_layer = LightningLayer2D();
	if (body_layer.item.is_valid()) {
		rs->free_rid(body_layer.item);
	}
	body_layer = BodyLookLayer2D();
	for (LookLayer2D &layer : look_layers) {
		if (layer.item.is_valid()) {
			rs->free_rid(layer.item);
			layer.item = RID();
		}
		layer.look.unref();
		layer.material.unref();
	}
}

// ---- Life -----------------------------------------------------------------------------------

void LaserVolley2D::note_user_code() const {
	if (factory != nullptr && (factory_life == nullptr || *factory_life)) {
		factory->note_user_code();
	}
}

void LaserVolley2D::begin_life(BulletFactory2D *p_factory, const Ref<LaserData2D> &p_data, const Transform2D *slots, int count, uint64_t owner_id, uint64_t p_anchor_id, const Transform2D &anchor_frame, const Vector2 &anchor_offset, bool p_anchor_frame_pending, const Vector2 &p_inherited_velocity, const LaserTuning2D &p_tuning) {
	inherited_velocity = p_inherited_velocity;
	forget_own_settings();
	tuning = p_tuning;
	factory = p_factory;
	factory_life = p_factory != nullptr ? p_factory->life_token() : std::shared_ptr<bool>();
	data = p_data;
	owner_spawner_id = owner_id;
	pattern_target_warned = false;
	charge_announced = false;
	ended_early = false;
	tip_hits_wanted = false;
	tips_measured_at = UINT64_MAX;
	++life_id;
	active = true;
	pooled = false;
	phase = PHASE_CHARGING;
	phase_time = 0.0;
	clock = 0.0;
	grow_started = 0.0;
	active_override = -1.0;
	announce_phase = false;
	anchor_id = p_anchor_id;
	const LaserData2D *d = p_data.ptr();
	follow_data_seen = d != nullptr && d->follow_spawner;
	following = p_anchor_id != 0 && follow_data_seen;
	// An anchor outside the tree has no frame yet: the slots stay global
	// poses until it enters (sync_anchor_frame takes them onto its frame then).
	anchor_frame_pending = following && p_anchor_frame_pending;
	// A life begun mid-sweep (a handler firing) ticks from the next step.
	sweep_tick_stamp = p_factory != nullptr ? p_factory->get_sweep_counter() : 0;
	first_tick_lead = 0.0; // a timed spawner shot sets its own right after
	const bool relative = following && !anchor_frame_pending;
	const Transform2D frame_inv = relative ? anchor_frame.affine_inverse() : Transform2D();
	anchor_offset_now = relative ? anchor_offset : Vector2();
	anchor_holding = false;
	beams.resize((size_t)count);
	for (int i = 0; i < count; ++i) {
		Beam &b = beams[i];
		b = Beam();
		const Transform2D &pose = slots[i];
		b.slot = relative ? frame_inv * Transform2D(pose.columns[0], pose.columns[1], pose.columns[2] - anchor_offset_now) : pose;
		b.muzzle = pose.columns[2];
		b.aim = (real_t)pose.columns[0].angle();
		b.angle = b.aim;
		b.head = b.muzzle;
		b.heading = b.aim;
		b.prev_muzzle = b.muzzle;
		b.prev_angle = b.angle;
	}
	if (d != nullptr) {
		// A fresh or pooled laser holds no look of its own yet (release_life
		// dropped them), so nothing user-owned drops here.
		apply_looks(*d, true);
		// Readable from the first signal on; set_custom_data replaces it.
		if (d->custom_data.is_valid()) {
			custom_data = d->custom_data;
		}
		if (Resource *upgraded = Object::cast_to<Resource>(ObjectDB::get_instance(ObjectID(tuning.custom_data_id)))) {
			custom_data = Ref<Resource>(upgraded);
		}
	}
	anchor_frame_now = relative ? anchor_frame : Transform2D();
	// The first frame (before the first tick) already shows where it aims.
	for (Beam &b : beams) {
		update_beam_geometry(b, 0.0);
		b.impact_since.assign(b.impacts.size(), 0.0);
		b.impact_since_ids = b.impact_ids;
		b.prev_points = b.points;
		b.prev_length = b.length_now;
		b.prev_impacts = b.impacts;
	}
	prev_width = get_current_width();
	last_tick_delta = 0.0;
	geometry_ticked = false;
	// set_visible runs this node's visibility_changed handlers (user code):
	// a handler may free the factory or queue_free this laser. The emit
	// guard refuses a release-build free of this node; the life check stops
	// touching either after the handler (core/emit_guard2d.hpp).
	const uint64_t show_self_id = get_instance_id();
	const uint32_t show_life = life_id;
	note_user_code(); // visibility_changed handlers are user code inside the sweep (graze lists re-validate)
	set_y_sorted(p_factory->is_y_sorting);
	life_number = ++p_factory->lives_begun;
	p_factory->living_lasers.enter(*this);
	guarded_user_call2d(this, emit_guard, [&]() { set_visible(true); });
	if (!alive_after_user_code(show_self_id, show_life)) {
		return;
	}
	request_redraw();
}

void LaserVolley2D::release_life() {
	active = false;
	pooled = true;
	phase = PHASE_FINISHED;
	phase_time = 0.0; // the finishing tick's carry: a stale handle reads neutral
	beams.clear();
	// Everything below drops external Refs and script-owned values whose
	// PREDELETE is user code that may free this laser (or its factory). Under
	// the emit guard a free of this laser is refused (finished with
	// queue_free); the caller (laser_finished_now) re-checks afterwards.
	const uint64_t release_self_id = get_instance_id();
	guarded_user_call2d(this, emit_guard, [&]() {
		data.unref();
		owner_spawner_id = 0;
		inherited_velocity = Vector2();
		forget_own_settings();
		strikes = false;
		track_detector.reset();
		track_interval = 0.0;
		track_time_left = 0.0;
		anchor_id = 0;
		following = false;
		anchor_frame_pending = false;
		applied_material.unref();
		anim_body.clear();
		for (LookLayer2D &layer : look_layers) {
			layer.anim.clear();
			layer.look.unref();
		}
		configure_look_layers(); // the pooled laser keeps no look's material alive
		lightning_layer.look.unref();
		lightning_layer.seed = 0;
		configure_lightning();
		body_layer.look.unref();
		configure_body_look();
		clear_look_layers();
		++graze_generation;
		graze_zones.clear();
		graze_detector.reset();
		graze_target_group = StringName();
		graze_state.clear();
		sound_effects.clear();
		sound_listeners.reset();
		clash_config.reset(); // the clash rules (a script resource's drop runs under the guard)
		sound_listener_group = StringName();
		set_material(Ref<Material>());
		custom_data = Variant();
		// What a script added to the node: the next owner gets a neutral laser.
		strip_user_decorations2d(this);
		restore_node_baseline2d(this); // a script _get runs here
		free_user_children2d(this); // tree signals of the removed children: user code (checked below)
	});
	if (user_code_freed2d(this, release_self_id)) {
		return; // a dropped Ref's PREDELETE freed/queued this laser
	}
	// Hiding runs visibility_changed handlers (user code): guard a free of
	// this laser and never touch it after a handler queued/freed it. The
	// factory may be gone too; release_life below uses no factory member.
	const uint64_t hide_self_id = get_instance_id();
	note_user_code(); // visibility_changed handlers are user code inside the sweep (graze lists re-validate)
	guarded_user_call2d(this, emit_guard, [&]() {
		set_visible(false);
		drop_signal_listeners2d(this, get_class_static(), CachedStringNames2D::get().laser_signals); // they belong to this life
	});
	if (user_code_freed2d(this, hide_self_id)) {
		return;
	}
	request_redraw();
}

void LaserVolley2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	if (y_sorted && (p_what == NOTIFICATION_VISIBILITY_CHANGED || p_what == NOTIFICATION_EXIT_TREE)) {
		y_sort_hide_item2d(this, true); // Godot shows it again
		request_redraw();
	}
	if (p_what == NOTIFICATION_PREDELETE) {
		if (destroying) {
			cancel_free(); // a free from user code the destructor ran (a dropped member Ref)
			return;
		}
		if (emit_guard.depth > 0 && predelete_state == PREDELETE_NONE) {
			// Freed from a handler of its own visibility signal (a release
			// build's free): refuse now, finish with queue_free() when the
			// guarded call returns (the engine's emit still runs on it).
			cancel_free();
			emit_guard.refused_free = true;
			queue_free(); // queued at once like any free inside user code (the emit's own queue_free repeats harmlessly)
			return;
		}
		if (user_code_depth2d() > 0 && predelete_state == PREDELETE_NONE && !internal_deletion) {
			// The runtime model (core/user_code_scope2d.hpp): inside user code the
			// plugin called, a free() of any plugin object acts like queue_free():
			// the memory release is refused now and queued (the end of the frame,
			// outside any user code: never refused again), while the teardown
			// below runs now, as a deletion here always did (untracked at once).
			cancel_free();
			refused_nested_free = true;
		}
		if (predelete_state == PREDELETE_RUNNING) {
			// A free from user code inside this teardown: a second deletion
			// would free this memory under the running one.
			cancel_free();
			refused_nested_free = true;
			return;
		}
		if (predelete_state == PREDELETE_DONE) {
			return; // the deferred deletion below
		}
		predelete_state = PREDELETE_RUNNING;
		free_look_layers();
		if (query_shape.is_valid()) {
			PhysicsServer2D::get_singleton()->free_rid(query_shape);
			query_shape = RID();
		}
		if (chain_shape.is_valid()) {
			PhysicsServer2D::get_singleton()->free_rid(chain_shape);
			chain_shape = RID();
		}
		// Untracked by its factory (when it still lives): a free from user
		// code never leaves a dangling pointer in the factory's lists.
		if (factory != nullptr && factory_life != nullptr && *factory_life) {
			factory->laser_forget(this);
		}
		factory = nullptr;
		predelete_state = PREDELETE_DONE;
		if (refused_nested_free) {
			queue_free();
		}
	}
}

void LaserVolley2D::set_time_scale(double value) {
	if (reject_stale_handle("set_time_scale")) {
		return;
	}
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("set_time_scale: time_scale must be finite and >= 0 (0 freezes this laser), keeping the old value.");
		return;
	}
	own_time_scale = value;
}

void LaserVolley2D::set_width_scale(double value) {
	if (reject_stale_handle("set_width_scale")) {
		return;
	}
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("set_width_scale: width_scale must be finite and >= 0, keeping the old value.");
		return;
	}
	own_width_scale = value;
	if (phase != PHASE_CHARGING) {
		prev_width = get_current_width(); // at once, not gliding there from the old one
	}
	request_redraw();
}

void LaserVolley2D::set_damage_scale(double value) {
	if (reject_stale_handle("set_damage_scale")) {
		return;
	}
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("set_damage_scale: damage_scale must be finite and >= 0, keeping the old value.");
		return;
	}
	own_damage_scale = value;
}

double LaserVolley2D::get_damage_factor() const {
	return damage_scale_product(own_damage_scale, tuning.damage_scale);
}

void LaserVolley2D::set_lightning_color(const Color &value) {
	if (reject_stale_handle("set_lightning_color")) {
		return;
	}
	if (!color_is_finite2d(value)) {
		UtilityFunctions::push_error("set_lightning_color: lightning_color must be finite, keeping the old value.");
		return;
	}
	own_lightning_color = value;
	request_redraw();
}

void LaserVolley2D::forget_own_settings() {
	own_time_scale = 1.0;
	own_width_scale = 1.0;
	own_damage_scale = 1.0;
	own_lightning_color = Color(0.0f, 0.0f, 0.0f, 0.0f);
	tuning = LaserTuning2D();
}

void LaserVolley2D::set_modifiers(const Array &modifiers) {
	if (reject_stale_handle("set_modifiers")) {
		return;
	}
	for (int64_t i = 0; i < modifiers.size(); ++i) {
		if (modifiers[i].get_type() != Variant::NIL && live_object2d<LaserModifiers2D>(modifiers[i]) == nullptr) {
			UtilityFunctions::push_error("set_modifiers: every entry must be a LaserModifiers2D or null, keeping the old ones.");
			return;
		}
	}
	tuning = LaserModifierSum2D::of(modifiers).laser;
	if (phase != PHASE_CHARGING) {
		prev_width = get_current_width(); // at once, not gliding there from the old one
	}
	request_redraw();
	// Last: dropping the old custom data may run user code.
	if (Resource *upgraded = Object::cast_to<Resource>(ObjectDB::get_instance(ObjectID(tuning.custom_data_id)))) {
		set_custom_data(Ref<Resource>(upgraded));
	}
}

double LaserVolley2D::get_full_width() const {
	return data.is_valid() ? Math::min(tuning.width(**data) * own_width_scale, (double)std::numeric_limits<float>::max()) : 0.0;
}

void LaserVolley2D::graze_arm(const Array &zones, const std::shared_ptr<GrazeDetector2D> &detector) {
	++graze_generation;
	// Dropping old zone Refs runs script PREDELETE code that may free this
	// laser: the guard refuses it (queued) so the arming stays on live memory.
	guarded_user_call2d(this, emit_guard, [&]() { graze_zones.clear(); });
	// Null entries are skipped but keep their index (zone_index filters and
	// the signals' zone lookups match the bullet volleys): every slot up to
	// the last zone, nulls included.
	int slots = 0;
	for (int i = 0; i < zones.size() && i < 4; ++i) {
		const Ref<GrazeZone2D> zone = zones[i];
		if (zone.is_valid()) {
			slots = i + 1;
		}
	}
	for (int i = 0; i < slots; ++i) {
		graze_zones.push_back(Ref<GrazeZone2D>(zones[i]));
	}
	graze_detector = graze_zones.empty() ? nullptr : detector;
	graze_target_group = StringName();
	graze_state.assign(beams.size() * graze_zones.size(), GrazeState());
}

bool LaserVolley2D::graze_set_zones(const Array &zones, const Variant &target_group) {
	if (reject_stale_handle("graze_set_zones")) {
		return false;
	}
	StringName group;
	std::shared_ptr<GrazeDetector2D> detector;
	if (!read_targets_argument2d(target_group, "graze_set_zones", "target_group", group, detector)) {
		return false;
	}
	if (detector == nullptr && group.is_empty()) {
		UtilityFunctions::push_error("graze_set_zones: target_group is empty (name the group whose nodes graze this laser), nothing changed.");
		return false;
	}
	if (zones.size() > 4) {
		UtilityFunctions::push_error("graze_set_zones: at most 4 zones (got " + String::num_int64(zones.size()) + "), nothing changed.");
		return false;
	}
	int valid = 0;
	for (int i = 0; i < zones.size(); ++i) {
		const Ref<GrazeZone2D> zone = zones[i];
		valid += zone.is_valid() ? 1 : 0;
	}
	if (valid == 0) {
		UtilityFunctions::push_error("graze_set_zones: zones holds no GrazeZone2D, nothing changed.");
		return false;
	}
	graze_arm(zones, detector);
	graze_target_group = detector == nullptr ? group : StringName();
	return true;
}

void LaserVolley2D::graze_clear() {
	if (reject_stale_handle("graze_clear")) {
		return;
	}
	guarded_user_call2d(this, emit_guard, [&]() {
		++graze_generation;
		graze_zones.clear();
		graze_detector.reset();
		graze_target_group = StringName();
		graze_state.clear();
	});
}

Array LaserVolley2D::get_graze_zones() const {
	Array out;
	for (const Ref<GrazeZone2D> &zone : graze_zones) {
		out.push_back(zone.is_valid() ? Variant(zone) : Variant()); // a plain null for an empty slot, like the bullet volley
	}
	return out;
}

bool LaserVolley2D::sound_set_effects(const Array &effects, const Variant &listener_group) {
	if (reject_stale_handle("sound_set_effects")) {
		return false;
	}
	// The whole array first: one bad entry changes nothing.
	for (int i = 0; i < effects.size(); ++i) {
		const Variant entry = effects[i];
		if (entry.get_type() != Variant::NIL && live_object2d<LaserSoundData2D>(entry) == nullptr) {
			UtilityFunctions::push_error("sound_set_effects: every entry must be a LaserSoundData2D or null, nothing changed.");
			return false;
		}
	}
	StringName group;
	std::shared_ptr<GrazeDetector2D> detector;
	if (!read_targets_argument2d(listener_group, "sound_set_effects", "listener_group", group, detector)) {
		return false;
	}
	sound_arm(effects, detector, 0.0f);
	sound_listener_group = group;
	return true;
}

void LaserVolley2D::sound_arm(const Array &entries, const std::shared_ptr<GrazeDetector2D> &listeners, float volume_db) {
	// A dropped entry's PREDELETE may free this laser: guard it, like the
	// volley's sound_release.
	guarded_user_call2d(this, emit_guard, [&]() { sound_effects.clear(); });
	// Nulls keep their slot (sound_get_effects reads them back in place,
	// like the bullet volley); the sweep skips them.
	bool any = false;
	for (int i = 0; i < entries.size(); ++i) {
		LaserSoundData2D *entry = live_object2d<LaserSoundData2D>(entries[i]);
		sound_effects.push_back(entry != nullptr ? Ref<LaserSoundData2D>(entry) : Ref<LaserSoundData2D>());
		any = any || entry != nullptr;
	}
	sound_listeners = any ? listeners : nullptr;
	sound_listener_group = StringName();
	sound_volume_db = volume_db;
}

// ---- Helpers ------------------------------------------------------------------------------

bool LaserVolley2D::reject_stale_handle(const char *fn) const {
	if (pooled || (!active && life_id != 0)) {
		UtilityFunctions::push_error(String(fn) + ": this laser finished (it waits in the pool), so this handle is stale. Fire a new laser instead.");
		return true;
	}
	if (!active) {
		UtilityFunctions::push_error(String(fn) + ": this laser was never fired (BulletFactory2D.spawn_laser or a LaserSpawner2D fires lasers), nothing changed.");
		return true;
	}
	return false;
}

bool LaserVolley2D::alive_after_user_code(uint64_t self_id, uint32_t life) const {
	if (ObjectDB::get_instance(ObjectID(self_id)) != (const Object *)this) {
		return false;
	}
	if (factory_life == nullptr || !*factory_life) {
		return false;
	}
	return active && life_id == life && !is_queued_for_deletion();
}

Object *LaserVolley2D::resolve_emitter() const {
	if (owner_spawner_id != 0) {
		Object *owner = ObjectDB::get_instance(ObjectID(owner_spawner_id));
		// A spawner freed under Keep Firing leaves a silent orphan (Hand To
		// Factory zeroes the owner, so the laser routes to the factory).
		return owner;
	}
	return factory != nullptr && factory_life != nullptr && *factory_life ? (Object *)factory : nullptr;
}

Object *LaserVolley2D::route_emitter(Object *emitter, const StringName &signal) const {
	Object *live_factory = factory != nullptr && factory_life != nullptr && *factory_life ? (Object *)factory : nullptr;
	return route_owned_signal2d(emitter, live_factory, signal);
}

LaserVolley2D::AnchorState LaserVolley2D::read_anchor(Transform2D &r_frame, Vector2 &r_offset) const {
	r_offset = Vector2();
	if (anchor_id == 0) {
		return ANCHOR_LOST;
	}
	Object *obj = ObjectDB::get_instance(ObjectID(anchor_id));
	const Node2D *node = Object::cast_to<Node2D>(obj);
	if (node == nullptr || node->is_queued_for_deletion()) {
		return ANCHOR_LOST;
	}
	if (!node->is_inside_tree()) {
		return ANCHOR_HOLD; // a reparent across frames: ride it again once it is back
	}
	if (const PatternSpawner2D *sp = Object::cast_to<PatternSpawner2D>(obj)) {
		r_frame = sp->get_shot_frame();
		r_offset = sp->resolve_spawn_offset_global();
	} else {
		r_frame = node->get_global_transform();
	}
	if (!transform_is_sane2d(r_frame) || !BulletVolley2D::is_transform_invertible_safe(r_frame) || !r_offset.is_finite()) {
		return ANCHOR_HOLD; // a degenerate pose for now (zero scale): keep the last one
	}
	return ANCHOR_FOLLOW;
}

void LaserVolley2D::sync_anchor_frame() {
	const LaserData2D *d = data.ptr();
	if (d != nullptr && d->follow_spawner != follow_data_seen) {
		// A follow_spawner edit reaches a firing laser: off, the beams stay
		// where they are (the anchor is kept); on, they ride it again from
		// where they are, without a jump. A script's set_anchor in between
		// still rides: only an edit of the data switches.
		follow_data_seen = d->follow_spawner;
		const uint64_t id = anchor_id;
		rebind_anchor(0);
		anchor_id = id;
		if (follow_data_seen && id != 0) {
			rebind_anchor(id);
		}
	}
	if (!following) {
		return;
	}
	Transform2D frame;
	Vector2 offset;
	switch (read_anchor(frame, offset)) {
		case ANCHOR_FOLLOW:
			if (anchor_frame_pending) {
				// First frame of an anchor that was outside the tree: the
				// beams ride it from where they are now (no jump).
				anchor_frame_pending = false;
				anchor_holding = false;
				const Transform2D inv = frame.affine_inverse();
				for (Beam &b : beams) {
					b.slot = inv * Transform2D(b.slot.columns[0], b.slot.columns[1], b.slot.columns[2] - offset);
				}
			} else if (anchor_holding) {
				// Back from a hold: the jump to the anchor's new pose is never
				// drawn as travel.
				anchor_holding = false;
				for (Beam &b : beams) {
					b.snap_history = true;
				}
			}
			anchor_frame_now = frame;
			anchor_offset_now = offset;
			return;
		case ANCHOR_HOLD:
			anchor_holding = true; // the beams keep the last frame
			return;
		case ANCHOR_LOST:
			break;
	}
	// Lost: every beam stays where it is now, fired from there.
	for (Beam &b : beams) {
		b.slot = Transform2D(b.aim, b.muzzle);
	}
	following = false;
	anchor_holding = false;
	anchor_frame_pending = false;
	anchor_offset_now = Vector2();
}

bool LaserVolley2D::target_position(const Beam &b, Vector2 &r_pos) const {
	if (!b.has_target) {
		return false;
	}
	if (b.target_is_point) {
		r_pos = b.target_point;
		return true;
	}
	const Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(b.target_id)));
	if (node == nullptr || !node->is_inside_tree() || node->is_queued_for_deletion()) {
		return false;
	}
	r_pos = node->get_global_position();
	return r_pos.is_finite();
}

double LaserVolley2D::phase_length(LaserPhase p) const {
	const LaserData2D *d = data.ptr();
	if (d == nullptr) {
		return 0.0;
	}
	switch (p) {
		case PHASE_CHARGING:
			return tuning.charge_sec(*d);
		case PHASE_GROWING:
			return d->grow_sec;
		case PHASE_ACTIVE:
			return active_override >= 0.0 ? active_override : tuning.active_sec(*d);
		case PHASE_FADING:
			return d->fade_sec;
		default:
			return 0.0;
	}
}

bool LaserVolley2D::hitting_phase() const {
	const LaserData2D *d = data.ptr();
	return phase == PHASE_ACTIVE || (phase == PHASE_GROWING && d != nullptr && d->hit_while_growing);
}

// ---- Script API -------------------------------------------------------------------------

bool LaserVolley2D::clash_join(const Ref<BulletClash2D> &clash) {
	if (reject_stale_handle("clash_join")) {
		return false;
	}
	std::shared_ptr<ClashConfig2D> config;
	if (clash.is_valid()) {
		config = std::shared_ptr<ClashConfig2D>(new ClashConfig2D());
		config->clash = clash;
	}
	// The old config (and its resource) drops under the guard: a script
	// PREDELETE that frees this laser is refused and finished with queue_free.
	guarded_user_call2d(this, emit_guard, [&]() { clash_config = config; });
	return true;
}

void LaserVolley2D::clash_leave() {
	if (reject_stale_handle("clash_leave")) {
		return;
	}
	guarded_user_call2d(this, emit_guard, [&]() { clash_config.reset(); });
}

Ref<BulletClash2D> LaserVolley2D::get_clash() const {
	return clash_rules() != nullptr ? clash_config->clash : Ref<BulletClash2D>();
}

bool LaserVolley2D::can_clash() const {
	return clash_rules() != nullptr && active && !pooled && phase != PHASE_FINISHED && hitting_phase();
}

void LaserVolley2D::clash_meet(ClashSolver2D &solver) {
	const real_t half = get_current_width() * (real_t)0.5;
	if (!Math::is_finite(half) || half < (real_t)0.0) {
		return;
	}
	ClashBeam2D beam;
	beam.laser = this;
	beam.laser_id = get_instance_id();
	beam.owner_id = owner_spawner_id;
	beam.life = (uint32_t)get_life_id();
	beam.clash_layer = clash_rules()->clash_layer;
	beam.half = half;
	for (int64_t k = 0; k < clash_rules()->gives_statuses.size(); ++k) {
		const Ref<BulletStatus2D> s = clash_rules()->gives_statuses[k];
		if (s.is_valid()) {
			beam.gives_statuses.push_back(s);
		}
	}
	for (int i = 0; i < (int)beams.size(); ++i) {
		const Beam &b = beams[(size_t)i];
		if (b.spent || b.points.size() < 2) {
			continue;
		}
		beam.beam = i;
		solver.begin_beam(beam);
		// Where it is and what it passed since the last sweep.
		b.each_line_in_time([&solver](const std::vector<Vector2> &line, double since, double until) {
			for (size_t k = 1; k < line.size(); ++k) {
				solver.meet_segment(line[k - 1], line[k], since, until);
			}
		},
				solver.get_smallest_radius() * (real_t)2.0);
		solver.end_beam();
	}
}

#define LASER_BEAM_INDEX_OR(FN, FALLBACK)                                                                                                                                           \
	if (beam_index < 0 || beam_index >= (int)beams.size()) {                                                                                                                        \
		UtilityFunctions::push_error(String("Invalid beam index in " FN ": ") + String::num_int64(beam_index) + " (beam count: " + String::num_int64((int64_t)beams.size()) + ")"); \
		return FALLBACK;                                                                                                                                                            \
	}

LaserSpawner2D *LaserVolley2D::get_owner_spawner() const {
	if (owner_spawner_id == 0 || pooled) {
		return nullptr;
	}
	LaserSpawner2D *spawner = Object::cast_to<LaserSpawner2D>(ObjectDB::get_instance(ObjectID(owner_spawner_id)));
	return spawner != nullptr && !spawner->is_queued_for_deletion() ? spawner : nullptr;
}

bool LaserVolley2D::track(const Variant &targets, double retarget_interval) {
	if (reject_stale_handle("track")) {
		return false;
	}
	if (!Math::is_finite(retarget_interval) || retarget_interval < 0.0) {
		UtilityFunctions::push_error("track: retarget_interval must be finite and >= 0 (0 picks every tick), nothing changed.");
		return false;
	}
	if (targets.get_type() == Variant::NIL) {
		track_detector.reset();
		return true;
	}
	const BulletTargets2D *handle = live_object2d<BulletTargets2D>(targets);
	if (handle == nullptr) {
		UtilityFunctions::push_error("track: targets must be a BulletTargets2D or null, nothing changed.");
		return false;
	}
	track_detector = handle->get_detector();
	track_interval = retarget_interval;
	track_time_left = 0.0; // the next tick picks
	track_fresh = true;
	return true;
}

bool LaserVolley2D::detach_from_spawner() {
	if (reject_stale_handle("detach_from_spawner")) {
		return false;
	}
	if (owner_spawner_id == 0) {
		return false;
	}
	owner_spawner_id = 0;
	return true;
}

Vector2 LaserVolley2D::get_beam_start(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_start", Vector2())
	const Beam &b = beams[beam_index];
	return b.points.empty() ? b.muzzle : b.points.front();
}

Vector2 LaserVolley2D::get_beam_end(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_end", Vector2())
	const Beam &b = beams[beam_index];
	return b.points.empty() ? b.muzzle : b.points.back();
}

PackedVector2Array LaserVolley2D::get_beam_points(int beam_index) const {
	PackedVector2Array out;
	LASER_BEAM_INDEX_OR("get_beam_points", out)
	for (const Vector2 &p : beams[beam_index].points) {
		out.push_back(p);
	}
	return out;
}

real_t LaserVolley2D::get_beam_length(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_length", 0.0)
	return beams[beam_index].length_now;
}

real_t LaserVolley2D::get_beam_angle(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_angle", 0.0)
	const Beam &b = beams[beam_index];
	const LaserData2D *d = data.ptr();
	return d != nullptr && d->type != LaserData2D::LASER_BEAM ? b.heading : b.angle;
}

bool LaserVolley2D::is_beam_blocked(int beam_index) const {
	LASER_BEAM_INDEX_OR("is_beam_blocked", false)
	return beams[beam_index].blocked;
}

bool LaserVolley2D::is_beam_tip_hitting(int beam_index) {
	LASER_BEAM_INDEX_OR("is_beam_tip_hitting", false)
	if (!active) {
		return false;
	}
	// From now on every hitting tick measures the ends. Asked before this
	// tick measured them: measure now (never inside a physics flush, where
	// the space refuses queries: the next tick measures).
	tip_hits_wanted = true;
	if (tips_measured_at != tick_count && hitting_phase() && !PhysicsFlush2D::flushing()) {
		measure_tip_contacts();
	}
	return tip_hitting(beams[beam_index]);
}

TypedArray<Dictionary> LaserVolley2D::get_beam_contacts(int beam_index) const {
	TypedArray<Dictionary> out;
	LASER_BEAM_INDEX_OR("get_beam_contacts", out)
	for (const Contact &c : beams[beam_index].contacts) {
		Object *target = ObjectDB::get_instance(ObjectID(c.id));
		if (target == nullptr) {
			continue; // a freed target is no contact
		}
		Dictionary entry;
		entry["target"] = target;
		entry["position"] = c.position;
		entry["distance"] = c.distance;
		entry["since"] = Math::max(clock - c.started, 0.0);
		out.push_back(entry);
	}
	return out;
}

Variant LaserVolley2D::get_beam_target(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_target", Variant())
	const Beam &b = beams[beam_index];
	if (!b.has_target) {
		return Variant();
	}
	if (b.target_is_point) {
		return b.target_point;
	}
	Object *node = ObjectDB::get_instance(ObjectID(b.target_id));
	return node != nullptr ? Variant(node) : Variant();
}

bool LaserVolley2D::is_beam_spent(int beam_index) const {
	LASER_BEAM_INDEX_OR("is_beam_spent", true)
	return beams[beam_index].spent;
}

int LaserVolley2D::get_beam_pierced_total(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_pierced_total", 0)
	return beams[beam_index].pierced_total;
}

bool LaserVolley2D::touches_circle(const Vector2 &center, real_t radius) const {
	if (!center.is_finite() || !Math::is_finite(radius) || radius < 0.0) {
		UtilityFunctions::push_error("touches_circle: center must be finite and radius a finite number >= 0.");
		return false;
	}
	return touches_area(true, center, radius, Rect2());
}

bool LaserVolley2D::touches_rect(const Rect2 &rect) const {
	if (!rect.position.is_finite() || !rect.size.is_finite()) {
		UtilityFunctions::push_error("touches_rect: rect must be finite.");
		return false;
	}
	return touches_area(false, Vector2(), 0.0, rect.abs());
}

Array LaserVolley2D::sound_get_effects() const {
	Array out;
	for (const Ref<LaserSoundData2D> &entry : sound_effects) {
		out.push_back(entry.is_valid() ? Variant(entry) : Variant());
	}
	return out;
}

Vector2 LaserVolley2D::get_beam_wall_point(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_wall_point", Vector2())
	return beams[beam_index].wall_point;
}

Vector2 LaserVolley2D::get_beam_wall_normal(int beam_index) const {
	LASER_BEAM_INDEX_OR("get_beam_wall_normal", Vector2())
	return beams[beam_index].wall_normal;
}

Array LaserVolley2D::get_pierced_targets(int beam_index) const {
	Array out;
	LASER_BEAM_INDEX_OR("get_pierced_targets", out)
	for (const Contact &c : beams[beam_index].contacts) {
		Object *target = ObjectDB::get_instance(ObjectID(c.id));
		if (target != nullptr) {
			out.push_back(target);
		}
	}
	return out;
}

int LaserVolley2D::get_hit_order(int beam_index, const Variant &target) const {
	LASER_BEAM_INDEX_OR("get_hit_order", -1)
	const Object *object = live_object2d<Object>(target);
	const std::vector<Contact> &contacts = beams[beam_index].contacts;
	for (size_t k = 0; object != nullptr && k < contacts.size(); ++k) {
		if (contacts[k].id == (uint64_t)object->get_instance_id()) {
			return (int)k;
		}
	}
	return -1;
}

real_t LaserVolley2D::get_current_width() const {
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active) {
		return 0.0;
	}
	const double len = phase_length(phase);
	const double width = get_full_width();
	switch (phase) {
		case PHASE_CHARGING:
			return (real_t)d->warning_width;
		case PHASE_GROWING:
			return (real_t)(width * (len > 0.0 ? Math::clamp(phase_time / len, 0.0, 1.0) : 1.0));
		case PHASE_ACTIVE:
			return (real_t)width;
		case PHASE_FADING:
			return (real_t)(width * (len > 0.0 ? Math::clamp(1.0 - phase_time / len, 0.0, 1.0) : 0.0));
		default:
			return 0.0;
	}
}

void LaserVolley2D::set_beam_angle(int beam_index, real_t radians) {
	if (reject_stale_handle("set_beam_angle")) {
		return;
	}
	LASER_BEAM_INDEX_OR("set_beam_angle", )
	if (!is_finite_real2d(radians)) {
		UtilityFunctions::push_error("set_beam_angle: radians must be finite, keeping the old angle.");
		return;
	}
	Beam &b = beams[beam_index];
	const LaserData2D *d = data.ptr();
	const bool is_beam = d == nullptr || d->type == LaserData2D::LASER_BEAM;
	// The slot carries the PATTERN aim (where a beam points with no target):
	// turn it to `radians` in world terms, so a Track / Lock-On beam that loses
	// its target later still points where this call aimed it. For a Pattern
	// beam this is the same turn as before (its aim IS the slot's angle).
	Transform2D pose = b.slot;
	if (following) {
		pose = anchor_frame_now * b.slot; // the origin is irrelevant: only the x axis is read
	}
	const real_t pattern_turn = radians - (real_t)pose.columns[0].angle();
	b.aim = radians;
	b.heading = radians;
	// Read back at once (get_beam_angle); points and walls follow next tick.
	b.angle = is_beam ? radians + b.sweep : radians;
	b.snap_history = true;
	const Transform2D rotate(pattern_turn, Vector2());
	b.slot.columns[0] = rotate.basis_xform(b.slot.columns[0]);
	b.slot.columns[1] = rotate.basis_xform(b.slot.columns[1]);
}

void LaserVolley2D::set_beam_target(int beam_index, const Variant &target) {
	if (reject_stale_handle("set_beam_target")) {
		return;
	}
	LASER_BEAM_INDEX_OR("set_beam_target", )
	Beam &b = beams[beam_index];
	b.has_target = false;
	b.target_is_point = false;
	b.target_id = 0;
	if (target.get_type() == Variant::VECTOR2) {
		const Vector2 p = target;
		if (!p.is_finite()) {
			UtilityFunctions::push_error("set_beam_target: a Vector2 target must be finite, the beam has no target now.");
			return;
		}
		b.target_point = p;
		b.target_is_point = true;
		b.has_target = true;
	} else if (Node2D *node = live_object2d<Node2D>(target)) {
		b.target_id = node->get_instance_id();
		b.has_target = true;
	} else if (target.get_type() != Variant::NIL) {
		UtilityFunctions::push_error("set_beam_target: target must be a Node2D, a Vector2 or null, the beam has no target now.");
	}
	const LaserData2D *d = data.ptr();
	if (!geometry_ticked && active && d != nullptr && (strikes || d->aim != LaserData2D::LASER_AIM_PATTERN)) {
		// Not ticked yet: the frame before the first tick (and the first tick's
		// interpolation) must already show the aim at this target.
		update_beam_geometry(b, 0.0);
		snap_beam_history(b);
		request_redraw();
	}
	if (b.has_target && !strikes && !pattern_target_warned && d != nullptr && d->aim == LaserData2D::LASER_AIM_PATTERN) {
		pattern_target_warned = true;
		UtilityFunctions::push_warning("LaserVolley2D: laser_data aims along the pattern, so a target steers nothing (kept for a Track or Lock On aim).");
	}
}

void LaserVolley2D::set_targets(const Array &targets) {
	if (reject_stale_handle("set_targets")) {
		return;
	}
	const int n = targets.size();
	// The whole array first: one bad entry changes no beam.
	for (int k = 0; k < n; ++k) {
		const Variant entry = targets[k];
		const Variant::Type type = entry.get_type();
		const bool ok = type == Variant::NIL || (type == Variant::VECTOR2 && ((Vector2)entry).is_finite()) || live_object2d<Node2D>(entry) != nullptr;
		if (!ok) {
			UtilityFunctions::push_error("set_targets: every entry must be a Node2D, a finite Vector2 or null, nothing changed.");
			return;
		}
	}
	for (int i = 0; i < (int)beams.size(); ++i) {
		set_beam_target(i, n > 0 ? targets[i % n] : Variant());
	}
}

void LaserVolley2D::set_anchor(Node2D *anchor) {
	if (reject_stale_handle("set_anchor")) {
		return;
	}
	rebind_anchor(anchor != nullptr ? (uint64_t)anchor->get_instance_id() : 0);
}

void LaserVolley2D::rebind_anchor(uint64_t id) {
	// The beams keep their current pose; from now on they ride the anchor.
	// The slot holds the aim, never the sweep: a running sweep goes on
	// exactly as before (its arc stays centered on the pattern direction).
	Transform2D frame;
	Vector2 offset;
	for (Beam &b : beams) {
		b.slot = Transform2D(b.aim, b.muzzle);
	}
	anchor_id = id;
	following = false;
	anchor_holding = false;
	anchor_frame_pending = false;
	anchor_offset_now = Vector2();
	const AnchorState state = anchor_id != 0 ? read_anchor(frame, offset) : ANCHOR_LOST;
	if (state == ANCHOR_FOLLOW) {
		const Transform2D inv = frame.affine_inverse();
		for (Beam &b : beams) {
			b.slot = inv * Transform2D(b.slot.columns[0], b.slot.columns[1], b.slot.columns[2] - offset);
		}
		anchor_frame_now = frame;
		anchor_offset_now = offset;
		following = true;
	} else if (state == ANCHOR_HOLD) {
		// Outside the tree (or a degenerate pose) for now: ridden from where
		// the beams are once it has a frame.
		anchor_frame_now = Transform2D();
		following = true;
		anchor_frame_pending = true;
	}
}

void LaserVolley2D::set_anchor_script(const Variant &anchor) {
	if (reject_stale_handle("set_anchor")) {
		return; // a stale handle is refused first, whatever it is handed
	}
	Node2D *node = nullptr;
	if (live_argument2d<Node2D>(anchor, "set_anchor", "anchor", "Node2D", node)) {
		set_anchor(node);
	}
}

bool LaserVolley2D::rides_its_owner() const {
	const Node *owner = owner_spawner_id != 0 ? Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(owner_spawner_id))) : nullptr;
	Node *anchor = following && anchor_id != 0 ? Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(anchor_id))) : nullptr;
	return owner != nullptr && anchor != nullptr && (anchor == owner || owner->is_ancestor_of(anchor));
}

void LaserVolley2D::note_owner_jump() {
	if (!active || data.is_null() || !rides_its_owner()) {
		return;
	}
	const bool is_beam = data->type == LaserData2D::LASER_BEAM;
	for (Beam &b : beams) {
		b.snap_history = b.snap_history || is_beam || !b.launched;
	}
}

void LaserVolley2D::shift_with_owner(const Vector2 &jump, bool carry) {
	const LaserData2D *d = data.ptr();
	if (!active || d == nullptr || !jump.is_finite()) {
		return;
	}
	const bool is_beam = d->type == LaserData2D::LASER_BEAM;
	// A following beam rides its own anchor: it jumped only when that anchor
	// is the owner spawner or inside it (set_anchor may name another node).
	const bool anchor_jumped = rides_its_owner();
	bool moved = false;
	for (Beam &b : beams) {
		const bool attached = following && (is_beam || !b.launched);
		if (attached ? !anchor_jumped || anchor_frame_pending : !carry) {
			continue;
		}
		if (!following) {
			b.slot.columns[2] += jump; // a global fire pose
		}
		b.muzzle += jump;
		b.head += jump;
		b.wall_point += jump;
		for (Vector2 &p : b.points) {
			p += jump;
		}
		for (Vector2 &p : b.impacts) {
			p += jump;
		}
		for (Vector2 &p : b.trail) {
			p += jump;
		}
		for (Contact &c : b.contacts) {
			c.position += jump;
		}
		b.way.clear(); // the jump is no way
		b.pass_count = 0;
		snap_beam_history(b);
		moved = true;
	}
	if (moved) {
		request_redraw();
	}
}

void LaserVolley2D::set_custom_data(const Variant &value) {
	if (reject_stale_handle("set_custom_data")) {
		return;
	}
	// The Variant assignment drops the old value first: a script resource's
	// PREDELETE may free this laser there (refused here, then queue_free), and
	// the new value would land in freed memory.
	GuardedScope2D drop_guard(this, emit_guard);
	custom_data = value;
}

bool LaserVolley2D::touches_area(bool circle, const Vector2 &center, real_t radius, const Rect2 &rect) const {
	if (!active || phase == PHASE_FINISHED) {
		return false;
	}
	const real_t half = get_current_width() * (real_t)0.5;
	const Rect2 grown = rect.grow(half);
	for (const Beam &b : beams) {
		if (b.spent || b.points.size() < 2) {
			continue;
		}
		if (circle) {
			if (distance_to_polyline2d(center, b.points) <= radius + half) {
				return true;
			}
			continue;
		}
		for (size_t k = 1; k < b.points.size(); ++k) {
			if (segment_touches_rect2d(b.points[k - 1], b.points[k], grown)) {
				return true;
			}
		}
	}
	return false;
}

bool LaserVolley2D::touches_zone(const ZoneLook2D &look) const {
	if (!active || phase >= PHASE_FADING) {
		return false; // it ends already
	}
	const double half = (double)get_current_width() * 0.5;
	bool touches = false;
	for (const ZoneShape2D &zone : look.stops()) {
		for (const Beam &b : beams) {
			if (b.spent || touches) {
				continue;
			}
			b.each_line([&](const std::vector<Vector2> &line) {
				for (size_t k = 1; !touches && k < line.size(); ++k) {
					touches = zone.first_touch(zone.to_local(line[k - 1]), zone.to_local(line[k]), half) >= 0.0;
				}
			});
		}
	}
	return touches;
}

bool LaserVolley2D::graze_armed_alike(const Array &zones, const std::shared_ptr<GrazeDetector2D> &detector) const {
	if (graze_detector != detector || !graze_target_group.is_empty()) {
		return false;
	}
	// Slot by slot, like graze_arm stores them (nulls keep their index, up
	// to the last zone): comparing compacted entries never matched once a
	// null came first, and every live re-apply re-armed (spent rings fired again).
	size_t slots = 0;
	for (int i = 0; i < zones.size() && i < 4; ++i) {
		if (Ref<GrazeZone2D>(zones[i]).is_valid()) {
			slots = (size_t)i + 1;
		}
	}
	if (slots != graze_zones.size()) {
		return false;
	}
	for (size_t i = 0; i < slots; ++i) {
		if (graze_zones[i] != Ref<GrazeZone2D>(zones[(int)i])) {
			return false;
		}
	}
	return true;
}

bool LaserVolley2D::sound_armed_alike(const Array &entries, const std::shared_ptr<GrazeDetector2D> &listeners, float volume_db) const {
	if (sound_listeners != listeners || !sound_listener_group.is_empty() || sound_volume_db != volume_db) {
		return false;
	}
	// Slot by slot (sound_arm keeps nulls in place).
	if ((size_t)entries.size() != sound_effects.size()) {
		return false;
	}
	for (int i = 0; i < entries.size(); ++i) {
		if (sound_effects[(size_t)i].ptr() != live_object2d<LaserSoundData2D>(entries[i])) {
			return false;
		}
	}
	return true;
}

void LaserVolley2D::enter_pool_unfired(BulletFactory2D *p_factory) {
	factory = p_factory;
	factory_life = p_factory != nullptr ? p_factory->life_token() : std::shared_ptr<bool>();
	active = false;
	pooled = true;
	phase = PHASE_FINISHED;
	const uint64_t hide_self_id = get_instance_id();
	note_user_code(); // visibility_changed handlers are user code inside the sweep (graze lists re-validate)
	guarded_user_call2d(this, emit_guard, [&]() { set_visible(false); });
	if (user_code_freed2d(this, hide_self_id)) {
		return;
	}
}

Node2D *LaserVolley2D::get_anchor() const {
	return anchor_id != 0 ? Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(anchor_id))) : nullptr;
}

void LaserVolley2D::end_laser(bool fade) {
	if (reject_stale_handle("end_laser")) {
		return;
	}
	if (phase == PHASE_FINISHED) {
		return; // already over (its laser_finished handler)
	}
	// No user code here: the next tick announces the phase and ends the contacts.
	// Fading out of a fade already running cuts nothing short: the laser
	// finishes when it would have (On Finish, not On Ended Early).
	if (fade && phase != PHASE_FADING) {
		ended_early = true;
		set_phase(PHASE_FADING);
		announce_phase = true;
	} else if (!fade) {
		ended_early = true;
		set_phase(PHASE_FINISHED);
		announce_phase = true;
	}
}

double LaserVolley2D::get_active_time_left() const {
	if (!active) {
		return 0.0;
	}
	const double len = phase_length(PHASE_ACTIVE);
	if (phase < PHASE_ACTIVE) {
		return len;
	}
	if (phase == PHASE_ACTIVE) {
		return len > 0.0 ? Math::max(0.0, len - phase_time) : 0.0;
	}
	return 0.0;
}

void LaserVolley2D::set_active_time_left(double seconds) {
	if (reject_stale_handle("set_active_time_left")) {
		return;
	}
	if (!Math::is_finite(seconds) || seconds < 0.0) {
		UtilityFunctions::push_error("set_active_time_left: seconds must be finite and >= 0 (0 = until ended), keeping the old value.");
		return;
	}
	if (phase == PHASE_ACTIVE) {
		active_override = seconds > 0.0 ? phase_time + seconds : 0.0;
	} else {
		active_override = seconds;
	}
}

String LaserVolley2D::debug_check_invariants() const {
	if (pooled) {
		if (active || !beams.empty() || data.is_valid() || owner_spawner_id != 0 || anchor_id != 0 || !graze_zones.empty() || graze_detector != nullptr || !sound_effects.empty() || custom_data.get_type() != Variant::NIL) {
			return "pooled laser still holds its life";
		}
		return String();
	}
	if (!active) {
		return String();
	}
	if (data.is_null()) {
		return "active laser without data";
	}
	if (graze_state.size() != beams.size() * graze_zones.size()) {
		return "graze states do not cover the beams";
	}
	for (const Beam &b : beams) {
		if (b.points.empty() || !b.muzzle.is_finite() || !Math::is_finite(b.angle) || !Math::is_finite(b.length_now)) {
			return "a beam has no finite geometry";
		}
		for (const Vector2 &p : b.points) {
			if (!p.is_finite()) {
				return "a beam point is not finite";
			}
		}
	}
	return String();
}

#undef LASER_BEAM_INDEX_OR

void LaserVolley2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_beam_count"), &LaserVolley2D::get_beam_count);
	ClassDB::bind_method(D_METHOD("get_phase"), &LaserVolley2D::get_phase);
	ClassDB::bind_method(D_METHOD("get_phase_time"), &LaserVolley2D::get_phase_time);
	ClassDB::bind_method(D_METHOD("get_laser_data"), &LaserVolley2D::get_laser_data);
	ClassDB::bind_method(D_METHOD("get_life_id"), &LaserVolley2D::get_life_id);
	ClassDB::bind_method(D_METHOD("is_laser_active"), &LaserVolley2D::is_laser_active);
	ClassDB::bind_method(D_METHOD("is_pooled"), &LaserVolley2D::is_pooled);
	ClassDB::bind_method(D_METHOD("get_owner_spawner"), &LaserVolley2D::get_owner_spawner);
	ClassDB::bind_method(D_METHOD("detach_from_spawner"), &LaserVolley2D::detach_from_spawner);
	ClassDB::bind_method(D_METHOD("track", "targets", "retarget_interval"), &LaserVolley2D::track, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("is_tracking"), &LaserVolley2D::is_tracking);
	ClassDB::bind_method(D_METHOD("get_beam_start", "beam_index"), &LaserVolley2D::get_beam_start);
	ClassDB::bind_method(D_METHOD("get_beam_end", "beam_index"), &LaserVolley2D::get_beam_end);
	ClassDB::bind_method(D_METHOD("get_beam_points", "beam_index"), &LaserVolley2D::get_beam_points);
	ClassDB::bind_method(D_METHOD("get_beam_length", "beam_index"), &LaserVolley2D::get_beam_length);
	ClassDB::bind_method(D_METHOD("get_beam_angle", "beam_index"), &LaserVolley2D::get_beam_angle);
	ClassDB::bind_method(D_METHOD("is_beam_blocked", "beam_index"), &LaserVolley2D::is_beam_blocked);
	ClassDB::bind_method(D_METHOD("is_beam_tip_hitting", "beam_index"), &LaserVolley2D::is_beam_tip_hitting);
	ClassDB::bind_method(D_METHOD("is_hitting"), &LaserVolley2D::is_hitting);
	ClassDB::bind_method(D_METHOD("get_beam_contacts", "beam_index"), &LaserVolley2D::get_beam_contacts);
	ClassDB::bind_method(D_METHOD("get_beam_target", "beam_index"), &LaserVolley2D::get_beam_target);
	ClassDB::bind_method(D_METHOD("is_beam_spent", "beam_index"), &LaserVolley2D::is_beam_spent);
	ClassDB::bind_method(D_METHOD("get_beam_pierced_total", "beam_index"), &LaserVolley2D::get_beam_pierced_total);
	ClassDB::bind_method(D_METHOD("touches_circle", "center", "radius"), &LaserVolley2D::touches_circle);
	ClassDB::bind_method(D_METHOD("touches_rect", "rect"), &LaserVolley2D::touches_rect);
	ClassDB::bind_method(D_METHOD("sound_get_effects"), &LaserVolley2D::sound_get_effects);
	ClassDB::bind_method(D_METHOD("sound_get_listener_group"), &LaserVolley2D::sound_get_listener_group);
	ClassDB::bind_method(D_METHOD("get_beam_wall_point", "beam_index"), &LaserVolley2D::get_beam_wall_point);
	ClassDB::bind_method(D_METHOD("get_beam_wall_normal", "beam_index"), &LaserVolley2D::get_beam_wall_normal);
	ClassDB::bind_method(D_METHOD("get_pierced_targets", "beam_index"), &LaserVolley2D::get_pierced_targets);
	ClassDB::bind_method(D_METHOD("get_hit_order", "beam_index", "target"), &LaserVolley2D::get_hit_order);
	ClassDB::bind_method(D_METHOD("get_current_width"), &LaserVolley2D::get_current_width);
	ClassDB::bind_method(D_METHOD("clash_join", "clash"), &LaserVolley2D::clash_join);
	ClassDB::bind_method(D_METHOD("clash_leave"), &LaserVolley2D::clash_leave);
	ClassDB::bind_method(D_METHOD("get_clash"), &LaserVolley2D::get_clash);
	ClassDB::bind_method(D_METHOD("is_clashing"), &LaserVolley2D::is_clashing);
	ClassDB::bind_method(D_METHOD("set_beam_angle", "beam_index", "radians"), &LaserVolley2D::set_beam_angle);
	ClassDB::bind_method(D_METHOD("set_targets", "targets"), &LaserVolley2D::set_targets);
	ClassDB::bind_method(D_METHOD("set_beam_target", "beam_index", "target"), &LaserVolley2D::set_beam_target);
	ClassDB::bind_method(D_METHOD("set_anchor", "anchor"), &LaserVolley2D::set_anchor_script);
	ClassDB::bind_method(D_METHOD("get_anchor"), &LaserVolley2D::get_anchor);
	ClassDB::bind_method(D_METHOD("get_custom_data"), &LaserVolley2D::get_custom_data);
	ClassDB::bind_method(D_METHOD("set_custom_data", "value"), &LaserVolley2D::set_custom_data);
	ClassDB::bind_method(D_METHOD("end_laser", "fade"), &LaserVolley2D::end_laser, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_active_time_left"), &LaserVolley2D::get_active_time_left);
	ClassDB::bind_method(D_METHOD("set_active_time_left", "seconds"), &LaserVolley2D::set_active_time_left);
	ClassDB::bind_method(D_METHOD("debug_get_draw_state", "fraction"), &LaserVolley2D::debug_get_draw_state, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("debug_get_body_mesh", "fraction"), &LaserVolley2D::debug_get_body_mesh, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("debug_get_look_draws", "fraction"), &LaserVolley2D::debug_get_look_draws, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("debug_get_look_layers"), &LaserVolley2D::debug_get_look_layers);
	ClassDB::bind_method(D_METHOD("debug_get_lightning", "fraction"), &LaserVolley2D::debug_get_lightning, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("debug_get_body_look", "fraction"), &LaserVolley2D::debug_get_body_look, DEFVAL(-1.0));
	ClassDB::bind_method(D_METHOD("get_inherited_velocity"), &LaserVolley2D::get_inherited_velocity);
	ClassDB::bind_method(D_METHOD("get_time_scale"), &LaserVolley2D::get_time_scale);
	ClassDB::bind_method(D_METHOD("set_time_scale", "time_scale"), &LaserVolley2D::set_time_scale);
	ClassDB::bind_method(D_METHOD("set_modifiers", "modifiers"), &LaserVolley2D::set_modifiers);
	ClassDB::bind_method(D_METHOD("get_width_scale"), &LaserVolley2D::get_width_scale);
	ClassDB::bind_method(D_METHOD("set_width_scale", "width_scale"), &LaserVolley2D::set_width_scale);
	ClassDB::bind_method(D_METHOD("get_damage_scale"), &LaserVolley2D::get_damage_scale);
	ClassDB::bind_method(D_METHOD("set_damage_scale", "damage_scale"), &LaserVolley2D::set_damage_scale);
	ClassDB::bind_method(D_METHOD("get_lightning_color"), &LaserVolley2D::get_lightning_color);
	ClassDB::bind_method(D_METHOD("set_lightning_color", "lightning_color"), &LaserVolley2D::set_lightning_color);
	ClassDB::bind_method(D_METHOD("debug_check_invariants"), &LaserVolley2D::debug_check_invariants);
	ClassDB::bind_method(D_METHOD("graze_set_zones", "zones", "target_group"), &LaserVolley2D::graze_set_zones);
	ClassDB::bind_method(D_METHOD("graze_clear"), &LaserVolley2D::graze_clear);
	ClassDB::bind_method(D_METHOD("get_graze_zones"), &LaserVolley2D::get_graze_zones);
	ClassDB::bind_method(D_METHOD("is_graze_armed"), &LaserVolley2D::is_graze_armed);
	ClassDB::bind_method(D_METHOD("is_sound_armed"), &LaserVolley2D::is_sound_armed);
	ClassDB::bind_method(D_METHOD("sound_set_effects", "effects", "listener_group"), &LaserVolley2D::sound_set_effects, DEFVAL(Variant()));

	// For scripts only: a laser is made by its factory, never saved or edited.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "laser_data", PROPERTY_HINT_RESOURCE_TYPE, "LaserData2D", PROPERTY_USAGE_NONE), "", "get_laser_data");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "anchor", PROPERTY_HINT_NODE_TYPE, "Node2D", PROPERTY_USAGE_NONE), "set_anchor", "get_anchor");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_scale", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_time_scale", "get_time_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width_scale", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_width_scale", "get_width_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damage_scale", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_damage_scale", "get_damage_scale");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "lightning_color", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_lightning_color", "get_lightning_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "active_time_left", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_active_time_left", "get_active_time_left");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "custom_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "set_custom_data", "get_custom_data");

	BIND_ENUM_CONSTANT(PHASE_CHARGING);
	BIND_ENUM_CONSTANT(PHASE_GROWING);
	BIND_ENUM_CONSTANT(PHASE_ACTIVE);
	BIND_ENUM_CONSTANT(PHASE_FADING);
	BIND_ENUM_CONSTANT(PHASE_FINISHED);
}

} // namespace BlastBullets2D
