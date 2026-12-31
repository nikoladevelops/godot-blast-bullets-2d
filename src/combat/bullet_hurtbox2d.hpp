#pragma once

#include "combat/bullet_explosion2d.hpp"
#include "combat/bullet_status2d.hpp"
#include "combat/status_carrier2d.hpp"
#include "core/emit_guard2d.hpp"
#include "core/native_callbacks2d.hpp"
#include "core/node_preview2d.hpp"
#include "core/variant_enum_cast2d.hpp"

#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
enum class DrawnAs2D : uint8_t;
using namespace godot;

class BulletFactory2D;
class ShapeFootprint2D;

// Something that shows a hurtbox (a health bar): told at once, in the middle
// of whatever happens to it, so it only takes note and runs no user code.
// Whoever goes first takes itself out of the other.
struct HurtboxWatcher2D {
	virtual void hurtbox_changed() = 0;
	virtual void hurtbox_left_tree() = 0;
	virtual void hurtbox_gone() = 0;

protected:
	~HurtboxWatcher2D() = default;
};

// Something that can be hurt: health, statuses, a flash when it is hit, a death.
// Bullets, lasers, explosions and other hurtboxes that touch it deal their
// damage and give their statuses without a line of script; signals say what
// happened. Put it under an enemy, a player or a crate (its parent is what
// flashes, burns and dies).
class BulletHurtbox2D : public Area2D {
	GDCLASS(BulletHurtbox2D, Area2D)
	friend struct WaveLife2D;
	friend class BulletWave2D;
	// Only a direct character sent by an opted-in wave has a return address.
	uint64_t wave_id = 0;
	bool death_finished = false;

public:
	// Serialized: never renumber.
	enum OnDeath : int {
		DEATH_NOTHING = 0,
		DEATH_FREE_BODY = 1,
		DEATH_HIDE_BODY = 2,
	};

	struct HurtboxSettings2D {
		double time_scale = 1.0;
		double max_health = 10.0;
		double damage_taken_scale = 1.0;
		double invulnerable_sec = 0.0;
		double regeneration_per_sec = 0.0;
		double regeneration_delay_sec = 2.0;
		double hit_radius = 16.0;
		NodePath body_path;
		Color flash_color = Color(1, 1, 1, 0.85f);
		double flash_sec = 0.1;

		double touch_damage = 0.0;
		double touch_interval_sec = 0.5;
		TypedArray<BulletStatus2D> touch_statuses;
		bool touched_without_damage = false;

		TypedArray<BulletStatus2D> start_statuses;
		PackedStringArray immune_to;

		int on_death = DEATH_FREE_BODY;
		Ref<BulletExplosion2D> death_explosion;

		bool health_bar_enabled = false;
		bool health_bar_when_full = false;
		Color health_bar_color = Color(0.45f, 0.9f, 0.4f);
		Color health_bar_back_color = Color(0.0f, 0.0f, 0.0f, 0.55f);
		Vector2 health_bar_size = Vector2(40.0f, 5.0f);
		Vector2 health_bar_offset = Vector2(0.0f, -32.0f);
	};

	BulletHurtbox2D();
	~BulletHurtbox2D() override;

#define PROPERTY_FIELD(name) hurtbox.name
#define PROPERTY_TABLE "combat/hurtbox_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	NodePath get_body_path() const { return hurtbox.body_path; }
	void set_body_path(const NodePath &value);
	TypedArray<BulletStatus2D> get_touch_statuses() const { return hurtbox.touch_statuses; }
	void set_touch_statuses(const TypedArray<BulletStatus2D> &value);
	TypedArray<BulletStatus2D> get_start_statuses() const { return hurtbox.start_statuses; }
	void set_start_statuses(const TypedArray<BulletStatus2D> &value);
	PackedStringArray get_immune_to() const { return hurtbox.immune_to; }
	void set_immune_to(const PackedStringArray &value);
	Ref<BulletExplosion2D> get_death_explosion() const { return hurtbox.death_explosion; }
	void set_death_explosion(const Ref<BulletExplosion2D> &value);
	Vector2 get_health_bar_size() const { return hurtbox.health_bar_size; }
	void set_health_bar_size(const Vector2 &value);
	Vector2 get_health_bar_offset() const { return hurtbox.health_bar_offset; }
	void set_health_bar_offset(const Vector2 &value);
	NODE_PREVIEW_DECLARATIONS2D()

	// ---- Health ----
	double get_health() const { return health; }
	void set_health(double value); // no signal of a hit; 0 kills
	bool is_dead() const { return dead; }
	bool is_invulnerable() const { return invulnerable_left > 0.0; }
	double get_invulnerable_left() const { return invulnerable_left; } // seconds
	// Nothing hits it for that long (statuses go on).
	void make_invulnerable(double duration_sec);
	// What it really took. `source`: whoever did it, or null.
	double take_damage(double amount, const Variant &source);
	double heal(double amount);
	void kill(const Variant &source);
	void revive(double p_health);

	// ---- Statuses ----
	bool add_status(const Ref<BulletStatus2D> &status, double duration_sec, double strength, const Variant &source);
	bool clear_status(const StringName &status_name);
	void clear_statuses();
	bool has_status(const StringName &status_name) const { return carrier.stack.find(status_name) != nullptr; }
	TypedArray<BulletStatus2D> get_statuses() const;
	double get_status_time_left(const StringName &status_name) const;
	int get_status_stacks(const StringName &status_name) const;
	// What its statuses come to: for a script that moves it.
	double get_speed_scale() const { return carrier.stack.speed_scale(); }
	double get_fire_rate_scale() const { return carrier.stack.fire_rate_scale(); }
	double get_damage_taken_now() const;

