#pragma once

#include "data/bullet_sound_data2d.hpp"
#include "look/look_layer2d.hpp"

#include <godot_cpp/variant/typed_array.hpp>

#include <vector>

namespace BlastBullets2D {

// Layers of a look thrown out at once: the shards of a broken ice bolt, a
// muzzle flash, a shockwave. BulletLook2D.bursts plays them on what happens to
// its bullets; BulletFactory2D.play_burst plays one anywhere. The layers are
// the ones a flying bullet wears, so the same shards serve both: particles and
// satellites fly out, bodies flash (they grow and fade), tails are left out.
class LookBurst2D : public Resource {
	GDCLASS(LookBurst2D, Resource)

public:
	// Serialized: never renumber.
	enum Direction : int {
		DIRECTION_FLIGHT = 0,
		DIRECTION_BACK = 1,
	};

	int64_t get_triggers() const { return triggers; }
	void set_triggers(int64_t value);
	TypedArray<LookLayer2D> get_layers() const { return layers; }
	void set_layers(const TypedArray<LookLayer2D> &value);
	Ref<BulletSoundData2D> get_sound() const { return sound; }
	void set_sound(const Ref<BulletSoundData2D> &value);
	Vector2 get_offset() const { return offset; }
	void set_offset(const Vector2 &value);

#define PROPERTY_FIELD(name) name
#define PROPERTY_TABLE "look/look_burst_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD

	// Goes up with every change, a layer's included. An array edited in place
	// is noticed by refresh() (every spawn calls it).
	uint32_t get_serial() const { return serial; }
	void refresh();

protected:
	static void _bind_methods();

private:
	friend class LookPresets2D;
	int64_t triggers = 0;
	TypedArray<LookLayer2D> layers;
	Ref<BulletSoundData2D> sound;
	int direction = DIRECTION_FLIGHT;
	double scale = 1.0;
	double every_sec = 0.0; // on the way: once every so often
	double chance = 1.0;
	double delay_sec = 0.0; // a later part of something bigger
	Vector2 offset; // where it goes off, in sizes: ahead, aside
	double scatter = 0.0; // and how far off that by chance
	double y_sort_offset = 0.0; // BulletFactory2D's Y-Sorting: px farther down than drawn
	double flash_sec = 0.15;
	double flash_from = 0.6;
	double flash_to = 1.4;

	std::vector<uint64_t> watched;
	uint32_t serial = 1;

	void on_setting_changed(bool gates);
	void on_layer_changed();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LookBurst2D::Direction);
