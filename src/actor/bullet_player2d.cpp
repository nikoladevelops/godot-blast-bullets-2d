#include "actor/bullet_player2d.hpp"
#include "core/ask_space2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/property_table2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "turret/turret_math2d.hpp"
#include <algorithm>
#include <cmath>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <limits>

#define TARGET_CLASS BulletPlayer2D
#include "targets/target_search2d.inc"
#undef TARGET_CLASS

namespace BlastBullets2D {
#define PROPERTY_CLASS BulletPlayer2D
#define PROPERTY_TABLE "actor/player_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
void BulletPlayer2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
#include "targets/target_binds2d.inc"
	BIND_ENUM_CONSTANT(MOVE_EIGHT_WAY);
	BIND_ENUM_CONSTANT(MOVE_MOUSE_FOLLOW);
	BIND_ENUM_CONSTANT(MOVE_NONE);
	BIND_ENUM_CONSTANT(AIM_MOVEMENT);
	BIND_ENUM_CONSTANT(AIM_MOUSE);
	BIND_ENUM_CONSTANT(AIM_FIXED);
	BIND_ENUM_CONSTANT(AIM_NEAREST_TARGET);
	BIND_ENUM_CONSTANT(FIRE_HELD);
	BIND_ENUM_CONSTANT(FIRE_ALWAYS);
	BIND_ENUM_CONSTANT(FIRE_TOGGLE);
	BIND_ENUM_CONSTANT(RESPAWN_WHERE_IT_DIED);
	BIND_ENUM_CONSTANT(RESPAWN_START);

	ClassDB::bind_method(D_METHOD("get_target"), &BulletPlayer2D::get_target);
	ADD_SIGNAL(MethodInfo("life_lost", PropertyInfo(Variant::INT, "left")));
	ADD_SIGNAL(MethodInfo("respawned"));
	ADD_SIGNAL(MethodInfo("game_over"));
}
BulletPlayer2D::BulletPlayer2D() {
	set_collision_layer(2);
	set_guns_hit_layers(1);
	hurtbox.on_death = DEATH_HIDE_BODY;
	hurtbox.invulnerable_sec = 1;
	settings.keep_target = false;
}
double BulletPlayer2D::target_random() { return UtilityFunctions::randf(); }
BulletFactory2D *BulletPlayer2D::sight_factory() const { return get_bullet_factory(); }
void BulletPlayer2D::on_setting_changed(bool gates) {
	GuardedScope2D scope(this, emit_guard);
	search_left = 0;
	BulletCharacter2D::on_setting_changed(gates);
}

