#include "zone/bullet_zone2d.hpp"
#include "core/main_thread2d.hpp"

#include "core/property_table2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include "core/safe_callable2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

std::vector<BulletZone2D *> BulletZone2D::zones_in_tree;

BulletZone2D::~BulletZone2D() {
	destroying = true;
	teardown();
}

void BulletZone2D::teardown() {
	zones_in_tree.erase(std::remove(zones_in_tree.begin(), zones_in_tree.end(), this), zones_in_tree.end());
	sights.clear();
	preview.item.free_item();
}

void BulletZone2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
			zones_in_tree.push_back(this);
			refresh_preview();
			queue_warm_up();
			break;
		case NOTIFICATION_EXIT_TREE:
			zones_in_tree.erase(std::remove(zones_in_tree.begin(), zones_in_tree.end(), this), zones_in_tree.end());
			sights.clear(); // back in the tree it meets everyone anew
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED:
			refresh_preview();
			break;
		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION:
			reset_sweep();
			break;
		case NOTIFICATION_EXIT_CANVAS:
			preview.item.free_item(); // the next canvas gets its own
			break;
		case NOTIFICATION_PREDELETE:
			if (!refuse_free_in_user_code2d(this, emit_guard, destroying)) {
				teardown();
			}
			break;
	}
}

