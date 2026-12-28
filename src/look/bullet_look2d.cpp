#include "look/bullet_look2d.hpp"

#include "core/live_object2d.hpp"
#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"
#include "look/look_presets2d.hpp"

#include <godot_cpp/classes/texture.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

void collect_look_layers2d(const TypedArray<LookLayer2D> &layers, std::vector<LookLayerPlan2D> &r_plans) {
	for (int64_t i = 0; i < layers.size(); ++i) {
		const LookLayer2D *layer = Object::cast_to<LookLayer2D>((Object *)layers[i]);
		if (layer != nullptr && layer->get_enabled()) {
			r_plans.emplace_back();
			layer->plan(r_plans.back());
		}
	}
}

bool watch_resources2d(const Array &values, const Callable &watch, std::vector<uint64_t> &watched) {
	const StringName changed("changed");
	std::vector<uint64_t> now;
	now.reserve((size_t)values.size());
	for (int64_t i = 0; i < values.size(); ++i) {
		const Object *held = values[i];
		now.push_back(held != nullptr ? held->get_instance_id() : 0);
	}
	if (now == watched) {
		return false;
	}
	for (const uint64_t id : watched) {
		Object *left = id != 0 ? ObjectDB::get_instance(ObjectID(id)) : nullptr;
		if (left != nullptr && left->is_connected(changed, watch)) {
			left->disconnect(changed, watch);
		}
	}
	for (const uint64_t id : now) {
		Object *held = id != 0 ? ObjectDB::get_instance(ObjectID(id)) : nullptr;
		if (held != nullptr && !held->is_connected(changed, watch)) {
			held->connect(changed, watch);
		}
	}
	watched = std::move(now);
	return true;
}

void BulletLook2D::on_setting_changed(bool gates) {
	++serial;
	if (gates) {
		notify_property_list_changed();
	}
	emit_changed();
}

void BulletLook2D::on_part_changed() {
	on_setting_changed(false);
}

void BulletLook2D::swap_watched(const Ref<Resource> &old_value, const Ref<Resource> &new_value) {
	const Callable watch = callable_mp_safe(this, &BulletLook2D::on_part_changed);
	const StringName changed("changed");
	if (old_value.is_valid() && old_value->is_connected(changed, watch)) {
		old_value->disconnect(changed, watch);
	}
	if (new_value.is_valid() && !new_value->is_connected(changed, watch)) {
		new_value->connect(changed, watch);
	}
}

// Layers and bursts are watched through one list, so a layer that a burst
// shares with the look still reaches both.
void BulletLook2D::refresh() {
	Array parts;
	for (int64_t i = 0; i < layers.size(); ++i) {
		parts.push_back(layers[i]);
	}
	for (int64_t i = 0; i < bursts.size(); ++i) {
		parts.push_back(bursts[i]);
		LookBurst2D *burst = Object::cast_to<LookBurst2D>((Object *)bursts[i]);
		if (burst != nullptr) {
			burst->refresh();
		}
	}
	if (watch_resources2d(parts, callable_mp_safe(this, &BulletLook2D::on_part_changed), watched)) {
		on_setting_changed(false);
	}
}

void BulletLook2D::set_layers(const TypedArray<LookLayer2D> &value) {
	const TypedArray<LookLayer2D> old = layers; // the last holder of a layer runs its drop at the end
	layers = value;
	refresh();
}

void BulletLook2D::set_bursts(const TypedArray<LookBurst2D> &value) {
	const TypedArray<LookBurst2D> old = bursts;
	bursts = value;
	refresh();
}

void BulletLook2D::set_gradient(const Ref<Gradient> &value) {
	const Ref<Gradient> old = coloring.gradient;
	if (assign_if_changed2d(coloring.gradient, value)) {
		swap_watched(old, value);
		on_setting_changed(true);
	}
}

void BulletLook2D::set_shader(const Ref<ShaderInclude> &value) {
	const Ref<ShaderInclude> old = coloring.shader;
	if (assign_if_changed2d(coloring.shader, value)) {
		swap_watched(old, value);
		on_setting_changed(false);
	}
}

namespace {

// Whether a uniform may be called `name` and hold `value`.
bool is_shader_parameter(const Variant &name, const Variant &value) {
	const bool is_name = name.get_type() == Variant::STRING || name.get_type() == Variant::STRING_NAME;
	if (!is_name || !String(name).is_valid_identifier() || String(name).begins_with("bb_")) {
		reject_property2d<BulletLook2D>("shader_parameters", vformat("can't set \"%s\" (a parameter is named like a uniform of your shader code, never \"bb_...\")", is_name ? String(name) : String("?")));
		return false;
	}
	if (value.get_type() == Variant::OBJECT && live_object2d<Texture>(value) == nullptr) {
		reject_property2d<BulletLook2D>("shader_parameters", vformat("can't set \"%s\" (the only objects a shader takes are textures)", String(name)));
		return false;
	}
	return true;
}

} // namespace

