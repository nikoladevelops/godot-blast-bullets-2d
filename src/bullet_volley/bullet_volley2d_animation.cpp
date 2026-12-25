// Appearance: SpriteFrames animation, fade in/out and tint ramps, the frame-color
// override (whiten), instance shader parameters and per-bullet custom data.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/user_code_scope2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

// The shared name rule (sprite/sprite_anim2d.hpp) in the volley's wording.
static bool resolve_sprite_animation_impl(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_requested, StringName &out_anim, bool silent) {
	const SpriteAnimChoice2D choice = resolve_sprite_animation2d(p_sprite_frames, p_requested);
	// A problem of the SpriteFrames itself describes the data, not the spawn
	// (every spawn and pool reuse resolves again): once per SpriteFrames,
	// requested name and problem, like the bake's reports below. A null
	// SpriteFrames is the caller's and always reports.
	const bool report = !silent && (choice.pick == SpriteAnimPick2D::NULL_FRAMES || choice.pick == SpriteAnimPick2D::RESOLVED || WarnOnce2D::first(p_sprite_frames->get_instance_id(), 35u, (int64_t)String(p_requested).hash(), (int64_t)choice.pick));
	if (report) {
		switch (choice.pick) {
			case SpriteAnimPick2D::NULL_FRAMES:
				UtilityFunctions::push_error("BulletVolley2D: sprite_frames is null. Assign a SpriteFrames resource.");
				break;
			case SpriteAnimPick2D::NO_ANIMATIONS:
				UtilityFunctions::push_error("BulletVolley2D: sprite_frames has no animations.");
				break;
			case SpriteAnimPick2D::NO_FRAMES_ANYWHERE:
				UtilityFunctions::push_error("BulletVolley2D: sprite_frames has no animation with frames.");
				break;
			case SpriteAnimPick2D::FELL_BACK:
				UtilityFunctions::push_error("BulletVolley2D: missing animation '" + String(p_requested) + "', falling back to '" + String(choice.anim) + "'.");
				break;
			case SpriteAnimPick2D::RESOLVED:
				break;
		}
	}
	if (!choice.usable()) {
		return false;
	}
	out_anim = choice.anim;
	return true;
}

// Godot emits texture_changed inside set_texture: a handler may clear or free
// anything, or start another animation. Callers write their own state first.
// `frame` is a copy: the handler may replace the baked frames.
bool BulletVolley2D::show_animation_frame(Ref<Texture2D> frame) {
	if (!has_connections(CachedStringNames2D::get().texture_changed)) {
		set_texture(frame);
		return false;
	}
	note_user_code(); // inside the sweep: graze lists re-validate
	guarded_user_call2d(this, emit_guard, [&]() { set_texture(frame); });
	return true;
}

bool BulletVolley2D::advance_sprite_animation(double delta) {
	const int64_t frame_count = (int64_t)anim.frames.size();
	// One looping frame never changes; one frame without loop finishes after
	// its time, like AnimatedSprite2D.
	if (frame_count < 1 || (frame_count == 1 && anim.loop) || !is_active || anim_paused || anim_finished || anim.held) {
		return false;
	}
	if (!Math::is_finite(delta) || delta <= 0.0) {
		return false;
	}
	if (delta > 0.5) {
		delta = 0.5; // clamp hitch spikes so one tick can't fast-forward whole anims
	}
	anim_frame_time_left -= delta;
	const int shown_frame = anim_frame_index;
	int strides = 0;
	while (anim_frame_time_left <= 0.0) {
		if (++strides > 8) {
			// Anti-spiral: resync timer to current frame instead of looping forever.
			anim_frame_time_left = anim.secs[anim_frame_index] > 0.0 ? anim.secs[anim_frame_index] : 0.0;
			break;
		}
		int next = anim_frame_index + 1;
		if (next >= frame_count) {
			if (anim.loop) {
				next = 0;
			} else {
				anim_frame_index = (int)frame_count - 1;
				anim_frame_time_left = 0.0;
				if (!anim_finished) {
					anim_finished = true;
					// The volley tick emits sprite_animation_finished LIVE right
					// after this call (on `this`: the signal lives on the volley).
					anim_finished_event_pending = true;
				}
				break;
			}
		}
		anim_frame_index = next;
		anim_frame_time_left += anim.secs[anim_frame_index];
		// Guard against zero-length frames looping forever in one tick.
		if (anim.secs[anim_frame_index] <= 0.0) {
			break;
		}
	}
	// The frame this tick ends on (a hitch may step over several), last.
	return anim_frame_index != shown_frame && show_animation_frame(anim.frames[anim_frame_index]);
}

