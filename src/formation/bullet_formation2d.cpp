#include "formation/bullet_formation2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/assign_if_changed2d.hpp"
#include "core/color_math2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

namespace BlastBullets2D {

BulletFormation2D::BulletFormation2D() :
		state(new FormationState2D()) {
	state->node_id = (uint64_t)get_instance_id();
	preview_item.z_index = 4000;
}

BulletFormation2D::~BulletFormation2D() {
	destroying = true;
	teardown();
}

// Its bullets fly on at once; nothing here runs user code.
void BulletFormation2D::teardown() {
	if (state->alive) {
		if (BulletFactory2D *owner = factory()) {
			owner->formation_unbind(*state);
		}
		state->alive = false;
	}
	preview_item.free_item();
}

void BulletFormation2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED:
			refresh_preview();
			break;
		case NOTIFICATION_EXIT_CANVAS:
			preview_item.free_item(); // the next canvas gets its own
			break;
		case NOTIFICATION_PREDELETE:
			if (destroying) {
				cancel_free();
				return;
			}
			if (emit_guard.depth > 0) {
				cancel_free(); // a handler of its own signal: finished by the emit
				emit_guard.refused_free = true;
				queue_free();
				return;
			}
			if (user_code_depth2d() > 0) {
				cancel_free();
				queue_free();
				return;
			}
			teardown();
			break;
	}
}

// ---- Settings ----------------------------------------------------------------------

void BulletFormation2D::on_setting_changed(bool gates) {
	state->layout_dirty = true;
	if (state->capacity() != (int)state->slots.size()) {
		synced_factory(); // bullets of slots that are gone hold none from now on
	}
	refresh_preview();
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
}

#define FORMATION_REJECT(name, text) \
	UtilityFunctions::push_error("BulletFormation2D: " #name " " text ", keeping the old value.")

#define FORMATION_GROUP(title)
#define FORMATION_ENUM(name, Enum, last_id, hint, gates)                     \
	void BulletFormation2D::set_##name(Enum value) {                         \
		if ((int)value < 0 || (int)value > (int)last_id) {                   \
			FORMATION_REJECT(name, "must be one of its options (" hint ")"); \
			return;                                                          \
		}                                                                    \
		if (assign_if_changed2d(state->settings.name, (int)value)) {         \
			on_setting_changed(gates);                                       \
		}                                                                    \
	}
#define FORMATION_BOOL(name, gates)                             \
	void BulletFormation2D::set_##name(bool value) {            \
		if (assign_if_changed2d(state->settings.name, value)) { \
			on_setting_changed(gates);                          \
		}                                                       \
	}
#define FORMATION_REAL(name, hint, ok, text)                \
	void BulletFormation2D::set_##name(double v) {          \
		if (!is_finite_real2d(v) || !(ok)) {                \
			FORMATION_REJECT(name, text);                   \
			return;                                         \
		}                                                   \
		if (assign_if_changed2d(state->settings.name, v)) { \
			on_setting_changed(false);                      \
		}                                                   \
	}
#define FORMATION_INT(name, hint, ok, text)                      \
	void BulletFormation2D::set_##name(int64_t v) {              \
		if (v > INT32_MAX || !(ok)) {                            \
			FORMATION_REJECT(name, text);                        \
			return;                                              \
		}                                                        \
		if (assign_if_changed2d(state->settings.name, (int)v)) { \
			on_setting_changed(false);                           \
		}                                                        \
	}
#define FORMATION_OWN(info, name)
#include "formation/formation_properties2d.inc"

void BulletFormation2D::set_custom_slots(const PackedVector2Array &value) {
	if (value.size() > pattern_max_bullets()) {
		FORMATION_REJECT(custom_slots, "holds more slots than BulletPatterns2D.max_bullets_per_pattern");
		return;
	}
	for (int64_t i = 0; i < value.size(); ++i) {
		if (!value[i].is_finite()) {
			FORMATION_REJECT(custom_slots, "must hold finite positions");
			return;
		}
	}
	if (assign_if_changed2d(state->settings.custom_slots, value)) {
		on_setting_changed(false);
	}
}

