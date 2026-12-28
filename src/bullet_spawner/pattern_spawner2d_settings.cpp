// apply_settings / restore_settings: a spawner set up from a Dictionary of
// property names in one call (a boss attack, a weapon level), and put back
// to what it was before the first change.

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/user_code_scope2d.hpp"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

struct SettingInfo2D {
	Variant::Type type = Variant::NIL;
	String class_hint; // PROPERTY_HINT_RESOURCE_TYPE / NODE_TYPE list for objects
	// A typed Array of an engine type (Array[Transform2D]): every element
	// must be one (Godot's own conversion refuses it with an opaque error
	// and the setter never runs). NIL = untyped, or a Resource array (its
	// setter reports a wrong entry itself).
	Variant::Type element_type = Variant::NIL;
	bool found = false;
};

// The plugin's own properties of `cls` and its plugin bases (the walk stops
// at Node2D): what the inspector shows and a scene saves.
void collect_setting_properties(const StringName &cls, TypedArray<Dictionary> &r_props) {
	ClassDBSingleton *class_db = ClassDBSingleton::get_singleton();
	for (StringName c = cls; !c.is_empty() && c != Node2D::get_class_static(); c = class_db->get_parent_class(c)) {
		r_props.append_array(class_db->class_get_property_list(c, true));
	}
}

bool value_fits(const SettingInfo2D &info, const Variant &value, String &r_got) {
	const Variant::Type got = value.get_type();
	r_got = Variant::get_type_name(got);
	if (got == Variant::ARRAY && info.type == Variant::ARRAY && info.element_type != Variant::NIL) {
		const Array items = value;
		for (int i = 0; i < items.size(); ++i) {
			const Variant::Type item = items[i].get_type();
			if (item != info.element_type && !(info.element_type == Variant::FLOAT && item == Variant::INT)) {
				r_got = String("an Array holding ") + Variant::get_type_name(item) + " at index " + String::num_int64(i);
				return false;
			}
		}
		return true;
	}
	if (info.type == Variant::NIL || got == info.type) {
		if (got != Variant::OBJECT || info.class_hint.is_empty()) {
			return true;
		}
	}
	switch (info.type) {
		case Variant::FLOAT:
			return got == Variant::INT;
		case Variant::STRING_NAME:
		case Variant::NODE_PATH:
		case Variant::STRING:
			return got == Variant::STRING || got == Variant::STRING_NAME || got == Variant::NODE_PATH;
		case Variant::OBJECT: {
			if (got == Variant::NIL) {
				return true;
			}
			if (got != Variant::OBJECT) {
				return false;
			}
			const Object *obj = value.get_validated_object();
			if (obj == nullptr) {
				// A null object (an empty Ref read with get()) is a null; an
				// id that names nothing any more is a freed object.
				const ObjectID id = value;
				if (!id.is_valid()) {
					return true;
				}
				r_got = "a freed object";
				return false;
			}
			r_got = obj->get_class();
			const PackedStringArray classes = info.class_hint.split(",", false);
			for (const String &c : classes) {
				if (obj->is_class(c.strip_edges())) {
					return true;
				}
			}
			return false;
		}
		default:
			return false;
	}
}

String expected_name(const SettingInfo2D &info) {
	if (info.type == Variant::OBJECT && !info.class_hint.is_empty()) {
		return info.class_hint.replace(",", " or ");
	}
	if (info.type == Variant::ARRAY && info.element_type != Variant::NIL) {
		return String("Array[") + Variant::get_type_name(info.element_type) + "]";
	}
	return Variant::get_type_name(info.type);
}

} // namespace

