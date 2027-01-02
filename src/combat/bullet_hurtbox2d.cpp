#include "combat/bullet_hurtbox2d.hpp"
#include "core/periodic_wait2d.hpp"

#include "combat/painted_pictures2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "factory/shape_footprint2d.hpp"

#include <godot_cpp/classes/collision_polygon2d.hpp>
#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/line2d.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/polygon2d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

namespace {
// Goes along when a dead one is duplicated or packed: the copy is alive, and
// must not stay as untouchable as the dead.
constexpr const char *WAS_MONITORABLE = "_blast_was_monitorable";
} // namespace

std::vector<BulletHurtbox2D *> BulletHurtbox2D::living;

void BulletHurtbox2D::join_living() {
	if (place_in_living == SIZE_MAX) {
		place_in_living = living.size();
		living.push_back(this);
	}
}

void BulletHurtbox2D::leave_living() {
	if (place_in_living != SIZE_MAX) {
		living[place_in_living] = living.back();
		living[place_in_living]->place_in_living = place_in_living;
		living.pop_back();
		place_in_living = SIZE_MAX;
		if (living.empty()) {
			std::vector<BulletHurtbox2D *>().swap(living);
		}
	}
}

BulletHurtbox2D::BulletHurtbox2D() {
	set_collision_mask(0); // it looks for nobody: what hurts it finds it
}

BulletHurtbox2D::~BulletHurtbox2D() {
	destroying = true;
	teardown();
}

void BulletHurtbox2D::teardown() {
	leave_living();
	preview.item.free_item();
	drop_bar();
	const std::vector<HurtboxWatcher2D *> told = std::move(watchers);
	watchers.clear();
	for (HurtboxWatcher2D *one : told) {
		one->hurtbox_gone();
	}
}

void BulletHurtbox2D::remove_watcher(HurtboxWatcher2D *watcher) {
	watchers.erase(std::remove(watchers.begin(), watchers.end(), watcher), watchers.end());
}

void BulletHurtbox2D::tell_watchers() const {
	for (HurtboxWatcher2D *one : watchers) {
		one->hurtbox_changed();
	}
}

void BulletHurtbox2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	switch (p_what) {
		case NOTIFICATION_PARENTED:
			if (wave_id && get_parent()->get_instance_id() != wave_id) {
				wave_id = 0; // taken away, even if handed back later
			}
			break;
		case NOTIFICATION_ENTER_TREE:
			join_living();
			refresh_shape();
			if (dead && hid_body) {
				carrier.slow_guns(*get_body(), 0.0);
			}
			callbacks.apply(*this, false, !in_editor);
			refresh_preview();
			queue_warm_up();
			break;
		case NOTIFICATION_READY:
			if (!ready_once) {
				ready_once = true;
				was_monitorable = is_monitorable();
				if (has_meta(WAS_MONITORABLE)) { // a copy of a dead one: it lives
					was_monitorable = get_meta(WAS_MONITORABLE);
					out_of_play = true;
					settle_monitorable_later();
				}
			}
			break;
		case NOTIFICATION_EXIT_TREE:
			leave_tree();
			break;
		case NOTIFICATION_CHILD_ORDER_CHANGED:
			refresh_shape();
			break;
		case NOTIFICATION_PHYSICS_PROCESS:
			if (callbacks.physics_on) {
				run_frame(get_physics_process_delta_time());
			}
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			refresh_preview();
			break;
		case NOTIFICATION_TRANSFORM_CHANGED:
			refresh_preview();
			break;
		case NOTIFICATION_EXIT_CANVAS:
			preview.item.free_item(); // the next canvas gets its own
			drop_bar();
			break;
		case NOTIFICATION_PREDELETE:
			if (!refuse_free_in_user_code2d(this, emit_guard, destroying)) {
				teardown();
			}
			break;
	}
}

void BulletHurtbox2D::leave_tree() {
	leave_living();
	touched.clear();
	const std::vector<HurtboxWatcher2D *> told = watchers; // they may leave it
	for (HurtboxWatcher2D *one : told) {
		one->hurtbox_left_tree();
	}
	Node *body = get_body();
	guarded_user_call2d(this, emit_guard, [&]() { carrier.take_off(); });
	if (body != nullptr) {
		carrier.slow_guns(*body, 1.0);
	}
}

// ---- Settings ----------------------------------------------------------------------

void BulletHurtbox2D::on_setting_changed(bool gates) {
	GuardedScope2D scope(this, emit_guard);
	const bool new_maximum = hurtbox.max_health != max_health_seen;
	if (new_maximum) { // full health stays full
		const bool was_full = health >= max_health_seen;
		max_health_seen = hurtbox.max_health;
		health = was_full && !dead ? hurtbox.max_health : std::min(health, hurtbox.max_health);
	}
	tell_watchers();
	refresh_shape();
	refresh_preview();
	queue_warm_up();
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
	if (new_maximum) { // a health bar shows both numbers
		emit_guarded2d(this, emit_guard, "health_changed", health, hurtbox.max_health);
	}
}

#define PROPERTY_CLASS BulletHurtbox2D
#define PROPERTY_TABLE "combat/hurtbox_properties2d.inc"
#define PROPERTY_FIELD(name) hurtbox.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void BulletHurtbox2D::set_body_path(const NodePath &value) {
	if (assign_if_changed2d(hurtbox.body_path, value)) {
		guarded_user_call2d(this, emit_guard, [&]() { carrier.take_off(); });
		on_setting_changed(false);
	}
}

void BulletHurtbox2D::set_touch_statuses(const TypedArray<BulletStatus2D> &value) {
	GuardedScope2D scope(this, emit_guard);
	const TypedArray<BulletStatus2D> old = hurtbox.touch_statuses;
	hurtbox.touch_statuses = value;
	on_setting_changed(false);
}

