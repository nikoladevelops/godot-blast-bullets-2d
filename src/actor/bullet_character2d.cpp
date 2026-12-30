#include "actor/bullet_character2d.hpp"
#include "core/property_table2d.hpp"
#include "core/warn_once2d.hpp"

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

void BulletCharacter2D::set_body_radius(double value) {
	if (!is_finite_real2d(value) || value < 0) {
		reject_property2d<BulletCharacter2D>("body_radius", "must be a finite number >= 0");
	} else {
		set_hit_radius(value);
	}
}

void BulletCharacter2D::on_setting_changed(bool gates) {
	queue_redraw();
	BulletHurtbox2D::on_setting_changed(gates);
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
	SpriteAnimBakeReport2D report;
	const String prefix = "BulletCharacter2D: animation '" + String(choice.anim) + "' ";
	if (choice.pick == SpriteAnimPick2D::FELL_BACK) {
		UtilityFunctions::push_error("BulletCharacter2D: missing animation '" + String(look.animation) + "', falling back to '" + String(choice.anim) + "'.");
	}
	if (choice.usable()) {
		if (!bake_sprite_animation2d(frames, choice.anim, {}, next, report)) {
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
	std::swap(art, next);
	elapsed = 0;
	frame = 0;
	queue_redraw();
}

bool BulletCharacter2D::run_character(double delta, double slowed) {
	if (!dead && art.size() > 1) {
		elapsed += slowed;
		const int now = art.frame_at(elapsed);
		if (now != frame) {
			frame = now;
			queue_redraw();
		}
	}
	return true;
}

void BulletCharacter2D::_notification(int what) {
	if (what != NOTIFICATION_DRAW) {
		return;
	}
	if (art.empty()) {
		if (hurtbox.hit_radius > 0) {
			draw_circle(Vector2(), hurtbox.hit_radius, look.color);
		}
	} else {
		GuardedScope2D scope(this, emit_guard);
		const Ref<Texture2D> texture = art.frames[frame];
		const Vector2 size = frame_draw_size2d(texture, Vector2(1, 1));
		if (!is_queued_for_deletion()) {
			draw_texture_rect(texture, Rect2(-size * 0.5f, size), false);
		}
	}
}
} // namespace BlastBullets2D