Ref<Resource> BulletVolley2D::bullet_get_custom_data(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_custom_data")) {
		return Ref<Resource>();
	}
	if (bullet_index < (int)all_bullets_custom_data.size() && all_bullets_custom_data[bullet_index].is_valid()) {
		return all_bullets_custom_data[bullet_index];
	}
	return Ref<Resource>();
}

void BulletVolley2D::set_shared_bullets_custom_data(const Ref<Resource> &new_shared_bullets_custom_data) {
	GuardedScope2D drop_guard(this, emit_guard); // the old data's script PREDELETE may free this volley
	if (reject_pooled_handle("set_shared_bullets_custom_data")) {
		return; // a stale handle carries nothing into the next life
	}
	shared_bullets_custom_data = new_shared_bullets_custom_data;
}

void BulletVolley2D::bullet_set_custom_data(int bullet_index, const Ref<Resource> &new_custom_data) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("bullet_set_custom_data")) {
		return; // a stale handle carries nothing into the next life
	}
	if (!validate_bullet_index(bullet_index, "bullet_set_custom_data")) {
		return;
	}
	if (bullet_index >= (int)all_bullets_custom_data.size()) {
		return;
	}
	all_bullets_custom_data[bullet_index] = new_custom_data;
}

TypedArray<Resource> BulletVolley2D::all_bullets_get_custom_data(int bullet_index_start, int bullet_index_end_inclusive) {
	return collect_range<TypedArray<Resource>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_custom_data", [&](int i) { return bullet_get_custom_data(i); });
}

void BulletVolley2D::all_bullets_set_custom_data(const Ref<Resource> &new_custom_data, int bullet_index_start, int bullet_index_end_inclusive) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("all_bullets_set_custom_data")) {
		return; // a stale handle carries nothing into the next life
	}
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_custom_data", [&](int i) { bullet_set_custom_data(i, new_custom_data); });
}

void BulletVolley2D::clear_applied_instance_shader_overrides() {
	// Instance uniforms a game script set on the volley itself (a hit flash
	// through set_instance_shader_parameter) go back to the material's
	// defaults too, so the next life never draws them. Read while the
	// material is still on (the list is empty once it is gone); the keys the
	// plugin applied are cleared below as before.
	if (get_material().is_valid()) {
		RenderingServer *rs = RenderingServer::get_singleton();
		const RID item = get_canvas_item();
		const TypedArray<Dictionary> declared = rs->canvas_item_get_instance_shader_parameter_list(item);
		for (int64_t k = 0; k < declared.size(); ++k) {
			const Dictionary entry = declared[k];
			const StringName name = entry.get("name", StringName());
			if (String(name).is_empty() || std::find(applied_instance_shader_keys.begin(), applied_instance_shader_keys.end(), String(name)) != applied_instance_shader_keys.end()) {
				continue;
			}
			const Variant value = rs->canvas_item_get_instance_shader_parameter(item, name);
			if (value.get_type() != Variant::NIL && value != rs->canvas_item_get_instance_shader_parameter_default_value(item, name)) {
				set_instance_shader_parameter(name, Variant());
			}
		}
	}
	for (const String &key : applied_instance_shader_keys) {
		if (!key.is_empty()) {
			set_instance_shader_parameter(key, Variant());
		}
	}
	applied_instance_shader_keys.clear();
}

double BulletVolley2D::get_fade_in_sec() const {
	return fade_in_sec;
}

void BulletVolley2D::set_fade_in_sec(double value) {
	if (reject_pooled_handle("set_fade_in_sec")) {
		return;
	}
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletVolley2D: fade_in_sec must be finite and >= 0, keeping the old value.");
		return;
	}
	fade_in_sec = value;
}

double BulletVolley2D::get_fade_out_sec() const {
	return fade_out_sec;
}