void BulletHurtbox2D::set_start_statuses(const TypedArray<BulletStatus2D> &value) {
	GuardedScope2D scope(this, emit_guard);
	const TypedArray<BulletStatus2D> old = hurtbox.start_statuses;
	hurtbox.start_statuses = value;
	on_setting_changed(false);
}

void BulletHurtbox2D::set_immune_to(const PackedStringArray &value) {
	if (assign_if_changed2d(hurtbox.immune_to, value)) {
		on_setting_changed(false);
	}
}

void BulletHurtbox2D::set_death_explosion(const Ref<BulletExplosion2D> &value) {
	GuardedScope2D scope(this, emit_guard);
	const Ref<BulletExplosion2D> old = hurtbox.death_explosion;
	if (assign_if_changed2d(hurtbox.death_explosion, value)) {
		on_setting_changed(false);
	}
}

void BulletHurtbox2D::set_health_bar_size(const Vector2 &value) {
	if (!value.is_finite() || !(value.x > 0.0f) || !(value.y > 0.0f)) {
		reject_property2d<BulletHurtbox2D>("health_bar_size", "must be finite and > 0");
	} else if (assign_if_changed2d(hurtbox.health_bar_size, value)) {
		on_setting_changed(false);
	}
}

void BulletHurtbox2D::set_health_bar_offset(const Vector2 &value) {
	if (!value.is_finite()) {
		reject_property2d<BulletHurtbox2D>("health_bar_offset", "must be finite");
	} else if (assign_if_changed2d(hurtbox.health_bar_offset, value)) {
		on_setting_changed(false);
	}
}

void BulletHurtbox2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	if (!hurtbox.health_bar_enabled && name.begins_with("health_bar_") && name != "health_bar_enabled") {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // hidden, still saved
	}
}

PackedStringArray BulletHurtbox2D::_get_configuration_warnings() const {
	PackedStringArray warnings;
	warn_of_sub_thread2d(*this, warnings);
	if (hurtbox.hit_radius <= 0.0 && !has_shapes_of_its_own()) {
		warnings.push_back("hit_radius is 0 and there is no CollisionShape2D below: nothing can hit it.");
	}
	if (hurtbox.touch_damage > 0.0 && get_collision_mask() == 0) {
		warnings.push_back("touch_damage is set, but collision_mask is empty: choose the layers of whom it hurts by touching.");
	}
	if (hurtbox.touch_damage > 0.0 && !is_monitoring()) {
		warnings.push_back("touch_damage is set, but monitoring is off: it notices nobody.");
	}
	if (hurtbox.touched_without_damage && !(hurtbox.touch_damage > 0.0)) {
		if (get_collision_mask() == 0) {
			warnings.push_back("touched_without_damage is on, but collision_mask is empty: choose the layers of whom it notices.");
		}
		if (!is_monitoring()) {
			warnings.push_back("touched_without_damage is on, but monitoring is off: it notices nobody.");
		}
	}
	if (get_collision_layer() == 0) {
		warnings.push_back("collision_layer is empty: no bullet can hit it.");
	}
	if (!draws_itself()) {
		const Node *const suspects[] = { get_body(), get_parent() };
		for (const Node *node : suspects) {
			const CollisionObject2D *solid = Object::cast_to<CollisionObject2D>(node);
			if (solid != nullptr && Object::cast_to<BulletHurtbox2D>(node) == nullptr && (solid->get_collision_layer() & get_collision_layer()) != 0) {
				warnings.push_back(vformat("%s is on a collision layer of this hurtbox: it takes the bullets away before they hurt. Give %s other layers (its collision_layer).", solid->get_name(), solid->get_name()));
				break;
			}
		}
	}
	if (hurtbox.death_explosion.is_valid() && get_collision_mask() == 0) {
		const BulletExplosion2D::Settings &blast = hurtbox.death_explosion->read();
		const bool for_somebody = blast.damage > 0.0 || (has_valid_status2d(blast.statuses) && blast.bullet_response != BulletExplosion2D::BULLETS_GET_STATUSES);
		if (for_somebody && blast.collision_mask == 0) {
			warnings.push_back("death_explosion hurts nobody: choose whom it hits, in its own collision_mask or in the one of this hurtbox.");
		}
	}
	return warnings;
}

// ---- Who and where -----------------------------------------------------------------

Node *BulletHurtbox2D::get_body() const {
	BulletHurtbox2D *self = const_cast<BulletHurtbox2D *>(this);
	if (!draws_itself() && !hurtbox.body_path.is_empty() && is_inside_tree()) {
		if (Node *named = get_node_or_null(hurtbox.body_path)) {
			return named;
		}
	}
	if (draws_itself()) {
		return self;
	}
	Node *parent = get_parent();
	return Object::cast_to<CanvasItem>(parent) != nullptr ? parent : static_cast<Node *>(self);
}

void BulletHurtbox2D::collect_warm_up(std::vector<Ref<Resource>> &r_all) const {
	for (const TypedArray<BulletStatus2D> *list : { &hurtbox.touch_statuses, &hurtbox.start_statuses }) {
		for (int64_t i = 0; i < list->size(); ++i) {
			r_all.push_back((*list)[i]);
		}
	}
	if (hurtbox.death_explosion.is_valid()) {
		r_all.push_back(hurtbox.death_explosion);
	}
}

DrawnAs2D BulletHurtbox2D::body_drawn_as() const {
	const Node *body = get_body();
	if (const Polygon2D *polygon = Object::cast_to<Polygon2D>(body)) {
		return polygon->get_texture().is_valid() ? DrawnAs2D::TEXTURED_POLYGON : DrawnAs2D::POLYGON;
	}
	if (Object::cast_to<Line2D>(body) != nullptr) {
		return DrawnAs2D::BEAM;
	}
	return Object::cast_to<MeshInstance2D>(body) != nullptr ? DrawnAs2D::MESH : DrawnAs2D::SPRITE;
}

