#include "actor/bullet_actor2d.hpp"
#include "core/ask_space2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/property_table2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "turret/turret_math2d.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <limits>
#include <utility>

#define TARGET_CLASS BulletActor2D
#include "targets/target_search2d.inc"
#undef TARGET_CLASS

namespace BlastBullets2D {
#define PROPERTY_CLASS BulletActor2D
#define PROPERTY_TABLE "actor/actor_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
void BulletActor2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
#include "targets/target_binds2d.inc"
	BIND_ENUM_CONSTANT(FACING_MOVEMENT);
	BIND_ENUM_CONSTANT(FACING_TARGET);
	BIND_ENUM_CONSTANT(FACING_NONE);
	ClassDB::bind_method(D_METHOD("change_state", "name"), &BulletActor2D::change_state);
	ClassDB::bind_method(D_METHOD("get_state"), &BulletActor2D::get_state);
	ClassDB::bind_method(D_METHOD("get_state_time"), &BulletActor2D::get_state_time);
	ClassDB::bind_method(D_METHOD("get_target"), &BulletActor2D::get_target);
	ADD_SIGNAL(MethodInfo("state_changed", PropertyInfo(Variant::STRING_NAME, "from"), PropertyInfo(Variant::STRING_NAME, "to")));
	ADD_SIGNAL(MethodInfo("state_finished", PropertyInfo(Variant::STRING_NAME, "name")));
}

BulletActor2D::BulletActor2D() {
	rng.instantiate();
	rng->randomize();
}

PackedStringArray BulletActor2D::_get_configuration_warnings() const {
	auto out = BulletHurtbox2D::_get_configuration_warnings();
	if (!has_clip(settings.hurt_animation) || !has_clip(settings.death_animation)) {
		out.push_back("Choose hurt_animation and death_animation names from sprite_frames.");
	}
	return out;
}

Variant BulletActor2D::gun_target() const {
	Mark now = target;
	if (!is_inside_tree() || !find(now)) {
		return Variant();
	}
	return now.id ? Variant(get_target()) : Variant(now.at);
}

void BulletActor2D::set_seed(int64_t value) {
	if (!assign_if_changed2d(settings.seed, value)) {
		return;
	}
	if (value) {
		rng->set_seed((uint64_t)value);
	} else {
		rng->randomize();
	}
}

double BulletActor2D::target_random() { return rng->randf(); }
BulletFactory2D *BulletActor2D::sight_factory() const { return get_bullet_factory(); }
void BulletActor2D::on_setting_changed(bool gates) {
	GuardedScope2D scope(this, emit_guard);
	search_left = 0;
	BulletCharacter2D::on_setting_changed(gates);
}