void BulletPlayer2D::_validate_property(PropertyInfo &property) const {
	const String n = property.name;
	if ((!settings.stays_on_screen && n == "screen_margin") || (settings.move_mode == MOVE_NONE && (n == "speed" || n == "focus_speed" || n == "acceleration")) || (settings.aim != AIM_NEAREST_TARGET && (n == "target_source" || n == "target_group" || n == "filter_group" || n == "target_path" || n == "pick" || n == "keep_target" || n == "pick_property" || n == "min_range" || n == "max_range" || n == "wall_mask" || n == "search_interval_sec"))) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
	const bool group = settings.target_source == SOURCE_NODE_GROUP;
	if ((!group && (n == "target_group" || n == "filter_group" || n == "pick" || n == "keep_target")) ||
			(n == "pick_property" && (!group || (settings.pick != PICK_LOWEST_VALUE && settings.pick != PICK_HIGHEST_VALUE))) ||
			(n == "target_path" && settings.target_source != SOURCE_NODE_PATH)) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void BulletPlayer2D::_notification(int what) {
	if (what == NOTIFICATION_ENTER_TREE) {
		++searchers_in_tree;
		search_left = 0;
		if (!started) {
			start = last_position = get_global_position();
			started = true;
		}
	} else if (what == NOTIFICATION_EXIT_TREE) {
		if (--searchers_in_tree <= 0) {
			std::vector<RollCall>().swap(roll_calls);
		}
		drop();
		firing = false;
	}
}

PackedStringArray BulletPlayer2D::_get_configuration_warnings() const {
	auto out = BulletHurtbox2D::_get_configuration_warnings();
	auto *map = InputMap::get_singleton();
	for (const StringName &action : { settings.action_left, settings.action_right, settings.action_up, settings.action_down, settings.action_focus, settings.action_fire }) {
		if (!action.is_empty() && !map->has_action(action)) {
			out.push_back(String("Add the action '") + action + "' to the Input Map or choose another action.");
		}
	}
	return out;
}

Variant BulletPlayer2D::gun_target() const {
	if (settings.aim == AIM_MOUSE && is_inside_tree()) {
		return get_global_mouse_position();
	}
	Mark now = target;
	if (settings.aim != AIM_NEAREST_TARGET || !is_inside_tree() || !find(now)) {
		return Variant();
	}
	return now.id ? Variant(get_target()) : Variant(now.at);
}

Vector2 BulletPlayer2D::clamp_to_screen(Vector2 pos) const {
	const Transform2D canvas = get_canvas_transform();
	if (!settings.stays_on_screen || !canvas.determinant()) {
		return pos;
	}
	const Rect2 rect = get_viewport_rect();
	const Vector2 margin = Vector2(settings.screen_margin, settings.screen_margin).min(rect.size * 0.5f);
	const Vector2 pixel = canvas.xform(pos);
	const Vector2 clamped = pixel.clamp(rect.position + margin, rect.get_end() - margin);
	return clamped == pixel ? pos : canvas.affine_inverse().xform(clamped);
}

void BulletPlayer2D::read_controls(double delta) {
	auto *input = Input::get_singleton();
	auto *map = InputMap::get_singleton();
	auto strength = [&](const StringName &action, Key key) {
		if (settings.use_default_keys && input->is_physical_key_pressed(key)) {
			return 1.0f;
		}
		return !action.is_empty() && map->has_action(action) ? input->get_action_strength(action) : 0.0f;
	};
	const bool down = strength(settings.action_fire, KEY_SPACE) > 0 || (settings.use_default_keys && input->is_mouse_button_pressed(MOUSE_BUTTON_LEFT));
	if (settings.fire_mode == FIRE_TOGGLE && down && !pressed) {
		toggled = !toggled;
	}
	pressed = down;
	firing = settings.fire_mode == FIRE_TOGGLE ? toggled : down;
	const uint64_t id = get_instance_id();
	const Vector2 here = get_global_position();
	Vector2 pos = here;
	if (settings.move_mode != MOVE_NONE) {
		const double speed = strength(settings.action_focus, KEY_SHIFT) > 0 ? settings.focus_speed : settings.speed;
		Vector2 desired;
		if (settings.move_mode == MOVE_MOUSE_FOLLOW) {
			desired = ((get_global_mouse_position() - here) / (real_t)delta).limit_length((real_t)speed);
		} else {
			const Vector2 axis(strength(settings.action_right, KEY_D) - strength(settings.action_left, KEY_A), strength(settings.action_down, KEY_S) - strength(settings.action_up, KEY_W));
			desired = axis.limit_length() * (real_t)speed;
		}
		velocity = settings.acceleration > 0 ? velocity.move_toward(desired, (real_t)(settings.acceleration * delta)) : desired;
		pos += velocity * (real_t)delta;
	} else {
		velocity = Vector2();
	}
	pos = clamp_to_screen(pos);
	if (pos != here && pos.is_finite()) {
		set_global_position(pos);
	}
	if (user_code_freed2d(this, id) || !goes_on() || dead) {
		return;
	}
	Vector2 at = pos;
	if (settings.aim == AIM_MOVEMENT) {
		at += pos - last_position;
	} else if (settings.aim == AIM_MOUSE) {
		at = get_global_mouse_position();
	} else if (settings.aim == AIM_NEAREST_TARGET && target.found) {
		at = target.at;
	}
	last_position = pos;
	double angle = 0;
	if (local_angle_to(at, angle)) {
		const double turn = std::remainder(angle - angle_now(), Math::TAU);
		if (turn != 0) {
			set_rotation((real_t)(angle_now() + turn));
		}
	}
}

void BulletPlayer2D::on_died() {
	firing = toggled = false;
	velocity = Vector2();
	drop();
	blink_hidden = false;
	queue_redraw();
	const int left = std::max(0, settings.lives - ++lost);
	waiting = left > 0;
	wait = settings.respawn_sec;
	emit_guarded2d(this, emit_guard, "life_lost", left);
	if (!left && dead && goes_on()) {
		emit_guarded2d(this, emit_guard, "game_over");
	}
}
void BulletPlayer2D::on_revived() {
	waiting = false;
	if (lost >= settings.lives) {
		lost = 0;
	}
	make_invulnerable(hurtbox.invulnerable_sec);
	search_left = blink_time = 0;
	if (is_inside_tree()) {
		last_position = get_global_position();
		reset_physics_interpolation();
	}
}
bool BulletPlayer2D::run_character(double delta, double slowed) {
	if (dead) {
		if (!waiting || (wait -= delta) > 1e-10) {
			return true;
		}
		waiting = false;
		const uint64_t id = get_instance_id();
		if (settings.clears_bullets_on_respawn) {
			if (auto *factory = get_bullet_factory()) {
				factory->clear_active_bullets({}, get_collision_layer());
			}
			if (user_code_freed2d(this, id) || !goes_on() || !dead) {
				return false;
			}
		}
		if (settings.respawn_place == RESPAWN_START) {
			set_global_position(start);
		}
		if (user_code_freed2d(this, id) || !goes_on() || !dead) {
			return false;
		}
		revive(0);
		if (goes_on() && !dead) {
			emit_guarded2d(this, emit_guard, "respawned");
		}
		return goes_on();
	}
	BulletCharacter2D::run_character(delta, slowed);
	blink_time = is_invulnerable() ? blink_time + delta : 0;
	// No last blink that the end would cut short: gone for a single frame looks like a fault.
	const bool hide = settings.blink && std::fmod(blink_time, 0.16) >= 0.08 && (blink_hidden || get_invulnerable_left() >= 0.08);
	if (hide != blink_hidden) {
		blink_hidden = hide;
		queue_redraw();
	}
	if (!(slowed > 0)) {
		return true;
	}
	if (settings.aim == AIM_NEAREST_TARGET && (!track_target(slowed) || dead || !goes_on())) {
		return false;
	}
	const uint64_t id = get_instance_id();
	read_controls(slowed);
	return !user_code_freed2d(this, id) && goes_on();
}
} // namespace BlastBullets2D