// Later in the frame: a level's factory may come into the tree after its mobs.
void BulletHurtbox2D::queue_warm_up() {
	if (warm_up_queued || !is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	std::vector<Ref<Resource>> all;
	collect_warm_up(all);
	const bool flash = shows_flash();
	const DrawnAs2D body = body_drawn_as();
	if (!all.empty() || flash || body != DrawnAs2D::SPRITE) {
		// Re-entry into the same wave usually brings nothing new. Consult the
		// current factory: a reset or a different world needs the gifts again.
		if (incarnation != 0 || all.empty()) {
			const BulletFactory2D *factory = get_bullet_factory();
			if (factory && (!flash || factory->warmed_flash[(size_t)body]) && (body == DrawnAs2D::SPRITE || factory->status_bodies.count(body)) && std::all_of(all.begin(), all.end(), [factory](const Ref<Resource> &gift) {
					return gift.is_null() || factory->warmed_gifts.count(gift->get_instance_id()) != 0;
				})) {
				return;
			}
		}
		warm_up_queued = true;
		callable_mp_safe(this, &BulletHurtbox2D::warm_up_gifts).call_deferred();
	}
}

void BulletHurtbox2D::warm_up_gifts() {
	warm_up_queued = false;
	BulletFactory2D *factory = is_queued_for_deletion() ? nullptr : get_bullet_factory();
	if (factory != nullptr) {
		std::vector<Ref<Resource>> all;
		collect_warm_up(all);
		const uint64_t id = (uint64_t)factory->get_instance_id();
		const MeshInstance2D *body = Object::cast_to<MeshInstance2D>(get_body());
		factory->warm_up_body(body_drawn_as(), body != nullptr ? body->get_mesh() : Ref<Mesh>(), shows_flash());
		factory = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(id)));
		if (factory != nullptr) {
			factory->warm_up_new(all); // user code: neither of us may be left
		}
	}
}

BulletFactory2D *BulletHurtbox2D::get_bullet_factory() const {
	return is_inside_tree() ? BulletFactory2D::find_for(*this, factory_id) : nullptr;
}

StatusSpot2D BulletHurtbox2D::status_spot() const {
	Node *body = get_body();
	StatusSpot2D spot = StatusCarrier2D::spot_of(*body);
	spot.at = get_global_position();
	return spot;
}

bool BulletHurtbox2D::has_shapes_of_its_own() const {
	for (int i = 0; i < get_child_count(); ++i) {
		const Node *child = get_child(i);
		if (Object::cast_to<CollisionShape2D>(child) != nullptr || Object::cast_to<CollisionPolygon2D>(child) != nullptr) {
			return true;
		}
	}
	return false;
}

// Its round hitbox: a shape without a node, in the way of nobody who adds
// CollisionShape2D children instead.
void BulletHurtbox2D::refresh_shape() {
	if (destroying) {
		return;
	}
	const bool wanted = hurtbox.hit_radius > 0.0 && !has_shapes_of_its_own();
	if (!wanted) {
		if (own_shape != UINT32_MAX) {
			remove_shape_owner(own_shape);
			own_shape = UINT32_MAX;
		}
		return;
	}
	if (circle.is_null()) {
		circle.instantiate();
	}
	circle->set_radius((real_t)hurtbox.hit_radius);
	if (own_shape == UINT32_MAX) {
		own_shape = create_shape_owner(this);
		shape_owner_add_shape(own_shape, circle);
	}
}

double BulletHurtbox2D::distance_from(const Vector2 &place, double reach, uint32_t layers, const RID &space, ShapeFootprint2D &scratch) const {
	if (dead) {
		return INFINITY;
	}
	const Transform2D stands = get_global_transform();
	if (!stands.is_finite()) {
		return INFINITY;
	}
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	const RID rid = get_rid();
	double away = INFINITY;
	if (own_shape != UINT32_MAX) {
		away = ShapeFootprint2D::circle_distance(stands, (double)(real_t)hurtbox.hit_radius, (double)place.x, (double)place.y);
	} else {
		const PackedInt32Array owners = const_cast<BulletHurtbox2D *>(this)->get_shape_owners();
		for (int64_t i = 0; i < owners.size(); ++i) {
			const uint32_t owner = (uint32_t)owners[i];
			if (is_shape_owner_disabled(owner)) {
				continue;
			}
			for (int k = 0; k < shape_owner_get_shape_count(owner); ++k) {
				scratch.read(server, rid, true, shape_owner_get_shape_index(owner, k), stands);
				away = std::min(away, scratch.distance_to(place.x, place.y));
			}
		}
	}
	// Asked last: most are too far away, and each question is a call into Godot.
	// (Another space: another world, or its processing is off.)
	const bool can_be_hit = away <= reach && (get_collision_layer() & layers) != 0 && is_monitorable() && !is_queued_for_deletion() && server->area_get_space(rid) == space;
	return can_be_hit ? away : INFINITY;
}

// ---- Health ------------------------------------------------------------------------

namespace {

uint64_t id_of(const Variant &source) {
	const Object *object = live_object2d(source);
	return object != nullptr ? (uint64_t)object->get_instance_id() : 0;
}

Variant object_of(uint64_t id) {
	Object *object = id != 0 ? ObjectDB::get_instance(ObjectID(id)) : nullptr;
	return object != nullptr ? Variant(object) : Variant();
}

} // namespace

void BulletHurtbox2D::change_health(double to) {
	to = std::clamp(to, 0.0, hurtbox.max_health);
	if (to != health) {
		health = to;
		tell_watchers();
		emit_guarded2d(this, emit_guard, "health_changed", health, hurtbox.max_health);
	}
}