void BulletVolley2D::set_fade_out_sec(double value) {
	if (reject_pooled_handle("set_fade_out_sec")) {
		return;
	}
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletVolley2D: fade_out_sec must be finite and >= 0, keeping the old value.");
		return;
	}
	fade_out_sec = value;
}

Ref<Gradient> BulletVolley2D::get_modulate_ramp() const {
	return fade_modulate_ramp;
}

void BulletVolley2D::set_modulate_ramp(const Ref<Gradient> &value) {
	if (reject_pooled_handle("set_modulate_ramp")) {
		return;
	}
	fade_modulate_ramp = value;
}

Color BulletVolley2D::get_fade_base_modulate() const {
	return fade_base_modulate;
}

void BulletVolley2D::set_fade_base_modulate(const Color &value) {
	if (reject_pooled_handle("set_fade_base_modulate")) {
		return;
	}
	if (!color_is_finite2d(value)) {
		UtilityFunctions::push_error("BulletVolley2D: fade_base_modulate must be finite, keeping the old value.");
		return;
	}
	fade_base_modulate = value;
	// No fade/ramp configured: the tick early-returns and would never apply
	// the new base, so write it now (this setter is the documented path).
	if (fade_in_sec <= 0.0 && fade_out_sec <= 0.0 && fade_modulate_ramp.is_null()) {
		set_self_modulate(value);
		fade_applied = value;
		return;
	}
	// Re-arm the change detector so the next tick writes even if the value
	// happens to equal the stale applied snapshot.
	fade_applied = Color(-1, -1, -1, -1);
}

bool BulletVolley2D::get_override_frame_color() const {
	return anim_override_frame_color;
}

void BulletVolley2D::set_override_frame_color(bool value) {
	if (reject_pooled_handle("set_override_frame_color")) {
		return;
	}
	if (anim_override_frame_color == value) {
		return;
	}
	anim_override_frame_color = value;
	// Live toggle re-bakes the frames from the stored source in place: the
	// animation keeps its frame, remaining time, paused and finished state.
	// No source yet means nothing to rebuild: the next spawn/enable applies
	// it through the snapshot.
	if (!anim_source.is_null()) {
		rebuild_sprite_animation(anim_source, anim_name, true);
	}
}

void BulletVolley2D::snapshot_appearance_from_data(const BulletVolleyData2D &data) {
	fade_base_modulate = data.self_modulate;
	fade_in_sec = data.fade_in_sec;
	fade_out_sec = data.fade_out_sec;
	fade_modulate_ramp = data.modulate_ramp;
	anim_override_frame_color = data.override_frame_color;
	if (fade_in_sec > 0.0) {
		// No full-alpha flash before the first tick: start transparent now,
		// the tick below ramps up from here.
		Color start = fade_base_modulate;
		start.a = 0.0;
		set_self_modulate(start);
		fade_applied = start;
	} else {
		fade_applied = fade_base_modulate;
	}
}

void BulletVolley2D::tick_volley_fade() {
	if (fade_in_sec <= 0.0 && fade_out_sec <= 0.0 && fade_modulate_ramp.is_null()) {
		// Nothing tints any more: a fade or ramp switched off on a flying
		// volley gives back the base color once (its last tint stayed for the
		// rest of the life). A script's own self_modulate writes still stick.
		if (fade_applied != fade_base_modulate) {
			set_self_modulate(fade_base_modulate);
			fade_applied = fade_base_modulate;
		}
		return;
	}
	if (!Math::is_finite(curves_elapsed_time)) {
		return;
	}
	const double age = curves_elapsed_time;
	double alpha = 1.0;
	if (fade_in_sec > 0.0 && age < fade_in_sec) {
		alpha = age / fade_in_sec;
	}
	Color target = fade_base_modulate;
	// Fade-out and the ramp need a lifetime fraction: infinite volleys
	// never expire, so only fade-in applies there (documented).
	if (!is_life_time_infinite && max_life_time > 0.0 && Math::is_finite(current_life_time)) {
		if (fade_out_sec > 0.0 && current_life_time < fade_out_sec) {
			const double out_alpha = current_life_time / fade_out_sec;
			if (out_alpha < alpha) {
				alpha = out_alpha;
			}
		}
		if (fade_modulate_ramp.is_valid()) {
			const double pos = Math::clamp(age / max_life_time, 0.0, 1.0);
			const Color sampled = fade_modulate_ramp->sample((float)pos);
			// A NaN/Inf ramp point must never reach the volley's modulate
			// (the renderer keeps it for the whole life): the base color stands.
			if (color_is_finite2d(sampled)) {
				target = fade_base_modulate * sampled;
			}
		}
	}
	if (alpha < 0.0) {
		alpha = 0.0;
	} else if (alpha > 1.0) {
		alpha = 1.0;
	}
	target.a *= (float)alpha;
	if (target == fade_applied) {
		return;
	}
	set_self_modulate(target);
	fade_applied = target;
}