void BulletActor2D::_validate_property(PropertyInfo &property) const {
	const String n = property.name;
	const bool group = settings.target_source == SOURCE_NODE_GROUP;
	if ((!group && (n == "target_group" || n == "filter_group" || n == "pick" || n == "keep_target")) ||
			(n == "pick_property" && (!group || (settings.pick != PICK_LOWEST_VALUE && settings.pick != PICK_HIGHEST_VALUE))) ||
			(n == "target_path" && settings.target_source != SOURCE_NODE_PATH)) {
		property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

void BulletActor2D::_notification(int what) {
	if (what == NOTIFICATION_ENTER_TREE) {
		++searchers_in_tree;
		search_left = 0;
		if (!started) {
			start = get_global_position();
			started = true;
		}
	} else if (what == NOTIFICATION_EXIT_TREE) {
		if (--searchers_in_tree <= 0) {
			std::vector<RollCall>().swap(roll_calls);
		}
		drop();
		++revision;
	} else if (what == NOTIFICATION_CHILD_ORDER_CHANGED) {
		note_state_marks_changed();
	}
}

void BulletActor2D::collect_warm_up(std::vector<Ref<Resource>> &r_all) const {
	BulletCharacter2D::collect_warm_up(r_all);
	for (int i = 0, n = get_child_count(); i < n; ++i) {
		if (const ActorState2D *s = state_at(i)) {
			if (s->get_entry_status().is_valid()) {
				r_all.push_back(s->get_entry_status());
			}
			if (s->get_entry_explosion().is_valid()) {
				r_all.push_back(s->get_entry_explosion());
			}
		}
	}
}

void BulletActor2D::note_state_changed() {
	note_state_marks_changed();
	if (!destroying) {
		queue_warm_up();
	}
}

void BulletActor2D::note_state_marks_changed() {
	if (destroying) {
		return;
	}
	uint64_t hash = 14695981039346656037ULL;
	for (int i = 0, n = get_child_count(); i < n; ++i) {
		const ActorState2D *s = state_at(i);
		const double at = s ? s->get_begins_at_once_below_health() : 0.0;
		if (at > 0.0 && at < 1.0) {
			uint64_t bits = 0;
			std::memcpy(&bits, &at, sizeof(bits));
			hash = (hash ^ bits) * 1099511628211ULL;
		}
	}
	if (hash != phase_marks_hash) {
		phase_marks_hash = hash;
		tell_watchers();
	}
}

void BulletActor2D::reset_life() {
	++life;
	++revision;
	active = shots = hits = 0;
	label = StringName();
	time = clock = search_left = 0;
	drop();
}

void BulletActor2D::on_revived() {
	dying = false;
	play_state();
	reset_life();
	if (settings.seed) {
		rng->set_seed((uint64_t)settings.seed);
	}
	if (is_inside_tree()) {
		reset_physics_interpolation();
	}
}

ActorState2D *BulletActor2D::state_at(int i) const {
	auto *s = Object::cast_to<ActorState2D>(get_child(i));
	return s && !s->is_queued_for_deletion() ? s : nullptr;
}

ActorState2D *BulletActor2D::current() const {
	auto *s = active ? Object::cast_to<ActorState2D>(ObjectDB::get_instance(ObjectID(active))) : nullptr;
	return s && !s->is_queued_for_deletion() && s->get_parent() == this ? s : nullptr;
}

ActorState2D *BulletActor2D::named(const StringName &name) const {
	for (int i = 0; i < get_child_count(); ++i) {
		auto *s = state_at(i);
		if (s && s->get_name() == name) {
			return s;
		}
	}
	return nullptr;
}

StringName BulletActor2D::get_state() const {
	auto *s = current();
	return s ? s->get_name() : StringName();
}

bool BulletActor2D::holds_gun(uint64_t state_id) const {
	if (dead || is_queued_for_deletion() || !can_process()) {
		return true;
	}
	if (!state_id) {
		return false;
	}
	auto *s = current();
	if (!s || active != state_id || !s->can_process()) {
		return true;
	}
	// The transition runs in physics. A second due gun may process before then.
	if (s->cfg.ends_after_shots && shots >= (uint64_t)s->cfg.ends_after_shots) {
		return true;
	}
	return (s->cfg.guns_wait_for_windup && s->cfg.move == ActorState2D::MOVE_DASH && time < dash_from + s->cfg.windup_sec);
}

bool BulletActor2D::eligible(ActorState2D &s) {
	if (s.owner_id != get_instance_id() || s.life != life) {
		s.owner_id = get_instance_id();
		s.life = life;
		s.times = 0;
		s.ready_at = 0;
		s.interrupted = false;
	}
	const auto &c = s.cfg;
	if (!s.can_process() || clock < s.ready_at || (c.max_times && s.times >= (uint64_t)c.max_times) || (c.below_health < 1 && health >= hurtbox.max_health * c.below_health)) {
		return false;
	}
	if (c.target_within > 0 || c.target_beyond > 0) {
		if (!target.found) {
			return false;
		}
		const double d = target.at.distance_to(get_global_position());
		if ((c.target_within > 0 && d > c.target_within) || d < c.target_beyond) {
			return false;
		}
	}
	return true;
}

ActorState2D *BulletActor2D::choose(ActorState2D *from) {
	const int count = get_child_count();
	int first = 0;
	if (from && from->cfg.next == ActorState2D::NEXT_NAMED) {
		auto *s = named(from->cfg.next_state);
		if (s && eligible(*s)) {
			return s;
		}
	} else if (from && from->cfg.next == ActorState2D::NEXT_RANDOM) {
		// Weighted reservoir, in tree order, without building a list.
		double total = 0;
		ActorState2D *pick = nullptr;
		for (int i = 0; i < count; ++i) {
			auto *s = state_at(i);
			if (!s || !eligible(*s) || s->cfg.weight <= 0) {
				continue;
			}
			total += s->cfg.weight;
			if (!pick || target_random() * total < s->cfg.weight) {
				pick = s;
			}
		}
		if (pick) {
			return pick;
		}
	} else if (from) {
		first = from->get_index() + 1;
	}
	for (int i = 0; i < count; ++i) {
		auto *s = state_at((first + i) % count);
		if (s && eligible(*s)) {
			return s;
		}
	}
	return nullptr;
}

ActorState2D *BulletActor2D::interrupt(ActorState2D *from) {
	ActorState2D *winner = nullptr;
	const uint64_t count = hits;
	hits = 0;
	for (int i = 0, n = get_child_count(); i < n; ++i) {
		auto *s = state_at(i);
		if (!s || s == from) {
			continue;
		}
		const auto &c = s->cfg;
		if ((!count || !c.begins_on_hit_chance) && !c.begins_at_once_below_health) {
			continue;
		}
		if ((from && c.priority < from->cfg.priority) || (winner && c.priority <= winner->cfg.priority) || !eligible(*s)) {
			continue;
		}
		const bool phase = !s->interrupted && health < hurtbox.max_health * c.begins_at_once_below_health;
		// Equivalent to at least one successful roll among the hits since the last tick.
		const double chance = count && c.begins_on_hit_chance ? 1.0 - std::pow(1.0 - c.begins_on_hit_chance, (double)count) : 0;
		if (phase || chance >= 1 || (chance > 0 && target_random() < chance)) {
			winner = s;
		}
	}
	return winner;
}
// End first. A nested change_state, death, or tree exit owns the result.
// No state pointer survives either signal.
bool BulletActor2D::enter(ActorState2D *state) {
	const uint64_t id = get_instance_id();
	const uint64_t token = ++revision;
	const double late = std::exchange(rest, 0.0);
	auto *old = current();
	const StringName previous = old ? old->get_name() : label;
	const uint64_t next_id = state ? state->get_instance_id() : 0;
	if (old) {
		old->ready_at = clock - late + old->cfg.cooldown_sec;
	}
	if (active) {
		active = 0;
		time = 0;
		label = StringName();
		emit_guarded2d(this, emit_guard, "state_finished", previous);
		if (user_code_freed2d(this, id) || !goes_on() || revision != token || dead) {
			return false;
		}
	}
	// Both transition signals can move or remove the target. Re-read it before
	// locking a dash and again before this tick's movement.
	if (target.found && !find(target)) {
		drop();
		search_left = 0;
	}
	active = next_id;
	state = current();
	if (!state) {
		play_state();
		active = 0;
		label = StringName();
	} else {
		eligible(*state);
		const auto &c = state->cfg;
		++state->times;
		if (health < hurtbox.max_health * c.begins_at_once_below_health) {
			state->interrupted = true;
		}
		label = state->get_name();
		limit = c.duration_sec;
		if (limit > 0 && c.duration_random > 0) {
			limit += target_random() * c.duration_random;
		}
		wait = offset = 0;
		time = late;
		shots = curve_id = 0;
		if (!route.is_empty()) {
			route.clear();
		}
		route_target = 0;
		// Low-discrepancy phases avoid a burst when a wave enters together.
		static uint32_t phase = 0;
		if (c.move == ActorState2D::MOVE_NAVIGATE) {
			phase += 2654435769u;
			repath_left = c.repath_sec * (double)phase / 4294967296.0;
		}
		point = 0;
		had_target = target.found;
		has_destination = false;
		dash_from = 0;
		if (c.move == ActorState2D::MOVE_DASH && target.found) {
			lock_dash(c.distance);
		}
	}
	if (state) {
		const auto &c = state->cfg;
		play_state(c.animation, c.transition_animation, c.blend_sec, c.animation_speed_scale);
		if (c.entry_status.is_valid() || c.entry_explosion.is_valid() || c.entry_sound.is_valid()) {
			const auto status = c.entry_status;
			const auto explosion = c.entry_explosion;
			const auto sound = c.entry_sound;
			auto valid = [&]() { return !user_code_freed2d(this, id) && goes_on() && revision == token && !dead && current(); };
			if (status.is_valid()) {
				add_status(status, -1, 1, this);
				if (!valid()) {
					return false;
				}
			}
			if (explosion.is_valid()) {
				set_off(explosion, (uint32_t)get_guns_hit_layers(), id);
				if (!valid()) {
					return false;
				}
			}
			if (sound.is_valid()) {
				if (auto *factory = get_bullet_factory()) {
					factory->play_sound(sound, get_global_position());
				}
			}
		}
	}
	if (user_code_freed2d(this, id) || !goes_on() || revision != token || dead || (active && !current())) {
		return false;
	}
	const StringName now = label;
	if (active || !previous.is_empty()) {
		emit_guarded2d(this, emit_guard, "state_changed", previous, now);
	}
	if (user_code_freed2d(this, id) || !goes_on() || revision != token || dead) {
		return false;
	}
	if (target.found && !find(target)) {
		drop();
		search_left = 0;
	}
	return true;
}

void BulletActor2D::change_state(const StringName &name) {
	auto *s = named(name);
	if (!s) {
		UtilityFunctions::push_warning(String("BulletActor2D: unknown state \"") + name + "\", keeping the current state.");
		return;
	}
	if (!dead && goes_on()) {
		enter(s);
	}
}

bool BulletActor2D::run_character(double delta, double slowed) {
	BulletCharacter2D::run_character(delta, slowed);
	if (dead && dying && !playing_once()) {
		dying = false;
		finish_death();
		return false;
	}
	if (dead || !(slowed > 0)) {
		return true;
	}
	const uint64_t token = revision;
	if (!track_target(slowed) || dead || token != revision) {
		return false;
	}
	clock += slowed;
	auto *s = current();
	if (s) {
		label = s->get_name();
	}
	auto *forced = interrupt(s);
	if (forced || !s || !s->can_process()) {
		auto *next = forced ? forced : choose(nullptr);
		if ((active || next) && !enter(next)) {
			return false;
		}
		s = current();
	}
	const Vector2 before = get_global_position();
	if (!s) {
		if (settings.separation_radius > 0) {
			const Vector2 to = separate(before, before, slowed);
			if (to != before && to.is_finite()) {
				const uint64_t id = get_instance_id();
				set_global_position(to);
				if (user_code_freed2d(this, id) || !goes_on() || token != revision) {
					return false;
				}
			}
		}
		face(Vector2(), slowed);
		return true;
	}
	const uint64_t step = revision;
	const uint64_t id = get_instance_id();
	had_target |= target.found;
	const bool lost = s->cfg.ends_on_target_lost && had_target && !target.found;
	const bool done = s->cfg.ends_after_shots && shots >= (uint64_t)s->cfg.ends_after_shots;
	const bool arrived = !lost && !done && move_actor(s->cfg, slowed);
	if (user_code_freed2d(this, id) || !goes_on() || step != revision) {
		return false;
	}
	time += slowed;
	face(get_global_position() - before, slowed);
	if (user_code_freed2d(this, id) || !goes_on() || step != revision) {
		return false;
	}
	s = current();
	const bool over = limit > 0 && time + 1e-10 >= limit;
	if (!s || arrived || done || lost || over) {
		// The next one began when this one ended, not a part of a tick later.
		const double late = over && !arrived && !done && !lost ? std::min(time - limit, slowed) : 0;
		rest = late > 1e-9 ? late : 0;
		// Arm the cooldown before choosing, including a named self-loop.
		if (s) {
			s->ready_at = clock - rest + s->cfg.cooldown_sec;
		}
		return enter(choose(s));
	}
	return true;
}
} // namespace BlastBullets2D