void BulletHurtbox2D::set_health(double value) {
	if (!is_finite_real2d(value)) {
		reject_property2d<BulletHurtbox2D>("health", "must be a finite number");
		return;
	}
	GuardedScope2D scope(this, emit_guard);
	if (dead) {
		if (value > 0.0) {
			revive(value);
		}
		return;
	}
	change_health(value);
	if (health <= 0.0 && !dead) {
		die(0);
	}
}

void BulletHurtbox2D::make_invulnerable(double duration_sec) {
	if (!is_finite_real2d(duration_sec) || duration_sec < 0.0) {
		UtilityFunctions::push_error("BulletHurtbox2D.make_invulnerable: duration_sec must be a finite number >= 0, nothing changed.");
		return;
	}
	invulnerable_left = std::max(invulnerable_left, duration_sec);
}

double BulletHurtbox2D::get_damage_taken_now() const {
	const double base = hurtbox.damage_taken_scale;
	const double mod = carrier.stack.damage_taken_scale();
	if (!(base > 0.0) || !(mod > 0.0)) {
		return 0.0;
	}
	const double product = base * mod;
	return std::isfinite(product) ? product : std::numeric_limits<double>::max();
}

double BulletHurtbox2D::hurt(double amount, uint64_t source_id, bool is_hit) {
	if (dead || !(amount > 0.0) || (is_hit && invulnerable_left > 0.0)) {
		return 0.0;
	}
	const double scale = get_damage_taken_now();
	if (!(scale > 0.0)) {
		return 0.0;
	}
	const double raw = amount * scale;
	const double due = std::isfinite(raw) ? raw : std::numeric_limits<double>::max();
	if (!(due > 0.0)) {
		return 0.0;
	}
	const double took = std::min(due, health);
	unhurt_sec = 0.0;
	if (is_hit) {
		invulnerable_left = hurtbox.invulnerable_sec;
		flash_left = hurtbox.flash_sec;
	}
	on_hurt(took);
	change_health(health - due);
	emit_guarded2d(this, emit_guard, "damaged", took, object_of(source_id));
	if (health <= 0.0 && !dead) { // (a handler may have healed it)
		die(source_id);
	}
	return took;
}

void BulletHurtbox2D::set_hit_filter(const Callable &value) {
	GuardedScope2D scope(this, emit_guard);
	const Callable old = hit_filter; // the last holder of a script lets go at the end
	hit_filter = value;
	filter_said = false;
}

bool BulletHurtbox2D::gets_through(double &amount, uint64_t source_id) {
	if (dead || invulnerable_left > 0.0) {
		return false;
	}
	if (asking_filter || !hit_filter.is_valid()) { // (a hit from inside the filter just counts)
		return true;
	}
	const Callable filter = hit_filter; // it may be replaced from inside
	asking_filter = true;
	const Variant answer = filter.call(amount, object_of(source_id));
	asking_filter = false;
	if (dead || invulnerable_left > 0.0 || is_queued_for_deletion()) {
		return false;
	}
	const bool is_number = answer.get_type() == Variant::FLOAT || answer.get_type() == Variant::INT;
	const double left = is_number ? (double)answer : NAN;
	if (!std::isfinite(left)) {
		if (!filter_said) {
			filter_said = true;
			UtilityFunctions::push_error("BulletHurtbox2D: hit_filter must return a finite number (how much of the damage gets through), the hit counts in full.");
		}
		return true;
	}
	if (amount > 0.0 ? left <= 0.0 : left < 0.0) {
		emit_guarded2d(this, emit_guard, "blocked", amount, object_of(source_id));
		return false;
	}
	amount = left;
	return true;
}

double BulletHurtbox2D::take_damage(double amount, const Variant &source) {
	if (!is_finite_real2d(amount) || amount < 0.0) {
		UtilityFunctions::push_error("BulletHurtbox2D.take_damage: amount must be a finite number >= 0, nothing changed.");
		return 0.0;
	}
	GuardedScope2D scope(this, emit_guard);
	const uint64_t source_id = id_of(source);
	return amount > 0.0 && gets_through(amount, source_id) ? hurt(amount, source_id, true) : 0.0;
}

double BulletHurtbox2D::heal(double amount) {
	if (!is_finite_real2d(amount) || amount < 0.0) {
		UtilityFunctions::push_error("BulletHurtbox2D.heal: amount must be a finite number >= 0, nothing changed.");
		return 0.0;
	}
	if (dead) {
		return 0.0;
	}
	GuardedScope2D scope(this, emit_guard);
	const double to = std::min(health + amount, hurtbox.max_health);
	const double restored = to - health; // health_changed handlers may already deal the next hit
	change_health(to);
	return restored;
}

void BulletHurtbox2D::kill(const Variant &source) {
	if (dead) {
		return;
	}
	GuardedScope2D scope(this, emit_guard);
	change_health(0.0);
	if (health <= 0.0 && !dead) {
		die(id_of(source));
	}
}

