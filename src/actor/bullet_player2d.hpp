#pragma once
#include "actor/bullet_character2d.hpp"
#include "core/property_table2d.hpp"
#include "targets/target_settings2d.hpp"
namespace BlastBullets2D {
class BulletPlayer2D : public BulletCharacter2D {
	GDCLASS(BulletPlayer2D, BulletCharacter2D)
	friend struct WaveLife2D;
	struct PlayerSettings : TargetSettings2D {
		double speed = 300, focus_speed = 125, acceleration = 0, screen_margin = 16, respawn_sec = 1;
		int move_mode = 0, aim = 1, fire_mode = 0, lives = 3, respawn_place = 1;
		bool stays_on_screen = true, use_default_keys = true, blink = true, clears_bullets_on_respawn = false;
		StringName action_left = "ui_left";
		StringName action_right = "ui_right";
		StringName action_up = "ui_up";
		StringName action_down = "ui_down";
		StringName action_focus = "ui_focus_next";
		StringName action_fire = "ui_accept";
	};
#define TARGET_SETTINGS PlayerSettings
#include "targets/target_members2d.inc"
#undef TARGET_SETTINGS
	static constexpr bool warn_missing_target = false;
	double rest_angle = 0;
	double angle_now() const;
	bool local_angle_to(const Vector2 &at, double &angle) const;
	void forget_velocity() {}
	Vector2 start, velocity, last_position;
	bool started = false, pressed = false, toggled = false, firing = false, waiting = false;
	int lost = 0;
	double wait = 0, blink_time = 0;
	void read_controls(double delta);
	Vector2 clamp_to_screen(Vector2 pos) const;

protected:
	static void _bind_methods();
	void _notification(int what);
	void _validate_property(PropertyInfo &property) const;
	void on_setting_changed(bool gates) override;
	bool run_character(double delta, double slowed) override;
	void on_died() override;
	// With a life left it only hides, whatever its last death does.
	int death_mode() const override { return waiting && hurtbox.on_death == DEATH_FREE_BODY ? (int)DEATH_HIDE_BODY : hurtbox.on_death; }
	void on_revived() override;

public:
	BulletPlayer2D();
	enum MoveMode : int { MOVE_EIGHT_WAY,
		MOVE_MOUSE_FOLLOW,
		MOVE_NONE };
	enum Aim : int { AIM_MOVEMENT,
		AIM_MOUSE,
		AIM_FIXED,
		AIM_NEAREST_TARGET };
	enum FireMode : int { FIRE_HELD,
		FIRE_ALWAYS,
		FIRE_TOGGLE };
	enum RespawnPlace : int { RESPAWN_WHERE_IT_DIED,
		RESPAWN_START };

#include "targets/target_enums2d.inc"
#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "actor/player_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#include "targets/target_accessors2d.inc"
	StringName get_action_left() const { return settings.action_left; }
	void set_action_left(const StringName &v) {
		if (assign_if_changed2d(settings.action_left, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_action_right() const { return settings.action_right; }
	void set_action_right(const StringName &v) {
		if (assign_if_changed2d(settings.action_right, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_action_up() const { return settings.action_up; }
	void set_action_up(const StringName &v) {
		if (assign_if_changed2d(settings.action_up, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_action_down() const { return settings.action_down; }
	void set_action_down(const StringName &v) {
		if (assign_if_changed2d(settings.action_down, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_action_focus() const { return settings.action_focus; }
	void set_action_focus(const StringName &v) {
		if (assign_if_changed2d(settings.action_focus, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_action_fire() const { return settings.action_fire; }
	void set_action_fire(const StringName &v) {
		if (assign_if_changed2d(settings.action_fire, v)) {
			on_setting_changed(false);
		}
	}

	Node2D *get_target() const;
	PackedStringArray _get_configuration_warnings() const override;
	bool holds_gun(uint64_t) const override { return dead || is_queued_for_deletion() || !can_process() || (settings.fire_mode != FIRE_ALWAYS && !firing); }
	Variant gun_target() const override;
};
} //namespace BlastBullets2D
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::MoveMode);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::Aim);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::FireMode);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::RespawnPlace);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::TargetSource);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletPlayer2D::Pick);
