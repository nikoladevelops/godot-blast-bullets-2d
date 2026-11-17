// apply_settings / restore_settings: a spawner set up from a Dictionary of
// property names in one call (a boss attack, a weapon level), and put back
// to what it was before the first change.

#include "bullet_spawner/pattern_spawner2d.hpp"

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
	return Variant::get_type_name(info.type);
}

} // namespace

int PatternSpawner2D::apply_settings(const Dictionary &settings, bool restore_first) {
	const String caller = String(get_class()) + String(".apply_settings");
	if (restore_first) {
		restore_settings();
	}
	if (settings.is_empty()) {
		return 0;
	}
	TypedArray<Dictionary> props;
	collect_setting_properties(get_class(), props);
	const ObjectID self_id = ObjectID(get_instance_id());
	begin_pattern_batch();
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
		set(key, value);
		if (ObjectDB::get_instance(self_id) != this) {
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
	const Dictionary baseline = settings_baseline;
	settings_baseline = Dictionary();
	const ObjectID self_id = ObjectID(get_instance_id());
	begin_pattern_batch();
	const Array keys = baseline.keys();
	for (int k = 0; k < keys.size(); ++k) {
		set(keys[k], baseline[keys[k]]);
		if (ObjectDB::get_instance(self_id) != this) {
			return;
		}
	}
	end_pattern_batch();
}

bool PatternSpawner2D::has_applied_settings() const {
	return !settings_baseline.is_empty();
}

} // namespace BlastBullets2D
