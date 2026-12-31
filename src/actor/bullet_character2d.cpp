#include "actor/bullet_character2d.hpp"
#include "combat/painted_pictures2d.hpp"
#include "core/property_table2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/warm_up2d.hpp"
#include <godot_cpp/classes/rendering_server.hpp>

namespace BlastBullets2D {
#define PROPERTY_CLASS BulletCharacter2D
#define PROPERTY_FIELD(name) look.name
#define PROPERTY_TABLE "actor/character_properties2d.inc"
#include "core/property_table_accessors2d.inc"
void BulletCharacter2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	ClassDB::bind_method(D_METHOD("debug_get_frame"), &BulletCharacter2D::debug_get_frame);
}

void BulletCharacter2D::_validate_property(PropertyInfo &property) const {
	if (String(property.name) == "body_path" || String(property.name) == "hit_radius") {
		property.usage &= ~(PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE);
	}
}

void BulletCharacter2D::set_guns_hit_layers(int64_t value) {
	if (value < 0 || value > UINT32_MAX) {
		reject_property2d<BulletCharacter2D>("guns_hit_layers", "must be between 0 and 4294967295");
	} else {
		gun_layers = (uint32_t)value;
	}
}

void BulletCharacter2D::set_sprite_scale(const Vector2 &v) {
	if (!v.is_finite()) {
		reject_property2d<BulletCharacter2D>("sprite_scale", "must be finite");
	} else if (assign_if_changed2d(look.sprite_scale, v)) {
		queue_redraw();
		tell_watchers();
	}
}

void BulletCharacter2D::set_sprite_offset(const Vector2 &v) {
	if (!v.is_finite()) {
		reject_property2d<BulletCharacter2D>("sprite_offset", "must be finite");
	} else if (assign_if_changed2d(look.sprite_offset, v)) {
		queue_redraw();
	}
}

void BulletCharacter2D::set_body_radius(double value) {
	if (!is_finite_real2d(value) || value < 0) {
		reject_property2d<BulletCharacter2D>("body_radius", "must be a finite number >= 0");
	} else {
		set_hit_radius(value);
	}
}

void BulletCharacter2D::on_setting_changed(bool gates) {
	// Area2D already listens for transforms to keep its physics shape in sync.
	queue_redraw();
	BulletHurtbox2D::on_setting_changed(gates);
}

DrawnAs2D BulletCharacter2D::body_drawn_as() const {
	return look.sprite_frames.is_null() ? DrawnAs2D::CIRCLE : DrawnAs2D::SPRITE;
}

void BulletCharacter2D::set_sprite_frames(const Ref<SpriteFrames> &value) {
	GuardedScope2D scope(this, emit_guard);
	if (look.sprite_frames == value) {
		return;
	}
	Ref<SpriteFrames> old = look.sprite_frames;
	look.sprite_frames = value;
	bake();
}

void BulletCharacter2D::set_animation(const StringName &value) {
	GuardedScope2D scope(this, emit_guard);
	if (assign_if_changed2d(look.animation, value)) {
		bake();
	}
}