void BulletHurtbox2D::die(uint64_t source_id) {
	dead = true;
	health = 0.0;
	drop_bar();
	tell_watchers();
	std::vector<Ref<BulletExplosion2D>> explosions;
	if (hurtbox.death_explosion.is_valid()) {
		explosions.push_back(hurtbox.death_explosion);
	}
	std::vector<ActiveStatus2D> had = carrier.stack.take_all();
	for (const ActiveStatus2D &one : had) {
		const Ref<BulletExplosion2D> explosion = one.status->read().death_explosion;
		if (!one.is_over && explosion.is_valid() && std::find(explosions.begin(), explosions.end(), explosion) == explosions.end()) {
			explosions.push_back(explosion);
		}
	}
	if (ending_now != nullptr) { // its last portion killed it: it still had it
		for (const Ref<BulletStatus2D> &status : *ending_now) {
			const Ref<BulletExplosion2D> explosion = status->read().death_explosion;
			if (explosion.is_valid() && std::find(explosions.begin(), explosions.end(), explosion) == explosions.end()) {
				explosions.push_back(explosion);
			}
		}
	}
	carrier.slow_guns(*get_body(), 1.0);
	on_died();
	emit_guarded2d(this, emit_guard, "died", object_of(source_id));
	if (!dead || !is_inside_tree()) {
		return; // revived, or taken away
	}
	for (const Ref<BulletExplosion2D> &explosion : explosions) {
		// One of its own hurts whom it touches, one of a status its neighbours.
		set_off(explosion, explosion == hurtbox.death_explosion ? get_collision_mask() : get_collision_layer(), source_id);
	}
	repaint();
	if (delay_death() && dead && goes_on()) {
		settle_monitorable_later();
		return;
	}
	finish_death();
}
void BulletHurtbox2D::finish_death() {
	Node *body = get_body();
	if (!goes_on() || !dead) {
		return;
	}
	const int mode = death_mode();
	// Visibility handlers may revive us or remove us before we hold the guns.
	hid_body = mode == DEATH_HIDE_BODY;
	switch (mode) {
		case DEATH_FREE_BODY:
			if (wave_id && body == this && get_parent() && get_parent()->get_instance_id() == wave_id) {
				// The wave polls on its next tick, outside this death (including
				// the last frame of a death clip). A script can still queue_free.
				death_finished = true;
			} else {
				body->queue_free();
			}
			break;
		case DEATH_HIDE_BODY: {
			const uint64_t id = get_instance_id();
			if (CanvasItem *item = Object::cast_to<CanvasItem>(body)) {
				item->set_visible(false);
			}
			if (user_code_freed2d(this, id)) {
				return;
			}
			if (hid_body && goes_on()) {
				carrier.slow_guns(*get_body(), 0.0);
			}
			[[fallthrough]];
		}
		default:
			settle_monitorable_later();
	}
}

// Bullets fly through what is dead. Not at once: the physics server may be
// handing out its hits.
void BulletHurtbox2D::settle_monitorable_later() {
	callable_mp_safe(this, &BulletHurtbox2D::settle_monitorable).call_deferred();
}

void BulletHurtbox2D::settle_monitorable() {
	if (dead == out_of_play) {
		return;
	}
	out_of_play = dead;
	guarded_user_call2d(this, emit_guard, [&]() {
		if (dead) {
			was_monitorable = is_monitorable();
			set_meta(WAS_MONITORABLE, was_monitorable);
			set_monitorable(false);
		} else {
			set_monitorable(was_monitorable);
			remove_meta(WAS_MONITORABLE);
		}
	});
}

void BulletHurtbox2D::revive(double p_health) {
	if (!is_finite_real2d(p_health)) {
		UtilityFunctions::push_error("BulletHurtbox2D.revive: health must be a finite number (0 or less = all of it), nothing changed.");
		return;
	}
	GuardedScope2D scope(this, emit_guard);
	const bool was_dead = dead;
	death_finished = false;
	dead = false;
	const bool was_hidden = hid_body;
	if (was_hidden) {
		hid_body = false;
		carrier.slow_guns(*get_body(), 1.0);
	}
	invulnerable_left = 0.0;
	unhurt_sec = 0.0;
	flash_left = 0.0;
	touched.clear();
	if (was_dead) {
		start_statuses_given = false; // a new life
		settle_monitorable_later();
		if (was_hidden || hurtbox.on_death == DEATH_HIDE_BODY) {
			if (CanvasItem *item = Object::cast_to<CanvasItem>(get_body())) {
				item->set_visible(true);
			}
		}
	}
	change_health(p_health > 0.0 ? p_health : hurtbox.max_health);
	if (was_dead) {
		on_revived();
		emit_guarded2d(this, emit_guard, "revived");
	}
}

void BulletHurtbox2D::set_off(const Ref<BulletExplosion2D> &explosion, uint32_t mask, uint64_t source_id) {
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr || explosion.is_null() || !get_global_position().is_finite()) {
		return;
	}
	ExplosionCall2D call;
	call.explosion = explosion;
	call.position = get_global_position();
	call.collision_mask = mask;
	call.source_id = source_id;
	call.spared_id = (uint64_t)get_instance_id();
	factory->set_off(call);
}

void BulletHurtbox2D::take_hit(double damage, const TypedArray<BulletStatus2D> &statuses, double strength, uint64_t source_id) {
	if (dead || invulnerable_left > 0.0) {
		return;
	}
	GuardedScope2D scope(this, emit_guard);
	const TypedArray<BulletStatus2D> held = statuses; // a handler may change them
	if ((damage > 0.0 || has_valid_status2d(held)) && !gets_through(damage, source_id)) {
		return;
	}
	for (int64_t i = 0; i < held.size() && !dead && goes_on(); ++i) {
		const Ref<BulletStatus2D> status = held[i];
		if (status.is_valid()) {
			give(status, -1.0, strength, source_id);
		}
	}
	if (!dead && !is_queued_for_deletion()) {
		hurt(damage, source_id, true);
	}
}

// ---- Statuses ----------------------------------------------------------------------