void BulletFormation2D::set_slots_offset(const Vector2 &value) {
	if (!value.is_finite()) {
		FORMATION_REJECT(slots_offset, "must be finite");
		return;
	}
	if (assign_if_changed2d(state->settings.slots_offset, value)) {
		on_setting_changed(false);
	}
}

void BulletFormation2D::set_launch_target_group(const StringName &value) {
	if (assign_if_changed2d(state->settings.launch_target_group, value)) {
		on_setting_changed(false);
	}
}

void BulletFormation2D::_validate_property(PropertyInfo &property) const {
	const FormationSettings2D &s = state->settings;
	const String name = property.name;
	const bool ring = s.layout == LAYOUT_RING;
	const bool shown = name == "slot_count"																							   ? s.layout != LAYOUT_CUSTOM
			: name == "radius" || name == "arc_degrees" || name == "ring_count" || name == "ring_spacing" || name == "alternate_rings" ? ring
			: name == "spacing"																										   ? s.layout == LAYOUT_LINE || s.layout == LAYOUT_WINGS || s.layout == LAYOUT_GRID || s.layout == LAYOUT_TRAIL
			: name == "columns"																										   ? s.layout == LAYOUT_GRID
			: name == "wing_angle_degrees"																							   ? s.layout == LAYOUT_WINGS
			: name == "custom_slots"																								   ? s.layout == LAYOUT_CUSTOM
			// A trail stands on the path its center flew.
			: name == "orbit_speed_degrees" || name == "slots_offset" || name == "pulse_amount" || name == "pulse_period_sec" ? s.layout != LAYOUT_TRAIL
			: name == "launch_target_group"																					  ? s.launch_aim == LAUNCH_AT_TARGET
			: name == "auto_launch_interval_sec" || name == "auto_launch_count"												  ? s.auto_launch != AUTO_LAUNCH_OFF
																															  : true;
	if (!shown) {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // hidden, still saved
	}
}

PackedStringArray BulletFormation2D::_get_configuration_warnings() const {
	PackedStringArray warnings;
	const FormationSettings2D &s = state->settings;
	if (s.layout == LAYOUT_CUSTOM && s.custom_slots.is_empty()) {
		warnings.push_back("The Custom layout has no slots: add positions to custom_slots.");
	}
	if (s.launch_aim == LAUNCH_AT_TARGET && s.launch_target_group.is_empty()) {
		warnings.push_back("launch_aim is Target but launch_target_group is empty: launches find nobody to aim at unless the script passes a target.");
	}
	return warnings;
}

// ---- Bullets in and out ------------------------------------------------------------

BulletFactory2D *BulletFormation2D::factory() const {
	return state->factory_id == 0 ? nullptr : Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(state->factory_id)));
}

BulletFactory2D *BulletFormation2D::synced_factory() const {
	BulletFactory2D *owner = factory();
	if (owner != nullptr) {
		owner->formation_sync(*state);
	}
	return owner;
}

bool BulletFormation2D::read_pose(FormationState2D::Pose &r_pose) const {
	if (!is_inside_tree()) {
		return false;
	}
	const Transform2D transform = get_global_transform();
	if (!transform.is_finite()) {
		return false;
	}
	r_pose.center = transform.get_origin();
	r_pose.angle = transform.columns[0] == Vector2() ? 0.0 : std::atan2((double)transform.columns[0].y, (double)transform.columns[0].x);
	return true;
}

const FormationState2D &BulletFormation2D::placed_state() const {
	if (factory() == nullptr) {
		FormationState2D::Pose pose;
		read_pose(pose); // out of the tree: around the origin
		state->start(pose);
	} else {
		state->refresh_places();
	}
	return *state;
}

int BulletFormation2D::join(const Variant &p_volley, int bullet_index) {
	const char *fn = "BulletFormation2D.join";
	BulletVolley2D *volley = live_object2d<BulletVolley2D>(p_volley);
	if (volley == nullptr) {
		UtilityFunctions::push_error(String(fn) + ": volley must be a live BulletVolley2D, nothing joined.");
		return 0;
	}
	if (volley->rejects_formation_call(bullet_index, fn)) {
		return 0;
	}
	if (!is_inside_tree()) {
		UtilityFunctions::push_error(String(fn) + ": the formation is not in the scene tree, nothing joined.");
		return 0;
	}
	if (bullet_index != -1 && volley->formation_members > 0 && volley->formation->alive && volley->formation != state) {
		UtilityFunctions::push_error(String(fn) + ": other bullets of this volley belong to another formation (a volley has one). Call leave_formation() on it first, or join the whole volley.");
		return 0;
	}
	const int joined = join_volley(*volley, bullet_index == -1 ? 0 : bullet_index, bullet_index == -1 ? volley->amount_bullets - 1 : bullet_index);
	if (joined < 0) {
		UtilityFunctions::push_error(String(fn) + ": this formation still holds bullets of another BulletFactory2D, nothing joined.");
	}
	return MAX(joined, 0);
}