bool BulletVolley2D::resolve_sprite_animation(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_requested, StringName &out_anim) {
	return resolve_sprite_animation_impl(p_sprite_frames, p_requested, out_anim, false);
}

bool BulletVolley2D::resolve_sprite_animation_quiet(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_requested, StringName &out_anim) {
	return resolve_sprite_animation_impl(p_sprite_frames, p_requested, out_anim, true);
}

bool BulletVolley2D::rebuild_sprite_animation(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_animation, bool keep_position) {
	StringName name;
	if (!resolve_sprite_animation(p_sprite_frames, p_animation, name)) {
		return false; // error already reported, previous animation untouched
	}
	// Exact-color bullets (override_frame_color) get whitened copies (alpha
	// kept) so the volley tint reads exactly: factory-cached, since a
	// whiten reads pixels back from the GPU. Unreadable frames keep the
	// original art with one warning per SpriteFrames, never a blank.
	SpriteAnimBakeOptions2D options;
	options.whiten = anim_override_frame_color;
	options.cache = frame_cache();
	SpriteAnimBakeReport2D report;
	SpriteAnim2D baked;
	const bool baked_ok = bake_sprite_animation2d(p_sprite_frames, name, options, baked, report);
	// Every report describes the data, not the spawn (a bake runs at every
	// spawn and pool reuse): once per SpriteFrames, animation and frame.
	String anim_text = "BulletVolley2D: animation '" + String(name) + "'";
	const uint64_t frames_id = p_sprite_frames->get_instance_id();
	const int64_t name_key = (int64_t)String(name).hash();
	if (report.bad_speed && WarnOnce2D::first(frames_id, 30u, name_key, 0)) {
		UtilityFunctions::push_error(anim_text + " has invalid speed, using 1 fps.");
	}
	for (int frame : report.bad_duration_frames) {
		if (WarnOnce2D::first(frames_id, 31u, name_key, frame)) {
			UtilityFunctions::push_error(anim_text + " frame " + String::num_int64(frame) + " has non-finite duration, using 0.");
		}
	}
	if (report.null_frame >= 0 && WarnOnce2D::first(frames_id, 32u, name_key, report.null_frame)) {
		UtilityFunctions::push_error(anim_text + " frame " + String::num_int64(report.null_frame) + " has null texture.");
	}
	if (report.whiten_unreadable && WarnOnce2D::first(frames_id, 33u, name_key, 0)) {
		UtilityFunctions::push_warning("BulletVolley2D: override_frame_color could not read a frame of '" + String(name) + "', keeping the original art for unreadable frames.");
	}
	if (report.atlas_unreadable_frame >= 0) {
		// The data, not the spawn: once per SpriteFrames and frame.
		WarnOnce2D::warn(p_sprite_frames->get_instance_id(), 27u, report.atlas_unreadable_frame, 0, anim_text + " frame " + String::num_int64(report.atlas_unreadable_frame) + " is an AtlasTexture whose region cannot be read, drawing its whole atlas.");
	}
	if (!baked_ok) {
		return false; // previous animation untouched
	}
	// The same frames again (an edited SpriteFrames restarts instead).
	keep_position = keep_position && baked.size() == anim.size() && anim_frame_index >= 0 && anim_frame_index < baked.size();
	// Replacing anim_source drops the old Ref: the last one destroys a script
	// SpriteFrames whose NOTIFICATION_PREDELETE is user code that may free
	// this volley (proven under ASan). Nothing below may read `this` while
	// the check fails; the rebuild reports "not playing".
	const uint64_t self_id = get_instance_id();
	anim_source = p_sprite_frames;
	if (user_code_freed2d(this, self_id)) {
		return false;
	}
	anim_name = name;
	anim = std::move(baked);
	if (keep_position) {
		show_animation_frame(anim.frames[anim_frame_index]);
		return true;
	}
	anim_paused = false;
	anim_finished = false;
	anim_frame_index = 0;
	anim_frame_time_left = anim.secs[0];
	show_animation_frame(anim.frames[0]);
	return true;
}