bool BulletHurtbox2D::give(const Ref<BulletStatus2D> &status, double duration_sec, double strength, uint64_t source_id) {
	const StringName name = status->read().status_name;
	if (dead || (!name.is_empty() && hurtbox.immune_to.has(String(name)))) {
		return false;
	}
	std::vector<Ref<BulletStatus2D>> ended;
	Ref<BulletStatus2D> replaced;
	const float seed = (float)CosmeticRng2D::randf();
	const bool started = carrier.stack.add(status, duration_sec, strength, source_id, seed, ended, replaced, false) == StatusStack2D::Added::STARTED;
	const uint64_t started_token = started ? carrier.stack.all().back().token : 0;
	if (started) {
		carrier.look_again();
	}
	announce_ended(ended);
	if (started && !dead && !is_queued_for_deletion() && carrier.stack.mark_announced(started_token)) {
		emit_guarded2d(this, emit_guard, "status_started", status);
	}
	return true;
}

void BulletHurtbox2D::announce_ended(const std::vector<Ref<BulletStatus2D>> &ended) {
	for (const Ref<BulletStatus2D> &status : ended) {
		emit_guarded2d(this, emit_guard, "status_ended", status);
	}
}

bool BulletHurtbox2D::add_status(const Ref<BulletStatus2D> &status, double duration_sec, double strength, const Variant &source) {
	if (status.is_null()) {
		UtilityFunctions::push_error("BulletHurtbox2D.add_status: status is null, nothing changed.");
		return false;
	}
	if (!is_finite_real2d(duration_sec) || !is_finite_real2d(strength) || strength < 0.0) {
		UtilityFunctions::push_error("BulletHurtbox2D.add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.");
		return false;
	}
	GuardedScope2D scope(this, emit_guard);
	return give(status, duration_sec, strength, id_of(source));
}

bool BulletHurtbox2D::clear_status(const StringName &status_name) {
	GuardedScope2D scope(this, emit_guard);
	std::vector<Ref<BulletStatus2D>> ended;
	const bool cleared = carrier.stack.end([&](const BulletStatus2D &status) { return status.read().status_name == status_name; }, ended);
	announce_ended(ended);
	return cleared;
}

void BulletHurtbox2D::clear_statuses() {
	GuardedScope2D scope(this, emit_guard);
	std::vector<Ref<BulletStatus2D>> ended;
	carrier.stack.end([](const BulletStatus2D &) { return true; }, ended);
	announce_ended(ended);
}

TypedArray<BulletStatus2D> BulletHurtbox2D::get_statuses() const {
	TypedArray<BulletStatus2D> all;
	for (const ActiveStatus2D &one : carrier.stack.all()) {
		if (!one.is_over) {
			all.push_back(one.status);
		}
	}
	return all;
}

double BulletHurtbox2D::get_status_time_left(const StringName &status_name) const {
	const ActiveStatus2D *one = carrier.stack.find(status_name);
	return one == nullptr ? 0.0 : (one->ends() ? one->lasts_sec - one->age_sec : -1.0);
}

int BulletHurtbox2D::get_status_stacks(const StringName &status_name) const {
	const ActiveStatus2D *one = carrier.stack.find(status_name);
	return one == nullptr ? 0 : one->stacks;
}

// ---- Every physics frame -----------------------------------------------------------

void BulletHurtbox2D::run_frame(double real_delta) {
	BulletFactory2D *factory = get_bullet_factory();
	double scale = hurtbox.time_scale;
	if (factory != nullptr) {
		if (factory->is_bullet_processing_paused()) {
			return;
		}
		scale *= factory->get_time_scale();
		if (factory->has_mask_time_scales()) {
			scale *= factory->mask_time_factor(get_collision_layer());
		}
	}
	const double delta = scale > 0 ? BulletFactory2D::capped_volley_delta(factory ? real_delta : std::min(real_delta, 0.5), scale) : 0.0;
	if (is_queued_for_deletion()) {
		return;
	}
	if (!(delta > 0.0)) {
		GuardedScope2D scope(this, emit_guard);
		repaint();
		if (goes_on()) {
			draw_bar();
		}
		return; // the bullet world stands still, and it with it
	}
	GuardedScope2D scope(this, emit_guard);
	if (!start_statuses_given) {
		start_statuses_given = true;
		const TypedArray<BulletStatus2D> all = hurtbox.start_statuses;
		for (int64_t i = 0; i < all.size() && goes_on(); ++i) {
			const Ref<BulletStatus2D> status = all[i];
			if (status.is_valid()) {
				give(status, -1.0, 1.0, (uint64_t)get_instance_id());
			}
		}
	}
	invulnerable_left = std::max(0.0, invulnerable_left - delta);
	flash_left = std::max(0.0, flash_left - delta);
	if (!dead) {
		unhurt_sec += delta;
		if (hurtbox.regeneration_per_sec > 0.0 && health < hurtbox.max_health && unhurt_sec >= hurtbox.regeneration_delay_sec) {
			change_health(health + hurtbox.regeneration_per_sec * delta);
		}
		if (!goes_on() || !run_statuses(delta) || !run_touch(delta)) {
			return;
		}
	} else if (hid_body) {
		carrier.slow_guns(*get_body(), 0.0); // (also those that came later)
	}
	if (!run_character(delta, delta * get_speed_scale()) || !goes_on()) {
		return;
	}
	repaint();
	if (is_inside_tree()) {
		draw_bar();
	}
}

bool BulletHurtbox2D::run_statuses(double delta) {
	if (!carrier.stack.is_empty()) {
		StatusStack2D::Tick tick;
		carrier.stack.advance(delta, tick);
		BulletFactory2D *factory = get_bullet_factory();
		if (!tick.thrown.empty() && factory != nullptr && (!StatusCarrier2D::throw_bursts(*factory, tick.thrown, status_spot()) || !goes_on())) {
			return goes_on();
		}
		for (const StatusStack2D::Damage &damage : tick.damage) {
			if (damage.amount > 0.0) {
				ending_now = &tick.ended;
				hurt(damage.amount, damage.source_id, false);
				ending_now = nullptr;
			} else {
				change_health(health - damage.amount);
			}
			if (!goes_on() || dead) {
				return goes_on();
			}
		}
		for (const Ref<BulletStatus2D> &status : tick.ended) {
			set_off(status->read().end_explosion, get_collision_layer(), (uint64_t)get_instance_id());
			if (!goes_on()) {
				return false;
			}
		}
		announce_ended(tick.ended);
	}
	if (goes_on()) {
		carrier.slow_guns(*get_body(), get_fire_rate_scale());
	}
	return goes_on();
}