int BulletFormation2D::join_volley(BulletVolley2D &volley, int first_bullet, int last_bullet) {
	BulletFactory2D *owner = volley.bullet_factory;
	FormationState2D::Pose pose;
	if (owner == nullptr || !read_pose(pose)) {
		return 0;
	}
	if (!owner->formation_bind(state)) {
		return -1;
	}
	if (!state->is_started()) {
		state->start(pose);
	} else {
		state->refresh_places();
	}
	if (volley.formation != state) {
		volley.formation_release_all();
		volley.formation_enter(state);
	}
	owner->formation_sync(*state);
	state->seat_waiting(*owner);
	const int joined = state->join(*owner, volley, first_bullet, last_bullet);
	if (volley.formation_members <= 0) {
		volley.formation_release_all();
	}
	return joined;
}

bool BulletFormation2D::read_aim(const Variant &at, const char *function_name, FormationAim2D &r_aim) {
	if (at.get_type() == Variant::NIL) {
		return true;
	}
	if (at.get_type() == Variant::VECTOR2 || at.get_type() == Variant::VECTOR2I) {
		r_aim.kind = FormationAim2D::POINT;
		r_aim.point = at;
		if (r_aim.point.is_finite()) {
			return true;
		}
	} else if (Node2D *node = live_object2d<Node2D>(at)) {
		r_aim.kind = FormationAim2D::NODE;
		r_aim.node_id = (uint64_t)node->get_instance_id();
		return true;
	}
	UtilityFunctions::push_error(String(function_name) + ": at must be a finite Vector2, a live Node2D or null (launch_aim), nothing launched.");
	return false;
}

int BulletFormation2D::launch(int count, const Variant &at) {
	FormationAim2D aim;
	if (count < 0) {
		UtilityFunctions::push_error("BulletFormation2D.launch: count must be at least 0 (0 = every seated bullet), nothing launched.");
		return 0;
	}
	if (!read_aim(at, "BulletFormation2D.launch", aim)) {
		return 0;
	}
	BulletFactory2D *owner = synced_factory();
	return owner != nullptr ? state->launch(*owner, count, aim) : 0;
}

bool BulletFormation2D::launch_slot(int slot, const Variant &at) {
	FormationAim2D aim;
	if (!slot_valid(slot, "launch_slot") || !read_aim(at, "BulletFormation2D.launch_slot", aim)) {
		return false;
	}
	BulletFactory2D *owner = synced_factory();
	return owner != nullptr && state->launch(*owner, 1, aim, slot) == 1;
}

int BulletFormation2D::recall() {
	return synced_factory() != nullptr ? state->recall() : 0;
}

int BulletFormation2D::release_all() {
	BulletFactory2D *owner = synced_factory();
	if (owner == nullptr) {
		return 0;
	}
	const int released = state->member_count();
	owner->formation_release_members(*state);
	return released;
}

// ---- Readouts ----------------------------------------------------------------------

int BulletFormation2D::get_member_count() const {
	return synced_factory() != nullptr ? state->member_count() : 0;
}

int BulletFormation2D::get_seated_count() const {
	return synced_factory() != nullptr ? state->seated : 0;
}

int BulletFormation2D::get_free_slot_count() const {
	return synced_factory() != nullptr ? state->free_slots() : state->capacity();
}

int BulletFormation2D::get_room() const {
	return synced_factory() != nullptr ? state->room() : state->capacity();
}

bool BulletFormation2D::is_full() const {
	return get_free_slot_count() <= 0;
}

