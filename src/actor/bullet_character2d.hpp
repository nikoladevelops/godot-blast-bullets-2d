#pragma once
#include "combat/bullet_hurtbox2d.hpp"
#include "sprite/sprite_anim2d.hpp"

namespace BlastBullets2D {
class BulletCharacter2D : public BulletHurtbox2D {
	GDCLASS(BulletCharacter2D, BulletHurtbox2D)
	uint32_t gun_layers = 2;
	struct Look {
		Color color = Color(1, 0.45f, 0.2f);
		Ref<SpriteFrames> sprite_frames;
		StringName animation;
	} look;
	SpriteAnim2D art;
	double elapsed = 0;
	int frame = 0;
	void bake();

protected:
	static void _bind_methods();
	void _notification(int what);
	void _validate_property(PropertyInfo &property) const;
	void on_setting_changed(bool gates) override;
	bool run_character(double delta, double slowed) override;

public:
	bool draws_itself() const override { return true; }
#define PROPERTY_FIELD(name) look.name
#define PROPERTY_TABLE "actor/character_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	int64_t get_guns_hit_layers() const { return gun_layers; }
	void set_guns_hit_layers(int64_t value);
	double get_body_radius() const { return get_hit_radius(); }
	void set_body_radius(double value);
	Ref<SpriteFrames> get_sprite_frames() const { return look.sprite_frames; }
	void set_sprite_frames(const Ref<SpriteFrames> &value);
	StringName get_animation() const { return look.animation; }
	void set_animation(const StringName &value);
	Ref<Texture2D> debug_get_frame() const { return art.empty() ? Ref<Texture2D>() : art.frames[frame]; }
};
} // namespace BlastBullets2D
