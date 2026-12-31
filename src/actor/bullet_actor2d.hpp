#pragma once
#include "actor/actor_state2d.hpp"
#include "actor/bullet_character2d.hpp"
#include "targets/target_settings2d.hpp"
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>

namespace BlastBullets2D {
class BulletActor2D : public BulletCharacter2D {
	GDCLASS(BulletActor2D, BulletCharacter2D)
	friend struct WaveLife2D;
	friend class BulletFactory2D;
	size_t crowd_slot = SIZE_MAX;
	Ref<PhysicsShapeQueryParameters2D> wall_query;
	Ref<CircleShape2D> wall_circle;
	Vector2 separate(const Vector2 &here, const Vector2 &to, double delta);
	struct ActorSettings : TargetSettings2D {
		StringName hurt_animation;
		StringName death_animation;
		double speed = 120;
		double separation_radius = 0;
		double separation_strength = 600;
		int facing = 0;
		int64_t seed = 0;
	};
#define TARGET_SETTINGS ActorSettings
#include "targets/target_members2d.inc"
#undef TARGET_SETTINGS
	static constexpr bool warn_missing_target = false;
	double rest_angle = 0;
	double angle_now() const;
	bool local_angle_to(const Vector2 &at, double &angle) const;
	void forget_velocity() {}
	Ref<RandomNumberGenerator> rng;
	uint64_t active = 0, life = 1, revision = 0, shots = 0, hits = 0;
	StringName label;
	double clock = 0, time = 0, limit = 0;
	Vector2 start, destination;
	bool had_target = false, has_destination = false, started = false;
	PackedVector2Array route;
	double repath_left = 0;
	uint64_t route_target = 0;
	int point = 0;
	double wait = 0, offset = 0;
	double rest = 0; // of the tick in which a state ended by its duration
	double dash_from = 0; // state time when a dash got its target: its windup counts from there
	uint64_t curve_id = 0;
	uint64_t phase_marks_hash = 14695981039346656037ULL;
	ActorState2D *state_at(int i) const;
	ActorState2D *current() const;
	ActorState2D *named(const StringName &name) const;
	bool eligible(ActorState2D &state);
	ActorState2D *choose(ActorState2D *from);
	ActorState2D *interrupt(ActorState2D *from);
	bool enter(ActorState2D *state);
	bool move_actor(const ActorState2D::Settings &cfg, double delta);
	void face(const Vector2 &motion, double delta);
	void lock_dash(double distance);
	void reset_life();

protected:
	static void _bind_methods();
	void _notification(int what);
	void _validate_property(PropertyInfo &property) const;
	void on_setting_changed(bool gates) override;
	void collect_warm_up(std::vector<Ref<Resource>> &r_all) const override; // its states' too
	bool run_character(double delta, double slowed) override;
	void on_hurt(double amount) override {
		++hits;
		play_once(settings.hurt_animation);
	}
	void on_died() override {
		reset_life();
		dying = play_once(settings.death_animation);
	}
	bool dying = false;
	bool delay_death() const override { return dying; }
	void on_revived() override;

public:
	PackedStringArray _get_configuration_warnings() const override;
	BulletActor2D();
	enum Facing : int { FACING_MOVEMENT,
		FACING_TARGET,
		FACING_NONE };
#include "targets/target_enums2d.inc"
	StringName get_hurt_animation() const { return settings.hurt_animation; }
	void set_hurt_animation(const StringName &v) {
		GuardedScope2D scope(this, emit_guard);
		const auto old = settings.hurt_animation;
		if (assign_if_changed2d(settings.hurt_animation, v)) {
			on_setting_changed(false);
		}
	}
	StringName get_death_animation() const { return settings.death_animation; }
	void set_death_animation(const StringName &v) {
		GuardedScope2D scope(this, emit_guard);
		const auto old = settings.death_animation;
		if (assign_if_changed2d(settings.death_animation, v)) {
			on_setting_changed(false);
		}
	}
#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "actor/actor_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#include "targets/target_accessors2d.inc"
	int64_t get_seed() const { return settings.seed; }
	void set_seed(int64_t value);
	Variant gun_target() const override;
	Node2D *get_target() const;
	void change_state(const StringName &name);
	StringName get_state() const;
	double get_state_time() const { return time; }
	bool holds_gun(uint64_t state_id) const override;
	void fired(uint64_t state_id) {
		if (state_id && active == state_id) {
			++shots;
		}
	}
	void note_state_marks_changed();
	void note_state_changed(); // a setting of one of its states
};
} // namespace BlastBullets2D
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletActor2D::Facing);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletActor2D::TargetSource);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletActor2D::Pick);