bool BulletFormation2D::slot_valid(int slot, const char *function_name) const {
	if (slot >= 0 && slot < state->capacity()) {
		return true;
	}
	UtilityFunctions::push_error(String("BulletFormation2D.") + function_name + ": slot " + String::num_int64(slot) + " is out of range (the formation has " + String::num_int64(state->capacity()) + " slots).");
	return false;
}

Transform2D BulletFormation2D::get_slot_transform(int slot) const {
	if (!slot_valid(slot, "get_slot_transform")) {
		return Transform2D();
	}
	const FormationState2D &f = placed_state();
	Vector2 facing = f.slot_facing(slot);
	if (facing == Vector2()) {
		facing = f.outward_of(slot); // Keep, or Travel at rest
	}
	return Transform2D(facing.angle(), f.slot_position(slot));
}

PackedVector2Array BulletFormation2D::get_slot_positions() const {
	PackedVector2Array positions;
	const FormationState2D &f = placed_state();
	positions.resize(f.get_placed_count());
	for (int k = 0; k < f.get_placed_count(); ++k) {
		positions.set(k, f.slot_position(k));
	}
	return positions;
}

Dictionary BulletFormation2D::get_slot_bullet(int slot) const {
	Dictionary info;
	if (!slot_valid(slot, "get_slot_bullet") || synced_factory() == nullptr) {
		return info;
	}
	const FormationState2D::Member &member = state->slots[(size_t)slot];
	if (member.taken()) {
		info["volley"] = member.volley;
		info["bullet_index"] = member.bullet;
		info["phase"] = (int)member.seat->phase;
	}
	return info;
}

// ---- Signals -----------------------------------------------------------------------

void BulletFormation2D::emit_bullet_seated(BulletVolley2D *volley, int bullet_index, int slot, bool returned) {
	emit_guarded2d(this, emit_guard, "bullet_seated", volley, bullet_index, slot, returned);
}

void BulletFormation2D::emit_bullet_launched(BulletVolley2D *volley, int bullet_index, int slot) {
	emit_guarded2d(this, emit_guard, "bullet_launched", volley, bullet_index, slot);
}

void BulletFormation2D::emit_fill_state(bool filled) {
	if (filled) {
		emit_guarded2d(this, emit_guard, "formation_filled");
	} else {
		emit_guarded2d(this, emit_guard, "formation_emptied");
	}
}

// ---- Preview -----------------------------------------------------------------------

void BulletFormation2D::set_preview_enabled(bool value) {
	if (assign_if_changed2d(preview_enabled, value)) {
		refresh_preview();
	}
}

void BulletFormation2D::set_preview_during_runtime(bool value) {
	if (assign_if_changed2d(preview_during_runtime, value)) {
		refresh_preview();
	}
}

void BulletFormation2D::set_preview_color(const Color &value) {
	if (!color_is_finite2d(value)) {
		FORMATION_REJECT(preview_color, "must be finite");
		return;
	}
	if (assign_if_changed2d(preview_color, value)) {
		refresh_preview();
	}
}

void BulletFormation2D::set_preview_z_index(int64_t value) {
	if (value < RenderingServer::CANVAS_ITEM_Z_MIN || value > RenderingServer::CANVAS_ITEM_Z_MAX) {
		FORMATION_REJECT(preview_z_index, "must be between -4096 and 4096");
		return;
	}
	preview_item.set_z((int)value, preview_item.z_as_relative);
}

void BulletFormation2D::set_preview_z_as_relative(bool value) {
	preview_item.set_z(preview_item.z_index, value);
}

bool BulletFormation2D::preview_wanted() const {
	return preview_enabled && (Engine::get_singleton()->is_editor_hint() || preview_during_runtime);
}

void BulletFormation2D::refresh_runtime_preview() {
	if (preview_during_runtime) {
		refresh_preview();
	}
}