	Node *get_body() const;
	BulletFactory2D *get_bullet_factory() const; // the one of its world
	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {alive, visible, radius, draws}.
	Dictionary debug_get_preview() const;
	Dictionary debug_get_health_bar() const;
	int debug_get_painted_count() const { return carrier.worn_count(); }
	// {picture, way: "material", "shader" or "overlay", ...} of what it is seen on.
	Array debug_get_paint() const;

	// Asked before a hit counts: (amount, source) -> how much of it gets
	// through; 0 = blocked (a hit without damage: below 0). Never saved.
	Callable get_hit_filter() const { return hit_filter; }
	void set_hit_filter(const Callable &value);

	// ---- For whoever looks for one ----
	// All that are in the tree, in no order.
	static const std::vector<BulletHurtbox2D *> &all_in_tree() { return living; }
	// px from a place to its nearest shape, INFINITY for one farther than
	// `reach` or that nobody can hit there (dead, not monitorable, on none of
	// the layers, elsewhere, without a shape). No user code.
	double distance_from(const Vector2 &place, double reach, uint32_t layers, const RID &space, ShapeFootprint2D &scratch) const;

	// ---- For whatever hits it ----
	// Statuses first (a frozen target may take more), then the damage. User
	// code: it may be gone afterwards.
	void take_hit(double damage, const TypedArray<BulletStatus2D> &statuses, double strength, uint64_t source_id);
	void add_watcher(HurtboxWatcher2D *watcher) { watchers.push_back(watcher); }
	void remove_watcher(HurtboxWatcher2D *watcher);
	// A character: its own body, drawn by itself.
	virtual bool draws_itself() const { return false; }
	// What it draws itself, in its own px.
	virtual Vector2 drawn_size() const { return Vector2(); }

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &property) const;

	HurtboxSettings2D hurtbox;
	EmitGuardState2D emit_guard;
	NativeCallbacks2D callbacks;
	bool destroying = false;
	StatusCarrier2D carrier;
	double health = 10.0;
	bool dead = false;

	virtual void on_setting_changed(bool gates);
	// Everything it may show that no shot brings along (BulletFactory2D::warm_up_new).
	virtual void collect_warm_up(std::vector<Ref<Resource>> &r_all) const;
	void queue_warm_up();
	virtual DrawnAs2D body_drawn_as() const;
	bool shows_flash() const { return hurtbox.flash_sec > 0.0 && hurtbox.flash_color.a > 0.0f; }
	void warm_up_gifts();
	bool warm_up_queued = false;
	// Once per physics frame while it runs, in the time of the bullet world and
	// under its emit guard; `slowed` = after what its statuses do to it. False:
	// a handler took it out of the tree.
	virtual bool run_character(double delta, double slowed) { return true; }
	virtual void on_hurt(double amount) {}
	virtual bool delay_death() const { return false; }
	virtual int death_mode() const { return hurtbox.on_death; }
	void finish_death();
	virtual void on_died() {}
	virtual void on_revived() {}
	// After user code: whether there is anything left to go on with.
	bool goes_on() const { return is_inside_tree() && !is_queued_for_deletion(); }
	// px across and where its particles come from.
	StatusSpot2D status_spot() const;
	// Plays an explosion where it is. `mask`: whom one without a mask hits.
	void set_off(const Ref<BulletExplosion2D> &explosion, uint32_t mask, uint64_t source_id);
	void tell_watchers() const;

private:
	static std::vector<BulletHurtbox2D *> living;
	size_t place_in_living = SIZE_MAX;
	Callable hit_filter;
	bool filter_said = false; // that its answer is no number
	bool asking_filter = false;
	bool hid_body = false; // death hid the body and held its guns until revival
	double invulnerable_left = 0.0;
	double unhurt_sec = 0.0;
	double flash_left = 0.0;
	bool was_monitorable = true; // before it was out_of_play
	bool out_of_play = false;
	double max_health_seen = 10.0;
	bool ready_once = false;
	bool start_statuses_given = false;
	const std::vector<Ref<BulletStatus2D>> *ending_now = nullptr; // while the damage of this tick is dealt
	uint32_t own_shape = UINT32_MAX; // its shape owner
	Ref<CircleShape2D> circle;
	mutable uint64_t factory_id = 0;
	RID bar;
	uint64_t incarnation = 0; // a wave may send the same id again
	struct Touched {
		uint64_t id = 0;
		double wait_sec = 0.0;
		uint64_t incarnation = 0;
	};
	std::vector<Touched> touched;
	std::vector<HurtboxWatcher2D *> watchers;
	NodePreview2D preview{ Color(0.4f, 0.9f, 1.0f, 0.7f) };

	void run_frame(double delta);
	bool run_statuses(double delta);
	bool run_touch(double delta);
	bool give(const Ref<BulletStatus2D> &status, double duration_sec, double strength, uint64_t source_id);
	void announce_ended(const std::vector<Ref<BulletStatus2D>> &ended);
	// Every way to lose health ends here. `is_hit`: it flashes and makes it
	// invulnerable for a while, a status does neither.
	double hurt(double amount, uint64_t source_id, bool is_hit);
	// Asks hit_filter; false: nothing of the hit is left.
	bool gets_through(double &amount, uint64_t source_id);
	void change_health(double to);
	void join_living();
	void leave_living();
	void die(uint64_t source_id);
	void settle_monitorable_later();
	void settle_monitorable();
	void repaint();
	void refresh_shape();
	bool has_shapes_of_its_own() const;
	void draw_bar();
	void drop_bar();
	void refresh_preview();
	void leave_tree();
	void teardown();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletHurtbox2D::OnDeath);
