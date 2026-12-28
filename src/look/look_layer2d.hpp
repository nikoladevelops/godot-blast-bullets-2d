#pragma once

#include "core/variant_enum_cast2d.hpp"

#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/shader_include.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// Bullet time after which a bullet's shader clock starts again
// (look/look_shader2d.cpp).
inline constexpr double LOOK_CLOCK_SEC2D = 32.0;

// The rows of a layer's numbers in the shader's layer[] array.
enum LookRow2D : int {
	LOOK_ROW_LIGHT = 0, // brightness, glow, random hue, pictures per second
	LOOK_ROW_SIZE = 1,
	LOOK_ROW_OWN = 2,
	LOOK_ROW_MORE = 3,
	LOOK_ROW_TURN = 4,
	LOOK_ROW_LIFE = 5, // particles: lives per clock, texture columns, texture rows; a body: upright
	LOOK_ROW_COUNT = 6,
};

// One layer as the shader takes it (look/look_program2d.hpp): what it is, how
// many quads it needs and its numbers (v[row][column]).
struct LookLayerPlan2D {
	enum Kind : int { BODY,
		TAIL,
		PARTICLES,
		SATELLITES };
	int kind = BODY;
	int picture = 0;
	int quads = 1;
	bool keep_colors = false;
	float v[LOOK_ROW_COUNT][4] = {};
	Ref<Gradient> gradient;
	Ref<Texture2D> texture;
	Ref<Mesh> mesh; // a body's own shape instead of a square
	Ref<ShaderInclude> shader; // PICTURE_OWN_SHADER's, or a tail's
	int own_code = -1; // its place in LookOwnCode2D::pictures (LookPaint2D fills it in)
};

// One layer of a BulletLook2D, drawn by the graphics card: a body
// (LookBody2D), a tail (LookTail2D), a stream of particles (LookParticles2D)
// or shapes that circle the bullet (LookSatellites2D). Layers stack freely,
// the first one lowest, and one layer may serve many looks and bursts
// (LookBurst2D). Lengths are multiples of the bullet's size. Every accepted
// change emits `changed` and reaches bullets in flight.
class LookLayer2D : public Resource {
	GDCLASS(LookLayer2D, Resource)

public:
	// What a layer draws (look/look_pictures2d.inc). Serialized: never renumber.
	enum Picture : int {
#define LOOK_PICTURE(constant, id, name, source, tile) PICTURE_##constant = id,
#include "look/look_pictures2d.inc"
#undef LOOK_PICTURE
	};
	// Which way a particle or satellite points.
	enum Facing : int {
		FACING_RANDOM = 0,
		FACING_FLIGHT = 1, // as the bullet flies
		FACING_OUTWARD = 2, // away from the bullet
		FACING_MOTION = 3, // its own way: along its orbit, its fall
		FACING_UPRIGHT = 4, // as it is in the picture
	};
	static constexpr int LAST_PICTURE = PICTURE_OWN_SHADER;

	bool get_enabled() const { return enabled; }
	void set_enabled(bool value);
	Ref<Gradient> get_gradient() const { return gradient; }
	void set_gradient(const Ref<Gradient> &value);
	double get_brightness() const { return brightness; }
	void set_brightness(double value);
	double get_glow() const { return glow; }
	void set_glow(double value);
	double get_hue_random_degrees() const { return hue_random_degrees; }
	void set_hue_random_degrees(double value);
	bool get_keep_colors() const { return keep_colors; }
	void set_keep_colors(bool value);
	Ref<ShaderInclude> get_shader() const { return shader; }
	void set_shader(const Ref<ShaderInclude> &value);

	// The layer for the shader (its own part on top of the shared one).
	virtual void plan(LookLayerPlan2D &r_plan) const;

	~LookLayer2D() override;
	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

	bool enabled = true;
	Ref<Gradient> gradient;
	double brightness = 1.0;
	double glow = 0.0;
	double hue_random_degrees = 0.0;
	bool keep_colors = false;
	Ref<ShaderInclude> shader;

	virtual bool draws_own_shader() const { return false; }
	void on_setting_changed(bool gates);
	void swap_watched(Ref<Resource> old_value, const Ref<Resource> &new_value);

private:
	void on_part_changed();
};

// The bullet itself (or a halo, a core, an outline): one picture that sits on
// the bullet and turns with it. In a burst it is a flash that grows and fades.
class LookBody2D : public LookLayer2D {
	GDCLASS(LookBody2D, LookLayer2D)

public:
#define PROPERTY_FIELD(name) name
#define PROPERTY_TABLE "look/look_body_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
	Ref<Texture2D> get_texture() const { return texture; }
	void set_texture(const Ref<Texture2D> &value);
	Ref<Mesh> get_mesh() const { return mesh; }
	void set_mesh(const Ref<Mesh> &value);
	Vector2 get_offset() const { return offset; }
	void set_offset(const Vector2 &value);