int PatternSpawner2D::apply_settings(const Dictionary &p_settings, bool restore_first) {
	const String caller = String(get_class()) + String(".apply_settings");
	const ObjectID self_id = ObjectID(get_instance_id());
	// The caller's values as they are now: setters run user code (signals, a
	// dropped resource's script) that may edit the caller's Dictionary.
	const Dictionary settings = p_settings.duplicate();
	// One batch for the restore and the new values: the preview rebuilds once.
	begin_pattern_batch();
	if (restore_first) {
		restore_settings();
		if (user_code_freed2d(this, (uint64_t)self_id)) {
			return 0; // a dropped Resource's script freed (queued) the spawner
		}
	}
	if (settings.is_empty()) {
		end_pattern_batch();
		return 0;
	}
	TypedArray<Dictionary> props;
	collect_setting_properties(get_class(), props);
	int applied = 0;
	const Array keys = settings.keys();
	for (int k = 0; k < keys.size(); ++k) {
		const Variant key_v = keys[k];
		if (key_v.get_type() != Variant::STRING && key_v.get_type() != Variant::STRING_NAME) {
			UtilityFunctions::push_error(caller + String(": setting names must be Strings, ignoring one."));
			continue;
		}
		const String key = key_v;
		SettingInfo2D info;
		String best;
		double best_score = 0.0;
		for (int i = 0; i < props.size(); ++i) {
			const Dictionary p = props[i];
			const int usage = (int)p.get("usage", 0);
			if ((usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) != 0) {
				continue;
			}
			if ((usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR)) == 0) {
				continue;
			}
			const String name = p.get("name", String());
			if (name == key) {
				info.found = true;
				info.type = (Variant::Type)(int)p.get("type", 0);
				const int hint = (int)p.get("hint", 0);
				if (info.type == Variant::OBJECT && (hint == PROPERTY_HINT_RESOURCE_TYPE || hint == PROPERTY_HINT_NODE_TYPE)) {
					info.class_hint = p.get("hint_string", String());
				}
				if (info.type == Variant::ARRAY && hint == PROPERTY_HINT_ARRAY_TYPE) {
					const String element = p.get("hint_string", String());
					for (int t = Variant::BOOL; t < Variant::VARIANT_MAX; ++t) {
						if (t != Variant::OBJECT && element == Variant::get_type_name((Variant::Type)t)) {
							info.element_type = (Variant::Type)t;
							break;
						}
					}
				}
				break;
			}
			const double score = key.similarity(name);
			if (score > best_score) {
				best_score = score;
				best = name;
			}
		}
		if (!info.found) {
			const String hint = best_score >= 0.5 ? String(" (did you mean '") + best + "'?)" : String();
			UtilityFunctions::push_error(caller + String(": unknown setting '") + key + "'" + hint + ", ignoring it.");
			continue;
		}
		const Variant value = settings[key_v];
		String got;
		if (!value_fits(info, value, got)) {
			UtilityFunctions::push_error(caller + String(": setting '") + key + String("' expects ") + expected_name(info) + ", got " + got + ", ignoring it.");
			continue;
		}
		if (!settings_baseline.has(key)) {
			// The value before the FIRST change is what restore_settings puts
			// back; containers are copied (an in-place edit must not move it).
			Variant old = get(key);
			if (old.get_type() == Variant::ARRAY) {
				old = Array(old).duplicate();
			} else if (old.get_type() == Variant::DICTIONARY) {
				old = Dictionary(old).duplicate();
			}
			settings_baseline[key] = old;
		}
		// A setter's dropped Resource may run a script that frees this
		// spawner: inside the user-code scope that free is queued until the
		// frame ends (never under the engine's own Object::set), and a queued
		// spawner counts as gone from here on.
		// A null object is handed on as a real null.
		const Variant handed = (value.get_type() == Variant::OBJECT && value.get_validated_object() == nullptr) ? Variant() : value;
		run_user_code2d([&]() { set(key, handed); });
		if (user_code_freed2d(this, (uint64_t)self_id)) {
			return applied; // a dropped Resource's script freed the spawner
		}
		++applied;
	}
	end_pattern_batch();
	return applied;
}

void PatternSpawner2D::restore_settings() {
	if (settings_baseline.is_empty()) {
		return;
	}
	// A copy, then the member emptied in place. Never `settings_baseline =
	// Dictionary()`: godot-cpp's Dictionary move assignment constructs over
	// the old value without destroying it (every restored resource leaked).
	const Dictionary baseline = settings_baseline.duplicate();
	settings_baseline.clear();
	const ObjectID self_id = ObjectID(get_instance_id());
	begin_pattern_batch();
	const Array keys = baseline.keys();
	for (int k = 0; k < keys.size(); ++k) {
		const StringName name = keys[k];
		const Variant value = baseline[keys[k]];
		run_user_code2d([&]() { set(name, value); });
		if (user_code_freed2d(this, (uint64_t)self_id)) {
			return;
		}
	}
	end_pattern_batch();
}

bool PatternSpawner2D::arm_with_weapon(int weapon, const Color &color) {
	Dictionary settings = weapon_settings2d(weapon_list(), weapon, color, get_class(), ", keeping the old value");
	if (settings.is_empty()) {
		return false;
	}
	keep_own_wiring(settings);
	return apply_settings(settings) == settings.size();
}

void PatternSpawner2D::use_weapon_menu(int weapon) {
	if (!Engine::get_singleton()->is_editor_hint()) {
		if (weapon != 0) {
			arm_with_weapon(weapon, Color(0, 0, 0, 0));
		}
		return;
	}
	// The editor's undo sets the menu back to 0: what the choice replaced is
	// kept here, not in what restore_settings knows (a tool script's own).
	const Dictionary known = settings_baseline.duplicate();
	settings_baseline.clear();
	bool done = false;
	if (weapon != 0) {
		done = arm_with_weapon(weapon, Color(0, 0, 0, 0));
		if (done) {
			replaced_weapons.push_back(settings_baseline.duplicate());
		}
	} else if (!replaced_weapons.empty()) {
		const Dictionary before = replaced_weapons.back();
		replaced_weapons.pop_back();
		apply_settings(before);
		done = true;
	}
	settings_baseline.clear();
	settings_baseline.merge(known);
	if (done) {
		notify_property_list_changed(); // the menu offers a choice again
	}
}

bool PatternSpawner2D::has_applied_settings() const {
	return !settings_baseline.is_empty();
}

} // namespace BlastBullets2D
