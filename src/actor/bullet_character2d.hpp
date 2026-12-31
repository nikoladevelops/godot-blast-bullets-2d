#pragma once
#include "combat/bullet_hurtbox2d.hpp"
#include "sprite/sprite_anim2d.hpp"

namespace BlastBullets2D {
class BulletCharacter2D : public BulletHurtbox2D {
	GDCLASS(BulletCharacter2D, BulletHurtbox2D)
	friend struct WaveLife2D;
	// _ready can connect a different callable on every instance.
	struct WaveWire {
		uint64_t source;
		StringName signal;
		Callable listener;
	};
	std::vector<WaveWire> initial_wires;
	uint32_t gun_layers = 2;
	struct Look {
		Vector2 sprite_scale = Vector2(1, 1), sprite_offset;
		bool sprite_turns = true;
		double sprite_rotation_degrees = 0;
		Color color = Color(1, 0.45f, 0.2f);
		Ref<SpriteFrames> sprite_frames;
		StringName animation;
	} look;
	// Stable until the next bake. A state switch only selects already baked clips.
	std::vector<SpriteAnim2D> clips;
	std::vector<SharedFrame2D> holds; // the cut pictures in them, shared with other characters
	const SpriteAnim2D *playing = nullptr, *rest = nullptr, *previous = nullptr;
	int old_frame = 0;
	double blend = 0, remaining = 0, rate = 1;

	bool one_shot = false;
	const SpriteAnim2D *clip(const StringName &name) const;
	void draw_frame(const SpriteAnim2D &anim, int i, float alpha, const RID &overlay);

	SpriteAnim2D art;
	double elapsed = 0;
	int frame = 0;
	void bake();

protected:
	bool blink_hidden = false;
	void play_state(const StringName &name = {}, const StringName &intro = {}, double fade = 0, double speed = 1);
	bool play_once(const StringName &name);
	bool playing_once() const { return one_shot; }
	static void _bind_methods();
	void _notification(int what);
	DrawnAs2D body_drawn_as() const override;
	void _validate_property(PropertyInfo &property) const;
	void on_setting_changed(bool gates) override;
	bool run_character(double delta, double slowed) override;

public:
	// How far its body or its picture reaches up from its middle.
	double get_reach() const;
	bool has_clip(const StringName &name) const { return name.is_empty() || clip(name); }
	virtual bool holds_gun(uint64_t state_id) const = 0;
	virtual Variant gun_target() const = 0;
	bool draws_itself() const override { return true; }
	Vector2 drawn_size() const override;
#define PROPERTY_FIELD(name) look.name
#define PROPERTY_TABLE "actor/character_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	int64_t get_guns_hit_layers() const { return gun_layers; }
	void set_guns_hit_layers(int64_t value);
	Vector2 get_sprite_scale() const { return look.sprite_scale; }
	void set_sprite_scale(const Vector2 &v);
	Vector2 get_sprite_offset() const { return look.sprite_offset; }
	void set_sprite_offset(const Vector2 &v);
	double get_body_radius() const { return get_hit_radius(); }
	void set_body_radius(double value);
	Ref<SpriteFrames> get_sprite_frames() const { return look.sprite_frames; }
	void set_sprite_frames(const Ref<SpriteFrames> &value);
	StringName get_animation() const { return look.animation; }
	void set_animation(const StringName &value);
	Ref<Texture2D> debug_get_frame() const { return !playing || playing->empty() ? Ref<Texture2D>() : playing->frames[frame]; }
};
} // namespace BlastBullets2D