// The slots as diamonds with the way each faces, plus the center.
void BulletFormation2D::refresh_preview() {
	if (destroying || !is_inside_tree()) {
		return;
	}
	const bool wanted = preview_wanted();
	if (is_transform_notification_enabled() != wanted) {
		set_notify_transform(wanted);
	}
	if (!wanted) {
		preview_item.hide();
		return;
	}
	preview_item.ensure(*this);
	preview_item.sync(*this, true);
	preview_item.begin_draw();
	const FormationState2D &f = placed_state();
	preview_slots = 0;
	PackedVector2Array lines;
	auto line = [&lines](const Vector2 &a, const Vector2 &b) {
		lines.push_back(a);
		lines.push_back(b);
	};
	const real_t size = 5.0;
	for (int k = 0; k < f.get_placed_count(); ++k) {
		const Vector2 &at = f.slot_position(k);
		if (!(at + Vector2(100, 100)).is_finite() || !(at - Vector2(100, 100)).is_finite()) {
			continue;
		}
		const Vector2 up = at + Vector2(0, -size), right = at + Vector2(size, 0), down = at + Vector2(0, size), left = at + Vector2(-size, 0);
		line(up, right);
		line(right, down);
		line(down, left);
		line(left, up);
		if (f.slot_facing(k) != Vector2()) {
			line(at + f.slot_facing(k) * size, at + f.slot_facing(k) * (size * (real_t)3.0));
		}
		++preview_slots;
	}
	const Vector2 &center = f.get_center();
	if (preview_slots > 0 && center.is_finite()) {
		line(center + Vector2(-size, 0), center + Vector2(size, 0));
		line(center + Vector2(0, -size), center + Vector2(0, size));
		RenderingServer::get_singleton()->canvas_item_add_multiline(preview_item.item, lines, PackedColorArray({ preview_color }), 1.5);
	}
}