bool BulletVolley2D::play_sprite_animation(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_animation) {
	// A pooled handle keeps nothing a script hands it (the frames would stay
	// alive in the pool until the next life).
	if (reject_pooled_handle("play_sprite_animation")) {
		return false;
	}
	if (p_sprite_frames.is_null()) {
		UtilityFunctions::push_error("BulletVolley2D play_sprite_animation: sprite_frames is null.");
		return false;
	}
	// Empty follows the same auto-resolve rules as spawn ("default" if present,
	// else the first animation with frames) instead of erroring.
	return rebuild_sprite_animation(p_sprite_frames, p_animation);
}

bool BulletVolley2D::play_sprite_animation_name(const StringName &p_animation) {
	if (anim_source.is_null()) {
		UtilityFunctions::push_error("BulletVolley2D play_sprite_animation_name: no SpriteFrames cached yet, call play_sprite_animation first.");
		return false;
	}
	// Empty follows the same auto-resolve rules as spawn.
	return rebuild_sprite_animation(anim_source, p_animation);
}

bool BulletVolley2D::restart_sprite_animation() {
	if (anim.empty()) {
		UtilityFunctions::push_error("BulletVolley2D restart_sprite_animation: no baked animation to restart.");
		return false;
	}
	anim_frame_index = 0;
	anim_frame_time_left = anim.secs[0];
	anim_paused = false;
	anim_finished = false;
	show_animation_frame(anim.frames[0]);
	return true;
}

bool BulletVolley2D::set_sprite_frame(int frame) {
	if (anim.empty()) {
		UtilityFunctions::push_error("BulletVolley2D set_sprite_frame: no baked animation to seek.");
		return false;
	}
	if (frame < 0 || frame >= anim.size()) {
		UtilityFunctions::push_error("BulletVolley2D set_sprite_frame: frame " + String::num_int64(frame) + " is outside 0.." + String::num_int64((int64_t)anim.size() - 1) + ", keeping frame " + String::num_int64(anim_frame_index) + ".");
		return false;
	}
	anim_frame_index = frame;
	anim_frame_time_left = anim.secs[frame];
	anim_finished = false;
	show_animation_frame(anim.frames[frame]);
	return true;
}

Vector2 BulletVolley2D::resolve_quad_size(const Ref<SpriteFrames> &p_sprite_frames, const StringName &p_animation, Vector2 override_size) {
	if (override_size.is_finite() && override_size.x > 0.0f && override_size.y > 0.0f) {
		return override_size;
	}
	// An axis of 0 is derived from the first frame on its own (the setter
	// accepts it and the docs describe it); only a broken value warns.
	const bool usable = override_size.is_finite() && override_size.x >= 0.0f && override_size.y >= 0.0f;
	if (!usable) {
		WarnOnce2D::warn(0, 3u, WarnOnce2D::key_of(override_size.x * 1024.0f), WarnOnce2D::key_of(override_size.y * 1024.0f), "BulletVolley2D: texture_size override is non-finite or non-positive, deriving size from the first frame.");
	}
	// Silent fallback: rebuild_sprite_animation owns all error reporting (spawn calls
	// both, so resolving loudly here would print every failure twice).
	StringName anim;
	if (!resolve_sprite_animation_quiet(p_sprite_frames, p_animation, anim)) {
		return Vector2(32, 32);
	}
	// The first frame's size as drawn (an AtlasTexture's region plus margin).
	const Vector2 drawn = frame_draw_size2d(p_sprite_frames->get_frame_texture(anim, 0), Vector2(32, 32));
	if (usable) {
		return Vector2(override_size.x > 0.0f ? override_size.x : drawn.x, override_size.y > 0.0f ? override_size.y : drawn.y);
	}
	return drawn;
}

} // namespace BlastBullets2D