// Hurts the hurtboxes that touch it, again after an interval, or only tells.
bool BulletHurtbox2D::run_touch(double delta) {
	if (!(hurtbox.touch_damage > 0.0 || hurtbox.touched_without_damage || has_valid_status2d(hurtbox.touch_statuses)) || !is_monitoring()) {
		touched.clear();
		return true;
	}
	for (Touched &one : touched) {
		one.wait_sec -= delta;
	}
	std::vector<uint64_t> now;
	const TypedArray<Area2D> areas = get_overlapping_areas();
	for (int64_t i = 0; i < areas.size(); ++i) {
		const BulletHurtbox2D *other = Object::cast_to<BulletHurtbox2D>(areas[i]);
		if (other != nullptr && !other->is_dead()) {
			now.push_back((uint64_t)other->get_instance_id());
		}
	}
	std::sort(now.begin(), now.end());
	touched.erase(std::remove_if(touched.begin(), touched.end(), [&](const Touched &one) { return one.wait_sec <= 0.0 && !std::binary_search(now.begin(), now.end(), one.id); }), touched.end());
	for (const uint64_t id : now) {
		auto known = std::find_if(touched.begin(), touched.end(), [&](const Touched &one) { return one.id == id; });
		BulletHurtbox2D *other = Object::cast_to<BulletHurtbox2D>(ObjectDB::get_instance(ObjectID(id)));
		if (hit_target_gone2d(other)) {
			continue;
		}
		if (known == touched.end()) {
			touched.push_back({ id, hurtbox.touch_interval_sec, other->incarnation });
		} else if (known->incarnation != other->incarnation) {
			*known = { id, hurtbox.touch_interval_sec, other->incarnation };
		} else if (known->wait_sec > PERIODIC_EPSILON2D) {
			continue;
		} else {
			known->wait_sec = next_periodic_wait2d(known->wait_sec, hurtbox.touch_interval_sec);
		}
		emit_guarded2d(this, emit_guard, "touched", Variant(other));
		other = Object::cast_to<BulletHurtbox2D>(ObjectDB::get_instance(ObjectID(id)));
		if (!goes_on() || dead) {
			return goes_on();
		}
		if (!hit_target_gone2d(other)) {
			other->take_hit(hurtbox.touch_damage, hurtbox.touch_statuses, 1.0, (uint64_t)get_instance_id());
		}
		if (!goes_on() || dead) {
			return goes_on();
		}
	}
	return true;
}

// ---- What is seen of it ------------------------------------------------------------

void BulletHurtbox2D::repaint() {
	Color flash = hurtbox.flash_color;
	flash.a *= flash_left > 0.0 && hurtbox.flash_sec > 0.0 ? (float)std::min(1.0, flash_left / hurtbox.flash_sec) : 0.0f;
	Node *body = get_body();
	carrier.paint(*body, flash);
}

void BulletHurtbox2D::drop_bar() {
	if (bar.is_valid()) {
		RenderingServer::get_singleton()->free_rid(bar);
		bar = RID();
	}
}

void BulletHurtbox2D::draw_bar() {
	const bool wanted = hurtbox.health_bar_enabled && !dead && (hurtbox.health_bar_when_full || health < hurtbox.max_health);
	if (!wanted) {
		drop_bar();
		return;
	}
	RenderingServer *server = RenderingServer::get_singleton();
	const bool is_new = !bar.is_valid();
	if (is_new) {
		bar = server->canvas_item_create();
		server->canvas_item_set_parent(bar, get_canvas_item());
		server->canvas_item_set_z_index(bar, 1);
	}
	// Upright above it, however it turns.
	const Transform2D stands = get_global_transform();
	const double turn = stands.determinant() != (real_t)0.0 ? 1.0 : 0.0;
	Transform2D basis = stands;
	basis.set_origin(Vector2());
	const Transform2D upright = turn != 0.0 ? basis.affine_inverse() : Transform2D();
	const Vector2 size = hurtbox.health_bar_size;
	server->canvas_item_set_transform(bar, upright * Transform2D(0.0, hurtbox.health_bar_offset - size * (real_t)0.5));
	if (is_new) {
		server->canvas_item_reset_physics_interpolation(bar);
	}
	server->canvas_item_clear(bar);
	server->canvas_item_add_rect(bar, Rect2(Vector2(-1, -1), size + Vector2(2, 2)), hurtbox.health_bar_back_color);
	const real_t full = (real_t)std::clamp(health / hurtbox.max_health, 0.0, 1.0);
	server->canvas_item_add_rect(bar, Rect2(Vector2(), Vector2(size.x * full, size.y)), hurtbox.health_bar_color);
}

NODE_PREVIEW_ACCESSORS2D(BulletHurtbox2D)

void BulletHurtbox2D::refresh_preview() {
	if (destroying || !is_inside_tree()) {
		return;
	}
	if (own_shape == UINT32_MAX) {
		preview.item.hide(); // its CollisionShape2D children draw themselves
		return;
	}
	if (!preview.begin(*this)) {
		return;
	}
	const Transform2D at = get_global_transform();
	PackedVector2Array points;
	for (int k = 0; k <= 32; ++k) {
		const double angle = Math::TAU * (k % 32) / 32;
		points.push_back(at.xform(Vector2((real_t)(std::cos(angle) * hurtbox.hit_radius), (real_t)(std::sin(angle) * hurtbox.hit_radius))));
		if (!points[k].is_finite()) {
			return; // the renderer gets no broken point
		}
	}
	RenderingServer::get_singleton()->canvas_item_add_polyline(preview.item.item, points, PackedColorArray({ preview.color }), 1.5);
}

