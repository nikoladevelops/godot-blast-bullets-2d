#pragma once

// What every kind of upgrade (BulletModifiers2D, LaserModifiers2D) shares:
// the part of a list of them that changes how many a shot fires, how wide and
// how often, and the `modifiers` array of a spawner.

#include "core/live_object2d.hpp"
#include "core/user_code_scope2d.hpp"

#include <cstdint>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace BlastBullets2D {
using namespace godot;

struct PatternKnobs2D;

// A product that leaves float32 (thousands of stacked scales) stops growing
// instead of turning a shot into INF or nothing.
void scale_modifier_by(double &total, double value);
// For what may be nothing at all: a 0 in the list wins over everything.
void scale_modifier_down_to_0(double &total, double value);
// The same for damage: what grows past the largest number stays there, it never
// falls back to a small hit.
void scale_damage_modifier(double &total, double value);
double damage_scale_product(double a, double b);
int clamp_modifier_to_int(int64_t value, int64_t lowest);

struct ShotModifierSum2D {
	double amount_scale = 1.0;
	int64_t extra_amount = 0;
	double spread_scale = 1.0;
	double min_angle_degrees = 0.0; // between neighbors
	double fire_rate_scale = 1.0;

	void add(double each_amount_scale, int64_t each_extra, double each_spread_scale, double each_min_angle, double each_fire_rate);

	bool changes_pattern() const { return amount_scale != 1.0 || extra_amount != 0 || spread_scale != 1.0 || min_angle_degrees > 0.0; }
	bool same_pattern(const ShotModifierSum2D &o) const { return amount_scale == o.amount_scale && extra_amount == o.extra_amount && spread_scale == o.spread_scale && min_angle_degrees == o.min_angle_degrees; }

	int amount(int unmodified) const;
	// The angle a Fan or Aimed pattern of `amount` slots opens (radians).
	double spread(double radians, int amount) const;
	void apply_to_pattern(PatternKnobs2D &knobs) const;
};

// A spawner's list of upgrades: any number, null entries allowed (an empty
// inspector slot), the same resource twice counts twice.
template <typename M>
struct ModifierList2D {
	TypedArray<M> entries;

	// Takes over a script's array; false = an entry is something else
	// (nothing changed, the caller reports). The dropped list may destroy a
	// script resource whose PREDELETE frees the owner: r_owner_freed then, and
	// nothing may touch the owner any more.
	bool replace(Node *owner, const Array &value, const Callable &on_changed, bool &r_owner_freed) {
		TypedArray<M> taken;
		for (int64_t i = 0; i < value.size(); ++i) {
			const Variant &entry = value[i];
			if (entry.get_type() == Variant::NIL) {
				taken.push_back(Variant());
				continue;
			}
			M *each = live_object2d<M>(entry);
			if (each == nullptr) {
				return false;
			}
			taken.push_back(Ref<M>(each));
		}
		listen(on_changed, false);
		const uint64_t owner_id = owner->get_instance_id();
		{
			const TypedArray<M> previous = entries;
			entries = taken;
		}
		r_owner_freed = user_code_freed2d(owner, owner_id);
		if (!r_owner_freed) {
			listen(on_changed, true);
		}
		return true;
	}

	// The same resource twice stacks, but reports once.
	void listen(const Callable &on_changed, bool on) {
		const StringName changed("changed");
		for (int64_t i = 0; i < entries.size(); ++i) {
			M *each = live_object2d<M>(entries[i]);
			if (each == nullptr || each->is_connected(changed, on_changed) == on) {
				continue;
			}
			if (on) {
				each->connect(changed, on_changed);
			} else {
				each->disconnect(changed, on_changed);
			}
		}
	}

	void append_warnings(PackedStringArray &r_warnings) const {
		for (int64_t i = 0; i < entries.size(); ++i) {
			if (live_object2d<M>(entries[i]) == nullptr) {
				r_warnings.push_back("modifiers[" + String::num_int64(i) + "] is empty.");
			}
		}
	}
};

} // namespace BlastBullets2D