Dictionary BulletFormation2D::debug_get_preview() const {
	Dictionary info;
	info["alive"] = preview_item.valid();
	info["visible"] = preview_item.shown;
	info["slots"] = preview_item.valid() ? preview_slots : 0;
	info["draws"] = preview_item.draws;
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletFormation2D::_bind_methods() {
	const StringName cls = get_class_static();
	auto property = [&cls](const PropertyInfo &info) {
		ClassDB::add_property(cls, info, "set_" + String(info.name), "get_" + String(info.name));
	};
#define FORMATION_ACCESSORS(name)                                                 \
	ClassDB::bind_method(D_METHOD("get_" #name), &BulletFormation2D::get_##name); \
	ClassDB::bind_method(D_METHOD("set_" #name, "value"), &BulletFormation2D::set_##name)
#define FORMATION_GROUP(title) ADD_GROUP(title, "");
#define FORMATION_ENUM(name, Enum, last_id, hint, gates) \
	FORMATION_ACCESSORS(name);                           \
	property(PropertyInfo(Variant::INT, #name, PROPERTY_HINT_ENUM, hint));
#define FORMATION_BOOL(name, gates) \
	FORMATION_ACCESSORS(name);      \
	property(PropertyInfo(Variant::BOOL, #name));
#define FORMATION_REAL(name, hint, ok, text) \
	FORMATION_ACCESSORS(name);               \
	property(PropertyInfo(Variant::FLOAT, #name, PROPERTY_HINT_RANGE, hint));
#define FORMATION_INT(name, hint, ok, text) \
	FORMATION_ACCESSORS(name);              \
	property(PropertyInfo(Variant::INT, #name, PROPERTY_HINT_RANGE, hint));
#define FORMATION_OWN(info, name) \
	FORMATION_ACCESSORS(name);    \
	property(info);
#include "formation/formation_properties2d.inc"

	ADD_GROUP("Preview", "");
	FORMATION_ACCESSORS(preview_enabled);
	property(PropertyInfo(Variant::BOOL, "preview_enabled"));
	FORMATION_ACCESSORS(preview_during_runtime);
	property(PropertyInfo(Variant::BOOL, "preview_during_runtime"));
	FORMATION_ACCESSORS(preview_color);
	property(PropertyInfo(Variant::COLOR, "preview_color"));
	FORMATION_ACCESSORS(preview_z_index);
	property(PropertyInfo(Variant::INT, "preview_z_index", PROPERTY_HINT_RANGE, "-4096,4096,1"));
	FORMATION_ACCESSORS(preview_z_as_relative);
	property(PropertyInfo(Variant::BOOL, "preview_z_as_relative"));

	ClassDB::bind_method(D_METHOD("join", "volley", "bullet_index"), &BulletFormation2D::join, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("launch", "count", "at"), &BulletFormation2D::launch, DEFVAL(0), DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("launch_slot", "slot", "at"), &BulletFormation2D::launch_slot, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("recall"), &BulletFormation2D::recall);
	ClassDB::bind_method(D_METHOD("release_all"), &BulletFormation2D::release_all);
	ClassDB::bind_method(D_METHOD("get_capacity"), &BulletFormation2D::get_capacity);
	ClassDB::bind_method(D_METHOD("get_member_count"), &BulletFormation2D::get_member_count);
	ClassDB::bind_method(D_METHOD("get_seated_count"), &BulletFormation2D::get_seated_count);
	ClassDB::bind_method(D_METHOD("get_free_slot_count"), &BulletFormation2D::get_free_slot_count);
	ClassDB::bind_method(D_METHOD("is_full"), &BulletFormation2D::is_full);
	ClassDB::bind_method(D_METHOD("get_slot_transform", "slot"), &BulletFormation2D::get_slot_transform);
	ClassDB::bind_method(D_METHOD("get_slot_positions"), &BulletFormation2D::get_slot_positions);
	ClassDB::bind_method(D_METHOD("get_slot_bullet", "slot"), &BulletFormation2D::get_slot_bullet);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletFormation2D::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_preview"), &BulletFormation2D::debug_get_preview);

	const PropertyInfo volley(Variant::OBJECT, "volley", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "BulletVolley2D");
	ADD_SIGNAL(MethodInfo("bullet_seated", volley, PropertyInfo(Variant::INT, "bullet_index"), PropertyInfo(Variant::INT, "slot"), PropertyInfo(Variant::BOOL, "returned")));
	ADD_SIGNAL(MethodInfo("bullet_launched", volley, PropertyInfo(Variant::INT, "bullet_index"), PropertyInfo(Variant::INT, "slot")));
	ADD_SIGNAL(MethodInfo("formation_filled"));
	ADD_SIGNAL(MethodInfo("formation_emptied"));

	BIND_ENUM_CONSTANT(LAYOUT_RING);
	BIND_ENUM_CONSTANT(LAYOUT_LINE);
	BIND_ENUM_CONSTANT(LAYOUT_WINGS);
	BIND_ENUM_CONSTANT(LAYOUT_GRID);
	BIND_ENUM_CONSTANT(LAYOUT_TRAIL);
	BIND_ENUM_CONSTANT(LAYOUT_CUSTOM);
	BIND_ENUM_CONSTANT(SLOT_FIRST_FREE);
	BIND_ENUM_CONSTANT(SLOT_NEAREST);
	BIND_ENUM_CONSTANT(FULL_FLY_ON);
	BIND_ENUM_CONSTANT(FULL_LAUNCH_OLDEST);
	BIND_ENUM_CONSTANT(FACE_OUTWARD);
	BIND_ENUM_CONSTANT(FACE_INWARD);
	BIND_ENUM_CONSTANT(FACE_TRAVEL);
	BIND_ENUM_CONSTANT(FACE_FORWARD);
	BIND_ENUM_CONSTANT(FACE_KEEP);
	BIND_ENUM_CONSTANT(LAUNCH_OUTWARD);
	BIND_ENUM_CONSTANT(LAUNCH_FORWARD);
	BIND_ENUM_CONSTANT(LAUNCH_TRAVEL);
	BIND_ENUM_CONSTANT(LAUNCH_AT_TARGET);
	BIND_ENUM_CONSTANT(LAUNCH_KEEP);
	BIND_ENUM_CONSTANT(ORDER_SLOT);
	BIND_ENUM_CONSTANT(ORDER_OLDEST);
	BIND_ENUM_CONSTANT(ORDER_NEAREST);
	BIND_ENUM_CONSTANT(AUTO_LAUNCH_OFF);
	BIND_ENUM_CONSTANT(AUTO_LAUNCH_INTERVAL);
	BIND_ENUM_CONSTANT(AUTO_LAUNCH_WHEN_FULL);
	BIND_ENUM_CONSTANT(PHASE_NONE);
	BIND_ENUM_CONSTANT(PHASE_FLYING_IN);
	BIND_ENUM_CONSTANT(PHASE_SEATED);
	BIND_ENUM_CONSTANT(PHASE_LAUNCHED);
	BIND_ENUM_CONSTANT(PHASE_RETURNING);
}

} // namespace BlastBullets2D