Dictionary BulletHurtbox2D::debug_get_preview() const {
	Dictionary info;
	info["alive"] = preview.item.valid();
	info["visible"] = preview.item.shown;
	info["radius"] = own_shape != UINT32_MAX ? hurtbox.hit_radius : 0.0;
	info["draws"] = preview.item.draws;
	return info;
}

Array BulletHurtbox2D::debug_get_paint() const {
	return PaintedPictures2D::describe(carrier.get_painter());
}

Dictionary BulletHurtbox2D::debug_get_health_bar() const {
	Dictionary info;
	info["drawn"] = bar.is_valid();
	info["full"] = std::clamp(health / hurtbox.max_health, 0.0, 1.0);
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletHurtbox2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	NODE_PREVIEW_BINDS2D(BulletHurtbox2D);

	ClassDB::bind_method(D_METHOD("get_health"), &BulletHurtbox2D::get_health);
	ClassDB::bind_method(D_METHOD("set_health", "value"), &BulletHurtbox2D::set_health);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "health", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_health", "get_health");
	ClassDB::bind_method(D_METHOD("get_hit_filter"), &BulletHurtbox2D::get_hit_filter);
	ClassDB::bind_method(D_METHOD("set_hit_filter", "value"), &BulletHurtbox2D::set_hit_filter);
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "hit_filter", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_hit_filter", "get_hit_filter");
	ClassDB::bind_method(D_METHOD("is_dead"), &BulletHurtbox2D::is_dead);
	ClassDB::bind_method(D_METHOD("is_invulnerable"), &BulletHurtbox2D::is_invulnerable);
	ClassDB::bind_method(D_METHOD("make_invulnerable", "duration_sec"), &BulletHurtbox2D::make_invulnerable);
	ClassDB::bind_method(D_METHOD("take_damage", "amount", "source"), &BulletHurtbox2D::take_damage, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("heal", "amount"), &BulletHurtbox2D::heal);
	ClassDB::bind_method(D_METHOD("kill", "source"), &BulletHurtbox2D::kill, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("revive", "health"), &BulletHurtbox2D::revive, DEFVAL(0.0));

	ClassDB::bind_method(D_METHOD("add_status", "status", "duration_sec", "strength", "source"), &BulletHurtbox2D::add_status, DEFVAL(-1.0), DEFVAL(1.0), DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("clear_status", "status_name"), &BulletHurtbox2D::clear_status);
	ClassDB::bind_method(D_METHOD("clear_statuses"), &BulletHurtbox2D::clear_statuses);
	ClassDB::bind_method(D_METHOD("has_status", "status_name"), &BulletHurtbox2D::has_status);
	ClassDB::bind_method(D_METHOD("get_statuses"), &BulletHurtbox2D::get_statuses);
	ClassDB::bind_method(D_METHOD("get_status_time_left", "status_name"), &BulletHurtbox2D::get_status_time_left);
	ClassDB::bind_method(D_METHOD("get_status_stacks", "status_name"), &BulletHurtbox2D::get_status_stacks);
	ClassDB::bind_method(D_METHOD("get_speed_scale"), &BulletHurtbox2D::get_speed_scale);
	ClassDB::bind_method(D_METHOD("get_fire_rate_scale"), &BulletHurtbox2D::get_fire_rate_scale);
	ClassDB::bind_method(D_METHOD("get_damage_taken_now"), &BulletHurtbox2D::get_damage_taken_now);

	ClassDB::bind_method(D_METHOD("get_body"), &BulletHurtbox2D::get_body);
	ClassDB::bind_method(D_METHOD("get_bullet_factory"), &BulletHurtbox2D::get_bullet_factory);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletHurtbox2D::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_preview"), &BulletHurtbox2D::debug_get_preview);
	ClassDB::bind_method(D_METHOD("debug_get_health_bar"), &BulletHurtbox2D::debug_get_health_bar);
	ClassDB::bind_method(D_METHOD("debug_get_painted_count"), &BulletHurtbox2D::debug_get_painted_count);
	ClassDB::bind_method(D_METHOD("debug_get_paint"), &BulletHurtbox2D::debug_get_paint);

	const PropertyInfo source(Variant::OBJECT, "source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Object");
	const PropertyInfo status(Variant::OBJECT, "status", PROPERTY_HINT_RESOURCE_TYPE, "BulletStatus2D");
	ADD_SIGNAL(MethodInfo("damaged", PropertyInfo(Variant::FLOAT, "amount"), source));
	ADD_SIGNAL(MethodInfo("blocked", PropertyInfo(Variant::FLOAT, "amount"), source));
	ADD_SIGNAL(MethodInfo("health_changed", PropertyInfo(Variant::FLOAT, "health"), PropertyInfo(Variant::FLOAT, "max_health")));
	ADD_SIGNAL(MethodInfo("died", source));
	ADD_SIGNAL(MethodInfo("revived"));
	ADD_SIGNAL(MethodInfo("status_started", status));
	ADD_SIGNAL(MethodInfo("status_ended", status));
	ADD_SIGNAL(MethodInfo("touched", PropertyInfo(Variant::OBJECT, "other", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "BulletHurtbox2D")));

	BIND_ENUM_CONSTANT(DEATH_NOTHING);
	BIND_ENUM_CONSTANT(DEATH_FREE_BODY);
	BIND_ENUM_CONSTANT(DEATH_HIDE_BODY);
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