void BulletLook2D::set_shader_parameters(const Dictionary &value) {
	const Array names = value.keys();
	for (int64_t i = 0; i < names.size(); ++i) {
		if (!is_shader_parameter(names[i], value[names[i]])) {
			return;
		}
	}
	const Dictionary old = shader_parameters.duplicate(); // the last holder of a texture lets go at the end
	shader_parameters.clear();
	for (int64_t i = 0; i < names.size(); ++i) {
		shader_parameters[StringName(names[i])] = value[names[i]];
	}
	++parameter_serial;
	emit_changed();
}

void BulletLook2D::set_shader_parameter(const StringName &name, const Variant &value) {
	if (!is_shader_parameter(name, value)) {
		return;
	}
	const Variant old = get_shader_parameter(name);
	if (value.get_type() == Variant::NIL) {
		shader_parameters.erase(name);
	} else {
		shader_parameters[name] = value;
	}
	++parameter_serial;
	emit_changed();
}

void BulletLook2D::collect_layers(std::vector<LookLayerPlan2D> &r_plans) const {
	collect_look_layers2d(layers, r_plans);
}

#define PROPERTY_CLASS BulletLook2D
#define PROPERTY_FIELD(name) BLAST_LOOK_FIELD_##name
#define PROPERTY_TABLE "look/look_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void BulletLook2D::apply_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		if (preset != PRESET_CUSTOM) {
			UtilityFunctions::push_error("BulletLook2D.apply_preset: unknown preset, keeping the old look.");
		}
		return;
	}
	const TypedArray<LookLayer2D> old_layers = layers;
	const TypedArray<LookBurst2D> old_bursts = bursts;
	LookPresets2D made = LookPresets2D::make(preset);
	layers = made.layers;
	bursts = made.bursts;
	afterglow = made.afterglow;
	refresh();
	notify_property_list_changed();
}

BulletLook2D::Preset BulletLook2D::get_matching_preset() const {
	return (Preset)LookPresets2D::matching(layers, bursts, afterglow);
}

Ref<BulletLook2D> BulletLook2D::create_preset(Preset preset) {
	if (preset <= PRESET_CUSTOM || preset >= PRESET_COUNT) {
		UtilityFunctions::push_error(String("BulletLook2D.create_preset: preset must be between 1 and ") + String::num_int64(PRESET_COUNT - 1) + ", nothing created.");
		return Ref<BulletLook2D>();
	}
	Ref<BulletLook2D> look;
	look.instantiate();
	look->apply_preset(preset);
	return look;
}

PackedStringArray BulletLook2D::get_preset_names() {
	PackedStringArray names;
	for (int p = 0; p < PRESET_COUNT; ++p) {
		names.push_back(LookPresets2D::name_of(p));
	}
	return names;
}

void BulletLook2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool swept = coloring.gradient.is_valid() && coloring.gradient_mode != GRADIENT_IN_EACH_PICTURE;
	const bool hidden = (name == "color" && !coloring.recolor) ||
			(name == "gradient_mode" && coloring.gradient.is_null()) ||
			(name == "gradient_length" && (!swept || coloring.gradient_mode == GRADIENT_OVER_TIME)) ||
			((name == "gradient_speed" || name == "gradient_random") && (!swept || coloring.gradient_mode != GRADIENT_OVER_TIME));
	if (hidden) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void BulletLook2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("apply_preset", "preset"), &BulletLook2D::apply_preset);
	ClassDB::bind_method(D_METHOD("get_matching_preset"), &BulletLook2D::get_matching_preset);
	ClassDB::bind_static_method("BulletLook2D", D_METHOD("create_preset", "preset"), &BulletLook2D::create_preset);
	ClassDB::bind_static_method("BulletLook2D", D_METHOD("get_preset_names"), &BulletLook2D::get_preset_names);
	ClassDB::bind_method(D_METHOD("set_shader_parameter", "name", "value"), &BulletLook2D::set_shader_parameter);
	ClassDB::bind_method(D_METHOD("get_shader_parameter", "name"), &BulletLook2D::get_shader_parameter);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "preset", PROPERTY_HINT_ENUM, LookPresets2D::menu_hint(), PROPERTY_USAGE_EDITOR), "apply_preset", "get_matching_preset");
#include "core/property_table_binds2d.inc"

	for (int p = 0; p < PRESET_COUNT; ++p) {
		ClassDB::bind_integer_constant("BulletLook2D", "Preset", LookPresets2D::constant_of(p), p);
	}
	BIND_ENUM_CONSTANT(GRADIENT_IN_EACH_PICTURE);
	BIND_ENUM_CONSTANT(GRADIENT_FRONT_TO_BACK);
	BIND_ENUM_CONSTANT(GRADIENT_SIDE_TO_SIDE);
	BIND_ENUM_CONSTANT(GRADIENT_OVER_TIME);
}
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
