#include "look/look_burst2d.hpp"

#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"
#include "look/bullet_look2d.hpp"

using namespace godot;

namespace BlastBullets2D {

// Bit k stands for EffectLayerData2D.EffectTrigger k (0, the trail, is the one
// thing a burst cannot follow).
#define LOOK_TRIGGER_HINT "Spawn:2,Hit:4,Destroy:8,Bounce:16,Lifetime Over:32,Clear:64,Despawn:128,Split:256,Any Hit:512"

namespace {
constexpr int64_t ALL_TRIGGERS = 0x3FE;
} // namespace

void LookBurst2D::on_setting_changed(bool gates) {
	++serial;
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void LookBurst2D::on_layer_changed() {
	on_setting_changed(false);
}

void LookBurst2D::refresh() {
	if (watch_resources2d(layers, callable_mp_safe(this, &LookBurst2D::on_layer_changed), watched)) {
		on_setting_changed(false);
	}
}

void LookBurst2D::set_triggers(int64_t value) {
	if ((value & ~ALL_TRIGGERS) != 0) {
		UtilityFunctions::push_error("LookBurst2D: triggers holds an unknown trigger, keeping the old value.");
	} else if (assign_if_changed2d(triggers, value)) {
		on_setting_changed(false);
	}
}

void LookBurst2D::set_layers(const TypedArray<LookLayer2D> &value) {
	const TypedArray<LookLayer2D> old = layers;
	layers = value;
	refresh();
}

void LookBurst2D::set_sound(const Ref<BulletSoundData2D> &value) {
	const Ref<BulletSoundData2D> old = sound;
	if (assign_if_changed2d(sound, value)) {
		on_setting_changed(false);
	}
}

void LookBurst2D::set_offset(const Vector2 &value) {
	if (!value.is_finite()) {
		reject_property2d<LookBurst2D>("offset", "must be finite");
	} else if (assign_if_changed2d(offset, value)) {
		on_setting_changed(false);
	}
}

#define PROPERTY_CLASS LookBurst2D
#define PROPERTY_FIELD(name) name
#define PROPERTY_TABLE "look/look_burst_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void LookBurst2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	BIND_ENUM_CONSTANT(DIRECTION_FLIGHT);
	BIND_ENUM_CONSTANT(DIRECTION_BACK);
}
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