void BulletCharacter2D::bake() {
	const Ref<SpriteFrames> frames = look.sprite_frames;
	const auto choice = resolve_sprite_animation2d(frames, look.animation);
	SpriteAnim2D next;
	std::vector<SharedFrame2D> held;
	SpriteAnimBakeOptions2D options;
	options.holds = &held;
	SpriteAnimBakeReport2D report;
	const String prefix = "BulletCharacter2D: animation '" + String(choice.anim) + "' ";
	if (choice.pick == SpriteAnimPick2D::FELL_BACK) {
		UtilityFunctions::push_error("BulletCharacter2D: missing animation '" + String(look.animation) + "', falling back to '" + String(choice.anim) + "'.");
	}
	if (choice.usable()) {
		if (!bake_sprite_animation2d(frames, choice.anim, options, next, report)) {
			UtilityFunctions::push_error(String(prefix) + "frame " + String::num_int64(report.null_frame) + " has null texture.");
		}
		if (report.bad_speed) {
			UtilityFunctions::push_error(String(prefix) + "has invalid speed, using 1 fps.");
		}
		for (int i : report.bad_duration_frames) {
			UtilityFunctions::push_error(String(prefix) + "frame " + String::num_int64(i) + " has non-finite duration, using 0.");
		}
		if (report.atlas_unreadable_frame >= 0) {
			WarnOnce2D::warn(frames->get_instance_id(), 27, report.atlas_unreadable_frame, 0, String(prefix) + "frame " + String::num_int64(report.atlas_unreadable_frame) + " is an AtlasTexture whose region cannot be read, drawing its whole atlas.");
		}
	} else if (frames.is_valid()) {
		UtilityFunctions::push_error("BulletCharacter2D: sprite_frames has no animation with frames.");
	}
	std::vector<SpriteAnim2D> baked;
	if (frames.is_valid()) {
		const auto names = frames->get_animation_names();
		for (int i = 0; i < names.size(); ++i) {
			const StringName name = names[i];
			if (name == choice.anim || !frames->get_frame_count(name)) {
				continue;
			}
			SpriteAnim2D anim;
			SpriteAnimBakeReport2D details;
			if (bake_sprite_animation2d(frames, name, options, anim, details)) {
				baked.push_back(std::move(anim));
			}
		}
	}
	std::swap(art, next);
	clips.swap(baked);
	holds.swap(held);
	play_state();
	tell_watchers();
	update_configuration_warnings();
}
const SpriteAnim2D *BulletCharacter2D::clip(const StringName &name) const {
	if (name.is_empty()) {
		return nullptr;
	}
	if (!art.empty() && name == art.name) {
		return &art;
	}
	for (const auto &item : clips) {
		if (item.name == name) {
			return &item;
		}
	}
	return nullptr;
}
void BulletCharacter2D::play_state(const StringName &name, const StringName &intro, double fade, double speed) {
	previous = fade > 0 ? playing : nullptr;
	old_frame = frame;
	blend = remaining = previous ? fade : 0;
	rest = clip(name);
	if (!rest) {
		rest = &art;
	}
	playing = clip(intro);
	one_shot = playing && playing->total > 0;
	if (!one_shot) {
		playing = rest;
	}
	rate = speed;
	elapsed = 0;
	frame = 0;
	queue_redraw();
}
bool BulletCharacter2D::play_once(const StringName &name) {
	const auto *anim = clip(name);
	if (!anim || !(anim->total > 0)) {
		return false;
	}
	playing = anim;
	one_shot = true;
	elapsed = 0;
	frame = 0;
	remaining = 0;
	queue_redraw();
	return true;
}
bool BulletCharacter2D::run_character(double delta, double slowed) {
	if (!playing || (dead && !one_shot)) {
		return true;
	}
	const double step = dead ? delta : slowed * rate;
	if (remaining > 0) {
		remaining = std::max(0.0, remaining - step);
		queue_redraw();
	}
	if (one_shot || playing->size() > 1) {
		elapsed += step;
		if (one_shot && elapsed + 1e-10 >= playing->total) {
			one_shot = false;
			if (dead) {
				frame = playing->size() - 1;
				queue_redraw();
				return true;
			}
			elapsed = std::max(0.0, elapsed - playing->total);
			playing = rest;
			queue_redraw();
		}
		const int now = playing->frame_at(elapsed);
		if (now != frame) {
			frame = now;
			queue_redraw();
		}
	}
	return true;
}
double BulletCharacter2D::get_reach() const {
	double reach = hurtbox.hit_radius;
	if (!art.empty()) {
		const Vector2 half = frame_draw_size2d(art.frames[0], Vector2(1, 1)) * look.sprite_scale * (real_t)0.5;
		reach = std::max(reach, (double)std::abs(half.y));
	}
	return reach;
}
Vector2 BulletCharacter2D::drawn_size() const {
	if (!playing || playing->empty()) {
		return Vector2(1, 1) * (real_t)(hurtbox.hit_radius * 2.0);
	}
	return (frame_draw_size2d(playing->frames[frame], Vector2(1, 1)) * look.sprite_scale).abs();
}
void BulletCharacter2D::draw_frame(const SpriteAnim2D &anim, int i, float alpha, const RID &overlay) {
	const Ref<Texture2D> texture = anim.frames[i];
	const Vector2 size = frame_draw_size2d(texture, Vector2(1, 1));
	if (!is_queued_for_deletion()) {
		const Rect2 rect(-size * 0.5f, size);
		const Color tint(1, 1, 1, alpha);
		draw_texture_rect(texture, rect, false, tint);
		// A scripted texture can remove the status while drawing.
		if (overlay.is_valid() && PaintedPictures2D::owns_overlay(get_instance_id(), overlay)) {
			texture->draw_rect(overlay, rect, false, tint);
		}
	}
}
void BulletCharacter2D::_notification(int what) {
	if (what == NOTIFICATION_TRANSFORM_CHANGED && !look.sprite_turns) {
		queue_redraw();
	}
	if (what != NOTIFICATION_DRAW) {
		return;
	}
	const RID overlay = PaintedPictures2D::begin_character_draw(get_instance_id(), !blink_hidden && ((playing && !playing->empty()) || hurtbox.hit_radius > 0));
	if (blink_hidden) {
		return;
	}
	if (!playing || playing->empty()) {
		if (hurtbox.hit_radius > 0) {
			draw_circle(Vector2(), hurtbox.hit_radius, look.color);
			if (overlay.is_valid()) {
				RenderingServer::get_singleton()->canvas_item_add_circle(overlay, Vector2(), hurtbox.hit_radius, look.color);
			}
		}
		return;
	}
	GuardedScope2D scope(this, emit_guard);
	Vector2 scale = look.sprite_scale;
	const real_t angle = look.sprite_turns ? 0 : get_global_rotation();
	if (!look.sprite_turns && Math::cos(angle) < 0) {
		scale.x = -scale.x;
	}
	const Transform2D transform((real_t)Math::deg_to_rad(look.sprite_rotation_degrees) - angle, scale, 0, look.sprite_offset.rotated(-angle));
	draw_set_transform_matrix(transform);
	if (overlay.is_valid()) {
		RenderingServer::get_singleton()->canvas_item_add_set_transform(overlay, transform);
	}
	const float mix = remaining > 0 ? (float)(remaining / blend) : 0;
	if (mix > 0 && previous && !previous->empty()) {
		draw_frame(*previous, old_frame, mix, overlay);
	}
	if (!is_queued_for_deletion() && playing && !playing->empty()) {
		draw_frame(*playing, frame, 1 - mix, overlay);
	}
}
} // namespace BlastBullets2D