	void plan(LookLayerPlan2D &r_plan) const override;
	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	friend class LookPresets2D;
	bool draws_own_shader() const override { return picture == PICTURE_OWN_SHADER; }
	int picture = PICTURE_GLOW;
	Ref<Texture2D> texture;
	Ref<Mesh> mesh;
	double size = 1.0;
	double stretch = 1.0;
	Vector2 offset;
	double rotation_degrees = 0.0;
	double spin_degrees = 0.0;
	double animation_speed = 0.5;
	double pulse = 0.0;
	double pulse_speed = 2.0;
	bool upright = false;
};

// A ribbon behind the bullet that bends with its path: flames, a comet's tail,
// a jagged spark, a twisting strand.
class LookTail2D : public LookLayer2D {
	GDCLASS(LookTail2D, LookLayer2D)

public:
#define PROPERTY_TABLE "look/look_tail_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE

	void plan(LookLayerPlan2D &r_plan) const override;

protected:
	static void _bind_methods();

private:
	friend class LookPresets2D;
	bool draws_own_shader() const override { return true; }
	double length = 3.0;
	double width = 0.8;
	double end_width = 0.1;
	double fraying = 0.5;
	double flow_speed = 1.0;
	double jaggedness = 0.0;
	double wave = 0.0;
	double wave_count = 1.0;
	double wave_speed = 1.0;
	double wave_phase_degrees = 0.0;
	int pieces = 8;
};

// Particles the bullet leaves behind on its way (flames, smoke, sparks, ice
// chips). In a burst all of them fly out at once.
class LookParticles2D : public LookLayer2D {
	GDCLASS(LookParticles2D, LookLayer2D)

public:
#define PROPERTY_TABLE "look/look_particles_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
	Ref<Texture2D> get_texture() const { return texture; }
	void set_texture(const Ref<Texture2D> &value);
	Vector2 get_pull() const { return pull; }
	void set_pull(const Vector2 &value);

	void plan(LookLayerPlan2D &r_plan) const override;
	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	friend class LookPresets2D;
	bool draws_own_shader() const override { return picture == PICTURE_OWN_SHADER; }
	int count = 12;
	double life_sec = 0.5;
	int picture = PICTURE_SOFT;
	Ref<Texture2D> texture;
	int texture_columns = 1;
	int texture_rows = 1;
	double size = 0.4;
	double end_size = 0.1;
	double size_random = 0.3;
	double stretch = 1.0;
	int facing = FACING_RANDOM;
	double spin_degrees = 0.0;
	double area = 0.2;
	double speed = 0.5;
	double direction_degrees = 0.0;
	double spread_degrees = 360.0;
	double drag = 0.0;
	Vector2 pull;
	double follow = 0.0;
	double swirl_degrees = 0.0;
	double fade_in = 0.1;
};

// Shapes that circle the bullet (ice shards, sparks, little moons). Only a
// picture: bullets that circle a bullet and hit are BulletEscort2D's.
class LookSatellites2D : public LookLayer2D {
	GDCLASS(LookSatellites2D, LookLayer2D)

public:
#define PROPERTY_TABLE "look/look_satellites_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
	Ref<Texture2D> get_texture() const { return texture; }
	void set_texture(const Ref<Texture2D> &value);

	void plan(LookLayerPlan2D &r_plan) const override;
	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();

private:
	friend class LookPresets2D;
	bool draws_own_shader() const override { return picture == PICTURE_OWN_SHADER; }
	int count = 5;
	int picture = PICTURE_CRYSTAL;
	Ref<Texture2D> texture;
	double size = 0.4;
	double size_random = 0.2;
	double stretch = 1.0;
	int facing = FACING_MOTION;
	double spin_degrees = 0.0;
	double radius = 1.0;
	double radius_random = 0.0;
	double orbit_degrees = 180.0;
	double tilt_degrees = 0.0;
	double breathing = 0.0;
	double breathing_speed = 1.0;
	double animation_speed = 0.5;
};
#undef PROPERTY_FIELD

// Where a picture comes from (look/look_pictures2d.inc).
struct LookPictureInfo2D {
	enum Source : int { TEXTURE, // the user's, drawn as it is
		ATLAS, // a tile of LookLibrary2D::shapes
		CODE, // the look's shader
		OWN }; // the user's shader code
	const char *name;
	Source source;
	int tile;
};
const LookPictureInfo2D &look_picture_info2d(int picture);
String look_picture_hint2d();

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LookLayer2D::Picture);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LookLayer2D::Facing);