// Later in the frame: a level's factory may come into the tree after its zones.
void BulletZone2D::queue_warm_up() {
	if (warm_up_queued || (bullet_status.is_null() && reflected_data.is_null() && pickup.is_null()) || !is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	warm_up_queued = true;
	callable_mp_safe(this, &BulletZone2D::warm_up_gifts).call_deferred();
}

void BulletZone2D::warm_up_gifts() {
	warm_up_queued = false;
	BulletFactory2D *factory = is_inside_tree() && !is_queued_for_deletion() ? BulletFactory2D::find_for(*this, warm_up_factory_id) : nullptr;
	if (factory != nullptr) {
		factory->warm_up_new({ bullet_status, reflected_data, pickup }); // user code: neither of us may be left
	}
}

// ---- Settings ----------------------------------------------------------------------

void BulletZone2D::on_setting_changed(bool gates) {
	refused = false;
	if (gates || !settings.enabled) {
		sights.clear(); // who is in it now meets it anew
	}
	refresh_preview();
	queue_warm_up();
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
}

#define PROPERTY_CLASS BulletZone2D
#define PROPERTY_TABLE "zone/zone_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void BulletZone2D::set_size(const Vector2 &value) {
	if (!value.is_finite() || value.x < 0.0 || value.y < 0.0) {
		reject_property2d<BulletZone2D>("size", "must be finite and not negative");
	} else if (assign_if_changed2d(settings.size, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::set_can_hit_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		reject_property2d<BulletZone2D>("can_hit_mask", "must be between 0 and 4294967295 (0 = every bullet)");
	} else if (assign_if_changed2d(settings.can_hit_mask, (uint32_t)value)) {
		on_setting_changed(false);
	}
}

// The old Resource may be the last Ref of a script whose PREDELETE frees this
// zone: refused inside the guard, finished when it ends.
void BulletZone2D::set_reflected_data(const Ref<BulletVolleyData2D> &value) {
	GuardedScope2D drop_guard(this, emit_guard);
	if (assign_if_changed2d(reflected_data, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::set_pickup(const Ref<BulletPickupData2D> &value) {
	GuardedScope2D drop_guard(this, emit_guard);
	if (assign_if_changed2d(pickup, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::set_collector_path(const NodePath &value) {
	if (assign_if_changed2d(settings.collector_path, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::set_bullet_status(const Ref<BulletStatus2D> &value) {
	GuardedScope2D drop_guard(this, emit_guard);
	if (assign_if_changed2d(bullet_status, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::set_wind(const Vector2 &value) {
	if (!value.is_finite()) {
		reject_property2d<BulletZone2D>("wind", "must be finite");
	} else if (assign_if_changed2d(settings.wind, value)) {
		on_setting_changed(false);
	}
}

void BulletZone2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const bool shown = name == "radius" || name == "inner_radius" || name == "arc_degrees"		  ? settings.shape == SHAPE_CIRCLE
			: name == "size"																	  ? settings.shape == SHAPE_RECTANGLE
			: name == "reflect_mode" || name == "reflect_speed_scale" || name == "reflected_data" ? settings.response == RESPONSE_REFLECT
			: name == "pickup" || name == "collector_path"										  ? settings.response == RESPONSE_PICKUPS
			: name == "bullet_status"															  ? (settings.response == RESPONSE_LET_THROUGH || settings.response == RESPONSE_REFLECT)
			: name == "ends_lasers"																  ? settings.response == RESPONSE_CLEAR
			: name == "capacity"																  ? settings.response != RESPONSE_LET_THROUGH
																								  : true;
	if (!shown) {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // hidden, still saved
	}
}

PackedStringArray BulletZone2D::_get_configuration_warnings() const {
	PackedStringArray warnings;
	warn_of_sub_thread2d(*this, warnings);
	if (settings.shape == SHAPE_CIRCLE && settings.inner_radius > settings.radius) {
		warnings.push_back("inner_radius is larger than radius: the ring has no area.");
	}
	if (settings.response == RESPONSE_PICKUPS && pickup.is_null()) {
		warnings.push_back("response is Pickups but pickup is empty: bullets fly through.");
	}
	if (settings.response == RESPONSE_PICKUPS && is_inside_tree() && !settings.collector_path.is_empty() && collector() == nullptr) {
		warnings.push_back("collector_path leads to no Node2D: bullets fly through until it does.");
	}
	return warnings;
}

// ---- Script API --------------------------------------------------------------------

int BulletZone2D::pulse() {
	if (!is_inside_tree()) {
		UtilityFunctions::push_error("BulletZone2D.pulse: the zone is not in the scene tree, nothing answered.");
		return 0;
	}
	const uint64_t self_id = (uint64_t)get_instance_id();
	std::vector<uint64_t> factories;
	for (const BulletFactory2D *factory : BulletFactory2D::factories_in_tree) {
		factories.push_back((uint64_t)factory->get_instance_id());
	}
	int answered = 0;
	for (const uint64_t id : factories) {
		BulletFactory2D *factory = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(id)));
		if (factory != nullptr && factory->zone_is_here(*this)) {
			answered += factory->zone_pulse(*this);
			if (user_code_freed2d(this, self_id) || !is_inside_tree()) {
				break;
			}
		}
	}
	return answered;
}

int BulletZone2D::count_bullets() const {
	ZoneShape2D shape;
	if (!is_inside_tree() || !read_shape(shape)) {
		return 0;
	}
	int count = 0;
	for (const BulletFactory2D *factory : BulletFactory2D::factories_in_tree) {
		if (factory->zone_is_here(*this)) {
			count += factory->zone_count(*this, shape);
		}
	}
	return count;
}

bool BulletZone2D::contains_point(const Vector2 &position) const {
	ZoneShape2D shape;
	if (!position.is_finite()) {
		UtilityFunctions::push_error("BulletZone2D.contains_point: position must be finite.");
		return false;
	}
	return read_shape(shape) && shape.touches(shape.to_local(position), 0.0);
}

void BulletZone2D::reset_sweep() {
	for (Sight &sight : sights) {
		sight.jumped = true;
	}
}

void BulletZone2D::refill() {
	taken = 0;
	sights.clear(); // bullets it let through while it was empty count as new
}

// ---- For the factory ---------------------------------------------------------------

bool BulletZone2D::is_usable() const {
	return !destroying && !is_used_up() && is_inside_tree() && !is_queued_for_deletion();
}

bool BulletZone2D::has_answer() {
	if (refused) {
		return false;
	}
	switch (settings.response) {
		case RESPONSE_LET_THROUGH:
			return bullet_status.is_valid() || has_connections("bullets_entered") || has_connections("bullets_exited");
		case RESPONSE_PICKUPS:
			if (pickup.is_null()) {
				refused = true;
				UtilityFunctions::push_error("BulletZone2D: response is Pickups but pickup is empty, bullets fly through.");
				return false;
			}
			return collector() != nullptr;
		default:
			return true;
	}
}

bool BulletZone2D::read_shape(ZoneShape2D &r_shape) const {
	r_shape.circle = settings.shape == SHAPE_CIRCLE;
	r_shape.radius = settings.radius;
	r_shape.inner_radius = settings.inner_radius;
	r_shape.half_arc = settings.arc_degrees * Math::PI / 360.0;
	r_shape.half_x = (double)settings.size.x * 0.5;
	r_shape.half_y = (double)settings.size.y * 0.5;
	const Transform2D transform = is_inside_tree() ? get_global_transform() : get_transform();
	return transform.is_finite() && !(r_shape.circle && settings.inner_radius > settings.radius) && r_shape.place(transform);
}

bool BulletZone2D::read_field(ZoneFieldRules2D &r_rules) const {
	if (!has_field() || !read_shape(r_rules.shape)) {
		return false;
	}
	r_rules.count_bullet_size = settings.count_bullet_size;
	r_rules.pull = settings.pull;
	r_rules.swirl = settings.swirl;
	r_rules.speed_scale = settings.speed_scale;
	const Transform2D transform = get_global_transform();
	r_rules.wind = safe_normalized2d(transform.columns[0]) * settings.wind.x + safe_normalized2d(transform.columns[1]) * settings.wind.y;
	return true;
}

BulletZone2D::Sight *BulletZone2D::sight_of(uint64_t factory_id) {
	for (Sight &sight : sights) {
		if (sight.factory_id == factory_id) {
			return &sight;
		}
	}
	return nullptr;
}

bool BulletZone2D::begin_look(uint64_t factory_id, uint64_t pass, double longest_way, ZoneLook2D &r_look) {
	ZoneShape2D now;
	if (!read_shape(now)) {
		sights.clear();
		return false;
	}
	Sight *sight = sight_of(factory_id);
	if (sight == nullptr) {
		sights.erase(std::remove_if(sights.begin(), sights.end(), [](const Sight &s) { return ObjectDB::get_instance(ObjectID(s.factory_id)) == nullptr; }), sights.end());
		sights.emplace_back();
		sight = &sights.back();
		sight->factory_id = factory_id;
	}
	const bool follows = sight->pass != 0 && sight->pass + 1 == pass;
	if (!follows) {
		sight->volleys.clear(); // it was away for a while: everyone is new to it
	}
	const bool moved_here = follows && !sight->jumped && sight->shape.circle == now.circle;
	sight->jumped = false;
	r_look.set_path(moved_here ? sight->shape : now, now, longest_way);
	r_look.swept = true;
	r_look.count_bullet_size = settings.count_bullet_size;
	r_look.solid = settings.response == RESPONSE_REFLECT;
	sight->shape = now;
	sight->pass = pass;
	return true;
}

const ZoneMarks2D *BulletZone2D::find_marks(uint64_t factory_id, const ZoneVolley2D &seen, uint64_t pass) {
	Sight *sight = sight_of(factory_id);
	if (sight == nullptr || sight->volleys.empty()) {
		return nullptr;
	}
	const auto found = sight->volleys.find(seen.id);
	if (found == sight->volleys.end() || found->second.life_id != seen.life_id) {
		return nullptr;
	}
	found->second.pass = pass;
	return &found->second;
}

ZoneMarks2D &BulletZone2D::marks_for(uint64_t factory_id, const ZoneVolley2D &seen, uint64_t pass) {
	Sight *sight = sight_of(factory_id);
	if (sight == nullptr) {
		sights.emplace_back();
		sight = &sights.back();
		sight->factory_id = factory_id;
		sight->pass = pass;
		read_shape(sight->shape);
	}
	ZoneMarks2D &marks = sight->volleys[seen.id];
	if (marks.life_id != seen.life_id) {
		marks = ZoneMarks2D();
		marks.life_id = seen.life_id;
	}
	marks.pass = pass;
	return marks;
}

void BulletZone2D::end_look(uint64_t factory_id, uint64_t pass) {
	if (Sight *sight = sight_of(factory_id)) {
		for (auto it = sight->volleys.begin(); it != sight->volleys.end();) {
			it = it->second.pass != pass || it->second.inside <= 0 ? sight->volleys.erase(it) : std::next(it);
		}
	}
}

Node2D *BulletZone2D::collector() const {
	if (settings.collector_path.is_empty()) {
		return const_cast<BulletZone2D *>(this);
	}
	return Object::cast_to<Node2D>(get_node_or_null(settings.collector_path));
}

// ---- Preview -----------------------------------------------------------------------

NODE_PREVIEW_ACCESSORS2D(BulletZone2D)

void BulletZone2D::refresh_preview() {
	if (destroying || !is_inside_tree() || !preview.begin(*this)) {
		return;
	}
	preview_points = 0;
	ZoneShape2D shape;
	if (!read_shape(shape)) {
		return;
	}
	auto outline = [&](const PackedVector2Array &points) {
		RenderingServer::get_singleton()->canvas_item_add_polyline(preview.item.item, points, PackedColorArray({ preview.color }), 2.0);
		preview_points += (int)points.size();
	};
	PackedVector2Array points;
	if (!shape.circle) {
		for (const Vector2 &corner : { Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1), Vector2(-1, -1) }) {
			points.push_back(shape.to_global(ZoneShape2D::Point{ corner.x * shape.half_x, corner.y * shape.half_y }));
		}
		outline(points);
		return;
	}
	if (shape.is_arc()) {
		const int steps = 48;
		for (int k = 0; k <= steps * 2 + 1; ++k) { // along the outer side and back along the inner one
			const bool outer = k <= steps;
			const double angle = shape.half_arc * (outer ? (double)k / steps * 2.0 - 1.0 : 1.0 - (double)(k - steps - 1) / steps * 2.0);
			const double radius = outer ? shape.radius : shape.inner_radius;
			points.push_back(shape.to_global(ZoneShape2D::Point{ std::cos(angle) * radius, std::sin(angle) * radius }));
		}
		points.push_back(points[0]);
		outline(points);
		return;
	}
	for (const double radius : { shape.radius, shape.inner_radius }) {
		if (radius > 0.0) {
			const int steps = 64;
			points.clear();
			for (int k = 0; k <= steps; ++k) {
				const double angle = Math::TAU * (k % steps) / steps;
				points.push_back(shape.to_global(ZoneShape2D::Point{ std::cos(angle) * radius, std::sin(angle) * radius }));
			}
			outline(points);
		}
	}
}

Dictionary BulletZone2D::debug_get_preview() const {
	Dictionary info;
	info["alive"] = preview.item.valid();
	info["visible"] = preview.item.shown;
	info["points"] = preview.item.valid() ? preview_points : 0;
	info["draws"] = preview.item.draws;
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletZone2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	NODE_PREVIEW_BINDS2D(BulletZone2D);

	ClassDB::bind_method(D_METHOD("pulse"), &BulletZone2D::pulse);
	ClassDB::bind_method(D_METHOD("count_bullets"), &BulletZone2D::count_bullets);
	ClassDB::bind_method(D_METHOD("contains_point", "position"), &BulletZone2D::contains_point);
	ClassDB::bind_method(D_METHOD("reset_sweep"), &BulletZone2D::reset_sweep);
	ClassDB::bind_method(D_METHOD("get_taken_count"), &BulletZone2D::get_taken_count);
	ClassDB::bind_method(D_METHOD("is_used_up"), &BulletZone2D::is_used_up);
	ClassDB::bind_method(D_METHOD("refill"), &BulletZone2D::refill);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletZone2D::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_preview"), &BulletZone2D::debug_get_preview);

	const PropertyInfo volley(Variant::OBJECT, "volley", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "BulletVolley2D");
	const PropertyInfo indexes(Variant::PACKED_INT32_ARRAY, "bullet_indexes");
	ADD_SIGNAL(MethodInfo("bullets_entered", volley, indexes, PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "positions")));
	ADD_SIGNAL(MethodInfo("bullets_exited", volley, indexes));
	ADD_SIGNAL(MethodInfo("bullets_reflected", volley, indexes));
	ADD_SIGNAL(MethodInfo("used_up"));

	BIND_ENUM_CONSTANT(SHAPE_CIRCLE);
	BIND_ENUM_CONSTANT(SHAPE_RECTANGLE);
	BIND_ENUM_CONSTANT(RESPONSE_CLEAR);
	BIND_ENUM_CONSTANT(RESPONSE_REFLECT);
	BIND_ENUM_CONSTANT(RESPONSE_PICKUPS);
	BIND_ENUM_CONSTANT(RESPONSE_LET_THROUGH);
	BIND_ENUM_CONSTANT(REFLECT_MIRROR);
	BIND_ENUM_CONSTANT(REFLECT_BACK);
	BIND_ENUM_CONSTANT(REFLECT_OUTWARD);
	BIND_ENUM_CONSTANT(REFLECT_AT_SHOOTER);
}

} // namespace BlastBullets2D
