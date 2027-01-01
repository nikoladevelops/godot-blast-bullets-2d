#include "actor/bullet_wave2d.hpp"

#include "actor/bullet_character2d.hpp"
#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/property_table2d.hpp"
#include "core/safe_callable2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "factory/warm_up2d.hpp"
#include "zone/bullet_zone2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/object.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>

namespace BlastBullets2D {

namespace {

constexpr double TIME_EPSILON = 1e-9;

Node *node_of(uint64_t id) {
	return id != 0 ? Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(id))) : nullptr;
}

// Visits `root` and everything below it, parents first.
template <typename F>
void each_node_below(Node *root, F &&visit) {
	std::vector<Node *> stack{ root };
	while (!stack.empty()) {
		Node *node = stack.back();
		stack.pop_back();
		for (int i = node->get_child_count() - 1; i >= 0; --i) {
			stack.push_back(node->get_child(i));
		}
		visit(node);
	}
}

} // namespace

BulletWave2D::BulletWave2D() {
	rng.instantiate();
	rng->randomize();
}

BulletWave2D::~BulletWave2D() {
	destroying = true;
	teardown();
}

void BulletWave2D::teardown() {
	preview.item.free_item();
	free_unsent();
}

void BulletWave2D::free_unsent() {
	// A script can remove a character and free the wave before reap().
	std::vector<Sent> out;
	out.swap(sent);
	for (const Sent &one : out) {
		if (one.what != SIZE_MAX) {
			auto *c = Object::cast_to<BulletCharacter2D>(node_of(one.id));
			if (c && c->wave_id == get_instance_id() && !c->get_parent() && !c->is_queued_for_deletion()) {
				memdelete(c);
			}
		}
	}
	std::vector<Template> all;
	all.swap(templates);
	for (Template &one : all) {
		free_pool(one);
		Node *node = node_of(one.original);
		if (node != nullptr && node->get_parent() == nullptr && !node->is_queued_for_deletion()) {
			memdelete(node);
		}
	}
}

void BulletWave2D::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
			if (!in_editor) {
				// Godot enters a node before its children: taken out here, they
				// never see the tree, no _ready runs and nobody can aim at them.
				GuardedScope2D scope(this, emit_guard);
				take_children();
			}
			callbacks.apply(*this, false, !in_editor);
			refresh_preview();
			break;
		case NOTIFICATION_PHYSICS_PROCESS:
			if (callbacks.physics_on) {
				run(get_physics_process_delta_time());
			}
			break;
		case NOTIFICATION_CHILD_ORDER_CHANGED:
			if (in_editor) {
				update_configuration_warnings();
			}
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED:
			refresh_preview();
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

// ---- Settings ----------------------------------------------------------------------

#define PROPERTY_CLASS BulletWave2D
#define PROPERTY_TABLE "actor/wave_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void BulletWave2D::on_setting_changed(bool gates) {
	if (pooled) {
		trim_pool();
	}
	GuardedScope2D scope(this, emit_guard);
	refresh_preview();
	update_configuration_warnings();
	if (gates) {
		notify_property_list_changed();
	}
}

void BulletWave2D::set_spawn_rect(const Rect2 &value) {
	if (!value.is_finite() || value.size.x < 0 || value.size.y < 0) {
		reject_property2d<BulletWave2D>("spawn_rect", "must be finite with a size >= 0");
	} else if (assign_if_changed2d(settings.spawn_rect, value)) {
		on_setting_changed(false);
	}
}

void BulletWave2D::set_weights(const Dictionary &value) {
	TypedDictionary<StringName, double> checked;
	const Array names = value.keys();
	for (int64_t i = 0; i < names.size(); ++i) {
		const Variant weight = value[names[i]];
		const bool is_name = names[i].get_type() == Variant::STRING_NAME || names[i].get_type() == Variant::STRING;
		const bool is_number = weight.get_type() == Variant::INT || weight.get_type() == Variant::FLOAT;
		if (!is_name || !is_number || !std::isfinite((double)weight) || (double)weight < 0.0) {
			reject_property2d<BulletWave2D>("weights", "must give names of children finite numbers >= 0");
			return;
		}
		checked[StringName(String(names[i]))] = (double)weight;
	}
	if (checked != settings.weights) {
		settings.weights = checked;
		on_setting_changed(false);
	}
}

void BulletWave2D::set_target_group(const StringName &value) {
	if (assign_if_changed2d(settings.target_group, value)) {
		on_setting_changed(false);
	}
}

void BulletWave2D::set_target_path(const NodePath &value) {
	if (assign_if_changed2d(settings.target_path, value)) {
		on_setting_changed(false);
	}
}

void BulletWave2D::set_seed(int64_t value) {
	if (!assign_if_changed2d(settings.seed, value)) {
		return;
	}
	if (value != 0) {
		rng->set_seed((uint64_t)value);
	} else {
		rng->randomize();
	}
}

void BulletWave2D::_validate_property(PropertyInfo &property) const {
	const String name = property.name;
	const int place = settings.spawn_place;
	bool show = true;
	if (name == "max_pooled_characters") {
		show = settings.reuse_characters;
	} else if (name == "spawn_rect") {
		show = place == PLACE_RANDOM_IN_RECT;
	} else if (name == "target_group" || name == "target_path" || name == "ring_radius") {
		show = place == PLACE_RING_AROUND_TARGET;
	} else if (name == "screen_margin") {
		show = place == PLACE_OUTSIDE_THE_SCREEN;
	} else if (name == "seed") {
		show = place != PLACE_WHERE_THEY_ARE || settings.sends == SENDS_AT_RANDOM;
	} else if (name == "weights") {
		show = settings.sends == SENDS_AT_RANDOM;
	}
	if (!show) {
		property.usage &= ~PROPERTY_USAGE_EDITOR; // hidden, still saved
	}
}

PackedStringArray BulletWave2D::_get_configuration_warnings() const {
	PackedStringArray warnings;
	warn_of_sub_thread2d(*this, warnings);
	if (get_child_count() == 0 && templates.empty()) {
		warnings.push_back("Add what this wave sends as its children, for example a BulletActor2D.");
	}
	if (settings.repeat == 0 && settings.next_repeat == NEXT_BY_TIME && settings.repeat_delay_sec <= 0.0 && settings.max_alive == 0) {
		warnings.push_back("This wave repeats every frame without an end: set repeat_delay_sec or max_alive.");
	}
	if (settings.sends == SENDS_AT_RANDOM && templates.empty()) {
		const Array names = settings.weights.keys();
		for (int64_t i = 0; i < names.size(); ++i) {
			if (get_node_or_null(NodePath(String(names[i]))) == nullptr) {
				warnings.push_back(String("weights names \"") + String(names[i]) + "\", but no child is called that.");
			}
		}
	}
	const BulletWave2D *before = previous();
	if (settings.starts == STARTS_AFTER_PREVIOUS_CLEARED && before != nullptr && before->settings.repeat == 0) {
		warnings.push_back(String("The wave before this one (") + before->get_name() + ") repeats without an end, so this one starts only after its stop().");
	}
	return warnings;
}

// ---- What it sends -----------------------------------------------------------------

// Only before its first round: what lies below it later are its enemies and
// whatever they dropped.
void BulletWave2D::take_children() {
	if (started) {
		return;
	}
	const uint64_t token = revision;
	const size_t first = templates.size();
	for (int i = 0; i < get_child_count();) {
		Node *child = get_child(i);
		if (child->is_queued_for_deletion()) {
			++i;
			continue;
		}
		const uint64_t id = child->get_instance_id();
		take_child(child);
		if (is_queued_for_deletion() || revision != token) {
			return;
		}
		if (i < get_child_count() && get_child(i)->get_instance_id() == id) {
			++i; // Godot did not let it go
		}
	}
	if (templates.size() > first) {
		callable_mp_safe(this, &BulletWave2D::warm_up_templates).call_deferred((int64_t)first, (int64_t)templates.size());
	}
}

// The children were taken out before they could ask the factory themselves.
// Wait for the factory to enter too. Never instantiate or enter a template here.
void BulletWave2D::warm_up_templates(int64_t first, int64_t end) {
	if (!is_inside_tree() || is_queued_for_deletion()) {
		return;
	}
	BulletFactory2D *factory = BulletFactory2D::find_for(*this, factory_id);
	if (factory == nullptr) {
		return;
	}
	WarmUpList2D list;
	std::vector<Ref<Resource>> gifts;
	for (int64_t i = first; i < end && i < (int64_t)templates.size(); ++i) {
		Node *root = node_of(templates[(size_t)i].original);
		if (root == nullptr || root->get_parent() != nullptr || root->is_queued_for_deletion()) {
			continue;
		}
		each_node_below(root, [&](Node *node) {
			if (auto *gun = Object::cast_to<PatternSpawner2D>(node)) {
				gun->collect_shots(list);
			} else if (auto *box = Object::cast_to<BulletHurtbox2D>(node)) {
				box->collect_warm_up(gifts);
			} else if (auto *zone = Object::cast_to<BulletZone2D>(node)) {
				list.add(zone->get_bullet_status());
				list.add(zone->get_reflected_data());
				list.add(zone->get_pickup());
			}
		});
	}
	for (const Ref<Resource> &gift : gifts) {
		list.add(gift);
	}
	factory->warm_up_all(list, factory->level_begins()); // user code: neither of us may be left
}

void BulletWave2D::take_child(Node *child) {
	Template one;
	one.original = child->get_instance_id();
	one.name = child->get_name();
	Node *outer = child->get_owner();
	one.owner = outer != nullptr ? (uint64_t)outer->get_instance_id() : 0;
	one.file = child->get_scene_file_path();
	if (Node2D *placed = Object::cast_to<Node2D>(child)) {
		one.has_place = true;
		one.stands = placed->get_position();
	}
	auto is_inner = [child](Object *object) {
		Node *node = Object::cast_to<Node>(object);
		return node != nullptr && (node == child || child->is_ancestor_of(node));
	};
	auto is_outer = [child](Object *object) {
		Node *node = Object::cast_to<Node>(object);
		return node != nullptr && node != child && !child->is_ancestor_of(node);
	};
	auto capture_ref = [&](auto &&self, const Variant &v, bool &has_node, int depth) -> RefValue {
		if (depth >= 16) {
			return { RefValue::Kind::PLAIN, v };
		}
		const Variant::Type vt = v.get_type();
		if (vt == Variant::OBJECT) {
			if (Object *obj = live_object2d(v)) {
				if (Node *n = Object::cast_to<Node>(obj)) {
					has_node = true;
					if (is_inner(n)) {
						return { RefValue::Kind::INNER, Variant(), child->get_path_to(n) };
					}
					return { RefValue::Kind::OUTER, v };
				}
			}
			return { RefValue::Kind::PLAIN, v };
		}
		if (vt == Variant::ARRAY) {
			const Array arr = v;
			RefValue out;
			out.kind = RefValue::Kind::ARRAY;
			out.items.reserve((size_t)arr.size());
			for (int64_t k = 0; k < arr.size(); ++k) {
				out.items.push_back(self(self, arr[k], has_node, depth + 1));
			}
			return out;
		}
		if (vt == Variant::DICTIONARY) {
			const Dictionary dict = v;
			const Array keys = dict.keys();
			RefValue out;
			out.kind = RefValue::Kind::DICT;
			out.items.reserve((size_t)keys.size() * 2);
			for (int64_t k = 0; k < keys.size(); ++k) {
				const Variant key = keys[k];
				out.items.push_back(self(self, key, has_node, depth + 1));
				out.items.push_back(self(self, dict[key], has_node, depth + 1));
			}
			return out;
		}
		return { RefValue::Kind::PLAIN, v };
	};
	each_node_below(child, [&](Node *node) {
		if (node != child) {
			// Its owner is what a %UniqueName and a PackedScene go by.
			Node *owner = node->get_owner();
			if (owner == nullptr || is_outer(owner)) {
				node->set_owner(child);
			}
		}
		const NodePath at = child->get_path_to(node);
		const TypedArray<StringName> groups = node->get_groups();
		for (int64_t i = 0; i < groups.size(); ++i) {
			const StringName group = groups[i];
			if (!String(group).begins_with("_")) { // (the engine's own)
				one.groups.push_back({ at, group });
			}
		}
		const TypedArray<Dictionary> signals = node->get_signal_list();
		for (int64_t i = 0; i < signals.size(); ++i) {
			const StringName name = Dictionary(signals[i])["name"];
			if (!node->has_connections(name)) {
				continue;
			}
			const TypedArray<Dictionary> list = node->get_signal_connection_list(name);
			for (int64_t k = 0; k < list.size(); ++k) {
				const Dictionary wire = list[k];
				const Callable callable = wire["callable"];
				const uint32_t flags = (uint32_t)(int64_t)wire["flags"];
				Object *listener = callable.get_object();
				if (Object::cast_to<Node>(listener) == nullptr || is_outer(listener)) {
					one.wires.push_back({ at, name, callable, flags });
				} else if (is_inner(listener) && ((flags & CONNECT_PERSIST) == 0 || settings.reuse_characters)) {
					const StringName method = callable.get_method();
					if (!method.is_empty() && listener->has_method(method)) {
						bool bound_has_node = false;
						RefValue bound = capture_ref(capture_ref, Variant(callable.get_bound_arguments()), bound_has_node, 0);
						one.inner_wires.push_back({ at, name, child->get_path_to(Object::cast_to<Node>(listener)), method, std::move(bound), callable.get_unbound_arguments_count(), flags });
					}
				}
			}
		}
		if (node->get_script().get_type() == Variant::NIL) {
			return;
		}
		const TypedArray<Dictionary> list = node->get_property_list();
		for (int64_t i = 0; i < list.size(); ++i) {
			const Dictionary info = list[i];
			const int64_t usage = info["usage"];
			const int64_t type = info["type"];
			if (!(usage & PROPERTY_USAGE_SCRIPT_VARIABLE) || !(usage & PROPERTY_USAGE_STORAGE)) {
				continue;
			}
			if (type != Variant::OBJECT && type != Variant::ARRAY && type != Variant::DICTIONARY && type != Variant::NIL) {
				continue;
			}
			const StringName name = info["name"];
			const Variant value = node->get(name);
			const Variant::Type vt = value.get_type();
			if (vt != Variant::OBJECT && vt != Variant::ARRAY && vt != Variant::DICTIONARY) {
				continue;
			}
			bool has_node = false;
			RefValue captured = capture_ref(capture_ref, value, has_node, 0);
			if (!has_node) {
				continue;
			}
			one.refs.push_back({ at, name, std::move(captured) });
		}
	});
	// Packed while it still hangs in the scene: a reference to a node outside
	// becomes a path, which needs a common parent.
	one.scene.instantiate();
	if (one.scene->pack(child) != OK) {
		one.scene.unref();
		UtilityFunctions::push_error(String("BulletWave2D: can't make copies of \"") + child->get_name() + "\", it is sent only once.");
	}
	if (!object_id_alive2d(one.original)) {
		return;
	}
	remove_child(child);
	if (object_id_alive2d(one.original) && child->get_parent() == nullptr && !child->is_queued_for_deletion()) {
		templates.push_back(std::move(one));
	}
}

Node *BulletWave2D::make(size_t what, bool &r_is_original, bool &r_reused, uint64_t token) {
	r_is_original = false;
	const uint64_t original = std::exchange(templates[what].original, 0);
	if (Node *node = node_of(original)) {
		if (node->get_parent() == nullptr && !node->is_queued_for_deletion()) {
			r_is_original = true;
			return node;
		}
	}
	Node *node = pooled ? reuse(what, token) : nullptr;
	r_reused = node != nullptr;
	if (r_reused && templates[what].groups.empty() && templates[what].wires.empty() && templates[what].inner_wires.empty()) {
		return node;
	}
	if (!r_reused && !goes_on(token)) {
		return nullptr;
	}
	const Template one = templates[what]; // scripts run below
	if (!r_reused && one.scene.is_valid()) {
		node = one.scene->instantiate();
	}
	if (node == nullptr) {
		return nullptr;
	}
	const uint64_t id = node->get_instance_id();
	if (!one.file.is_empty()) {
		node->set_scene_file_path(one.file);
	}
	auto restore_ref = [&](auto &&self, const RefValue &rv, const Variant &existing) -> Variant {
		switch (rv.kind) {
			case RefValue::Kind::PLAIN:
				return rv.plain;
			case RefValue::Kind::OUTER:
				return live_object2d(rv.plain) != nullptr ? rv.plain : Variant();
			case RefValue::Kind::INNER: {
				Node *target = node->get_node_or_null(rv.inner);
				return target != nullptr ? Variant(target) : Variant();
			}
			case RefValue::Kind::ARRAY: {
				Array dst;
				Array prev;
				if (existing.get_type() == Variant::ARRAY) {
					prev = existing;
					if (prev.is_read_only()) {
						return prev;
					}
					dst = prev.duplicate(false);
				}
				dst.resize((int64_t)rv.items.size());
				for (size_t k = 0; k < rv.items.size(); ++k) {
					if (rv.items[k].kind == RefValue::Kind::PLAIN && (int64_t)k < prev.size()) {
						continue; // the scene's own, for example a resource local to it
					}
					const Variant slot = (int64_t)k < prev.size() ? prev[(int64_t)k] : Variant();
					dst[(int64_t)k] = self(self, rv.items[k], slot);
				}
				return dst;
			}
			case RefValue::Kind::DICT: {
				Dictionary dst;
				Dictionary prev;
				if (existing.get_type() == Variant::DICTIONARY) {
					prev = existing;
					if (prev.is_read_only()) {
						return prev;
					}
					dst = prev.duplicate(false);
					dst.clear();
				}
				for (size_t k = 0; k + 1 < rv.items.size(); k += 2) {
					const Variant key = self(self, rv.items[k], Variant());
					const bool known = prev.has(key);
					const Variant slot = known ? prev[key] : Variant();
					const Variant val = known && rv.items[k + 1].kind == RefValue::Kind::PLAIN ? slot : self(self, rv.items[k + 1], slot);
					dst[key] = val;
				}
				return dst;
			}
		}
		return Variant();
	};
	for (const OuterTie &tie : one.groups) {
		Node *at = node->get_node_or_null(tie.at);
		if (at != nullptr && !at->is_in_group(tie.name)) {
			at->add_to_group(tie.name);
		}
	}
	for (const OuterTie &tie : one.wires) {
		Node *at = node->get_node_or_null(tie.at);
		const Callable callable = tie.value;
		if (at != nullptr && callable.is_valid() && !at->is_connected(tie.name, callable)) {
			at->connect(tie.name, callable, tie.flags);
		}
	}
	for (const InnerWire &wire : one.inner_wires) {
		Node *at = node->get_node_or_null(wire.at);
		Node *target = node->get_node_or_null(wire.target);
		if (at == nullptr || target == nullptr) {
			continue;
		}
		Callable callable(target, wire.method);
		if (!wire.bound.items.empty()) {
			const Array bound = restore_ref(restore_ref, wire.bound, Variant());
			if (!bound.is_empty()) {
				callable = callable.bindv(bound);
			}
		}
		if (wire.unbound > 0) {
			callable = callable.unbind(wire.unbound);
		}
		if (callable.is_valid() && !at->is_connected(wire.signal, callable)) {
			at->connect(wire.signal, callable, wire.flags);
		}
	}
	if (r_reused) {
		return node; // script state belongs to the character_reused handler
	}
	for (const PropRef &ref : one.refs) {
		Node *at = node->get_node_or_null(ref.at);
		if (at == nullptr) {
			continue;
		}
		if (ref.value.kind == RefValue::Kind::OUTER && live_object2d(ref.value.plain) == nullptr) {
			continue;
		}
		const Variant existing = ref.value.kind == RefValue::Kind::ARRAY || ref.value.kind == RefValue::Kind::DICT ? at->get(ref.name) : Variant();
		at->set(ref.name, restore_ref(restore_ref, ref.value, existing));
		if (!object_id_alive2d(id)) {
			return nullptr;
		}
	}
	return node;
}

// ---- When --------------------------------------------------------------------------

const BulletWave2D *BulletWave2D::previous() const {
	const Node *parent = get_parent();
	for (int i = parent != nullptr ? get_index() - 1 : -1; i >= 0; --i) {
		const BulletWave2D *wave = Object::cast_to<BulletWave2D>(parent->get_child(i));
		if (wave != nullptr && !wave->is_queued_for_deletion()) {
			return wave;
		}
	}
	return nullptr;
}

bool BulletWave2D::may_start() const {
	if (settings.starts == STARTS_AT_ONCE || settings.starts == STARTS_BY_START) {
		return settings.starts == STARTS_AT_ONCE;
	}
	const BulletWave2D *before = previous();
	return before == nullptr || before->stage == Stage::FINISHED || (settings.starts == STARTS_AFTER_PREVIOUS_STARTED && before->number > 0);
}

void BulletWave2D::forget_rounds() {
	++revision;
	++rounds_gen;
	rounds.clear();
	coming.clear();
	first_round = 1;
	number = 0;
	left = settings.delay_sec;
	if (settings.seed != 0) {
		rng->set_seed((uint64_t)settings.seed);
	}
}

void BulletWave2D::start() {
	if (stage != Stage::WAITING && stage != Stage::FINISHED) {
		return;
	}
	forget_rounds();
	stage = Stage::DELAYED;
}

void BulletWave2D::stop() {
	if (stage == Stage::FINISHED || stage == Stage::LAST) {
		return;
	}
	++revision;
	for (const Coming &one : coming) {
		--round_of(one.round).out;
	}
	coming.clear();
	if (rounds.empty() && number == 0) {
		stage = Stage::FINISHED; // it never began: the wave after it goes on
		return;
	}
	if (!rounds.empty()) {
		rounds.back().all_sent = true;
	}
	stage = Stage::LAST;
}

void BulletWave2D::restart() {
	GuardedScope2D scope(this, emit_guard);
	forget_rounds();
	stage = settings.starts == STARTS_BY_START ? Stage::DELAYED : Stage::WAITING;
	std::vector<Sent> all;
	all.swap(sent);
	alive = 0;
	for (const Sent &one : all) {
		if (Node *node = node_of(one.id)) {
			if (one.what != SIZE_MAX && settings.reuse_characters) {
				// restart() itself can be called from died, _ready or a gun.
				// Collect only on the next wave tick, outside their stacks.
				sent.push_back({ one.id, one.life, one.round, true, true, one.what });
			} else {
				node->queue_free();
			}
		}
	}
}

// ---- Who is alive ------------------------------------------------------------------

bool BulletWave2D::lives(const Sent &one) {
	if (one.dead) {
		return false;
	}
	const Node *node = static_cast<const Node *>(ObjectDB::get_instance(ObjectID(one.id)));
	if (node == nullptr || !node->is_inside_tree() || node->is_queued_for_deletion()) {
		return false;
	}
	if (const BulletWave2D *wave = Object::cast_to<BulletWave2D>(node)) {
		return wave->stage != Stage::FINISHED;
	}
	const Object *life = one.life == one.id ? static_cast<const Object *>(node) : (one.life != 0 ? ObjectDB::get_instance(ObjectID(one.life)) : nullptr);
	return life == nullptr || !static_cast<const BulletHurtbox2D *>(life)->is_dead();
}

int BulletWave2D::get_alive_count() const {
	return (int)std::count_if(sent.begin(), sent.end(), [](const Sent &one) { return lives(one); });
}

void BulletWave2D::reap() {
	for (size_t i = 0; i < sent.size();) {
		Sent &one = sent[i];
		if (lives(one)) {
			++i;
			continue;
		}
		if (!one.dead) {
			--alive;
			--round_of(one.round).out;
			one.dead = true;
		}
		Node *node = node_of(one.id);
		if (one.what != SIZE_MAX && node != nullptr && !node->is_queued_for_deletion()) {
			auto *character = static_cast<BulletCharacter2D *>(node);
			if (one.recalled || character->death_finished || !node->get_parent()) {
				const Sent retiring = one;
				sent[i] = sent.back();
				sent.pop_back();
				collect(retiring, node); // tree_exited can restart the wave
				continue;
			}
		}
		if (node != nullptr && node->is_inside_tree() && !node->is_queued_for_deletion()) {
			++i; // a corpse
			continue;
		}
		sent[i] = sent.back();
		sent.pop_back();
	}
}

bool BulletWave2D::announce_cleared(uint64_t token) {
	for (size_t i = 0; i < rounds.size(); ++i) {
		Round &round = rounds[i];
		if (!round.all_sent || round.out > 0 || round.cleared) {
			continue;
		}
		round.cleared = true;
		emit_guarded2d(this, emit_guard, "wave_cleared", first_round + (int64_t)i);
		if (!goes_on(token)) {
			return false;
		}
	}
	while (!rounds.empty() && rounds.front().cleared) {
		rounds.pop_front();
		++first_round;
	}
	return true;
}

// ---- Where -------------------------------------------------------------------------

Vector2 BulletWave2D::ring_center() const {
	Node2D *target = nullptr;
	if (!settings.target_path.is_empty()) {
		target = Object::cast_to<Node2D>(get_node_or_null(settings.target_path));
	} else if (!settings.target_group.is_empty()) {
		target = Object::cast_to<Node2D>(get_tree()->get_first_node_in_group(settings.target_group));
	}
	return target != nullptr && target->is_inside_tree() ? target->get_global_position() : get_global_position();
}

Vector2 BulletWave2D::choose_place(size_t what) {
	const Transform2D here = get_global_transform();
	const Vector2 own = templates[what].has_place ? here.xform(templates[what].stands) : here.get_origin();
	Vector2 place = own;
	switch (settings.spawn_place) {
		case PLACE_RANDOM_IN_RECT: {
			const Rect2 &rect = settings.spawn_rect;
			const real_t x = rng->randf(), y = rng->randf();
			place = here.xform(rect.position + rect.size * Vector2(x, y));
		} break;
		case PLACE_RING_AROUND_TARGET: {
			const double angle = ring_angle + Math::TAU * (double)what / (double)templates.size();
			place = ring_center() + Vector2((real_t)std::cos(angle), (real_t)std::sin(angle)) * (real_t)settings.ring_radius;
		} break;
		case PLACE_OUTSIDE_THE_SCREEN: {
			const Transform2D canvas = get_canvas_transform();
			if (canvas.determinant() == (real_t)0.0) {
				break;
			}
			const Vector2 margin = canvas.get_scale().abs() * (real_t)settings.screen_margin;
			const Rect2 screen = get_viewport_rect().grow_individual(margin.x, margin.y, margin.x, margin.y);
			const Vector2 size = screen.size, corner = screen.position;
			real_t way = rng->randf() * (size.x + size.y) * (real_t)2.0;
			Vector2 at;
			if (way < size.x) {
				at = Vector2(way, 0);
			} else if ((way -= size.x) < size.y) {
				at = Vector2(size.x, way);
			} else if ((way -= size.y) < size.x) {
				at = Vector2(way, size.y);
			} else {
				at = Vector2(0, way - size.x);
			}
			place = canvas.affine_inverse().xform(corner + at);
		} break;
		default:
			break;
	}
	return place.is_finite() ? place : own;
}

// ---- Every physics frame -----------------------------------------------------------

// False: every weight is 0, nobody may come now.
bool BulletWave2D::choose_by_weight(size_t &r_what) {
	auto weight_of = [this](size_t what) {
		const double weight = settings.weights.get(templates[what].name, 1.0);
		return std::isfinite(weight) && weight > 0.0 ? weight : 0.0;
	};
	double sum = 0.0;
	for (size_t i = 0; i < templates.size(); ++i) {
		sum += weight_of(i);
	}
	if (!(sum > 0.0)) {
		return false;
	}
	// A sum of finite weights can overflow, or be so small that the roll
	// rounds to a handful of values. Keep ordinary seeded rolls unchanged.
	double divisor = 1.0;
	if (!std::isnormal(sum)) {
		divisor = 0.0;
		for (size_t i = 0; i < templates.size(); ++i) {
			divisor = std::max(divisor, weight_of(i));
		}
		sum = 0.0;
		for (size_t i = 0; i < templates.size(); ++i) {
			sum += weight_of(i) / divisor;
		}
	}
	double roll = (double)rng->randf() * sum;
	for (size_t i = 0; i < templates.size(); ++i) {
		const double weight = weight_of(i) / divisor;
		if (weight > 0.0) {
			r_what = i; // the last one takes what rounding leaves
			if (roll < weight) {
				break;
			}
			roll -= weight;
		}
	}
	return true;
}

// `late`: how much of this tick was left when it was due.
bool BulletWave2D::begin_round(double late, uint64_t token) {
	started = true;
	++number;
	rounds.push_back(Round());
	next = 0;
	gap = -late;
	since_start = late;
	since_cleared = 0.0;
	held = false;
	ring_angle = settings.spawn_place == PLACE_RING_AROUND_TARGET ? rng->randf() * Math::TAU : 0.0;
	stage = Stage::SENDING;
	emit_guarded2d(this, emit_guard, "wave_started", number);
	return goes_on(token);
}

// One of `round`, which counts it as out already. `place`: where in the world,
// null = where it stands. False: a handler ended what was going on.
bool BulletWave2D::arrive(size_t what, int64_t round, const Vector2 *place, uint64_t token) {
	const uint64_t gen = rounds_gen;
	auto drop_out = [&]() {
		if (rounds_gen == gen && round >= first_round && (size_t)(round - first_round) < rounds.size()) {
			--round_of(round).out;
		}
	};
	bool is_original = false, reused = false;
	Node *node = make(what, is_original, reused, token);
	if (node == nullptr) {
		drop_out();
		return goes_on(token);
	}
	const uint64_t id = node->get_instance_id();
	const bool recycle = reused || (settings.reuse_characters && prepare(what, node));
	const double scale = round > 1 ? std::pow(settings.health_scale_per_repeat, (double)(round - 1)) : 1.0;
	if (scale != 1.0) {
		each_node_below(node, [scale](Node *below) {
			if (BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(below)) {
				const double health = hurtbox->get_max_health() * scale;
				if (std::isfinite(health) && health > 0.0) {
					hurtbox->set_max_health(health);
				}
			}
		});
	}
	Node2D *placed = Object::cast_to<Node2D>(node);
	const Transform2D here = get_global_transform();
	if (place != nullptr && placed != nullptr && here.determinant() != (real_t)0.0) {
		placed->set_position(here.affine_inverse().xform(*place));
	}
	auto cancelled = [&]() {
		if (!object_id_alive2d(id) || node->is_queued_for_deletion() || node->get_parent()) {
			return true;
		}
		if (!goes_on(token)) {
			node->queue_free();
			return true;
		}
		return false;
	};
	if (reused && !cancelled()) {
		emit_guarded2d(this, emit_guard, "character_reused", node);
	}
	if (cancelled()) {
		drop_out();
		return goes_on(token);
	}
	// A child killed in this physics step is still in the tree until frame end
	// and would force Godot to rename the replacement copy.
	const StringName wanted_name = node->get_name();
	if (!wanted_name.is_empty()) {
		if (Node *dying = get_node_or_null(NodePath(String(wanted_name)))) {
			if (dying != this && dying->get_parent() == this && dying->is_queued_for_deletion()) {
				remove_child(dying);
			}
		}
	}
	if (cancelled()) {
		drop_out();
		return goes_on(token);
	}
	// Known before it enters: its _ready may call restart().
	if (recycle) {
		static_cast<BulletCharacter2D *>(node)->wave_id = get_instance_id();
	}
	sent.push_back({ id, recycle ? id : 0, round, false, false, recycle ? what : SIZE_MAX });
	++alive;
	add_child(node);
	if (object_id_alive2d(id) && node->get_parent() == this) {
		if (reused) {
			node->reset_physics_interpolation();
		} else if (recycle && !node->is_queued_for_deletion()) {
			remember_connections(what, node); // after _ready, before enemy_spawned
		}
		Node *owner = is_original ? node_of(templates[what].owner) : nullptr;
		if (owner != nullptr && owner->is_ancestor_of(node)) {
			node->set_owner(owner);
		}
	}
	if (!goes_on(token)) {
		return false;
	}
	if (!object_id_alive2d(id)) {
		return true;
	}
	// Direct characters are their own life, known even if _ready called stop().
	if (!recycle) {
		uint64_t life = 0;
		each_node_below(node, [&life, node](Node *below) {
			BulletHurtbox2D *hurtbox = life == 0 ? Object::cast_to<BulletHurtbox2D>(below) : nullptr;
			if (hurtbox != nullptr && (hurtbox == node || hurtbox->get_body() == node)) {
				life = hurtbox->get_instance_id();
			}
		});
		sent.back().life = life;
	}
	emit_guarded2d(this, emit_guard, "enemy_spawned", node);
	return goes_on(token);
}

void BulletWave2D::run(double real_delta) {
	if (settings.reuse_characters && user_code_depth2d() > 0) {
		return; // a nested notification inside died, tree_exited or a gun
	}
	BulletFactory2D *factory = BulletFactory2D::find_for(*this, factory_id);
	double delta = std::min(real_delta, 0.5);
	if (factory != nullptr) {
		delta = factory->is_bullet_processing_paused() ? 0.0 : BulletFactory2D::capped_volley_delta(real_delta, factory->get_time_scale());
	}
	if (!(delta > 0.0) || is_queued_for_deletion()) {
		return; // the bullet world stands still, and it with it
	}
	GuardedScope2D scope(this, emit_guard);
	const uint64_t token = revision;
	reap();
	if (!goes_on(token) || !announce_cleared(token)) {
		return;
	}
	since_start += delta;
	if (stage == Stage::LAST && rounds.empty()) {
		stage = Stage::FINISHED;
		emit_guarded2d(this, emit_guard, "finished");
		return;
	}
	if (stage == Stage::WAITING || stage == Stage::DELAYED) {
		take_children();
		if (!goes_on(token)) {
			return;
		}
	}
	if (stage == Stage::WAITING && may_start()) {
		left = settings.delay_sec;
		stage = Stage::DELAYED;
	}
	bool due = false;
	double late = 0.0;
	if (stage == Stage::DELAYED) {
		left -= delta;
		due = left <= TIME_EPSILON;
		late = -left;
	} else if (stage == Stage::RESTING) {
		since_cleared += rounds.empty() ? delta : 0.0;
		const bool by_time = settings.next_repeat == NEXT_BY_TIME;
		late = (by_time ? since_start : since_cleared) - settings.repeat_delay_sec;
		due = (by_time || rounds.empty()) && late >= -TIME_EPSILON;
	}
	// Due for a whole tick or longer: it had no time to begin at, it begins now.
	const bool is_rest = late > TIME_EPSILON && late < delta - TIME_EPSILON;
	if (due && !begin_round(is_rest ? late : 0.0, token)) {
		return;
	}
	int budget = settings.max_per_frame > 0 ? settings.max_per_frame : INT32_MAX;
	for (Coming &one : coming) {
		one.left -= delta;
	}
	if (!drain_coming(budget, token)) {
		return;
	}
	if (stage != Stage::SENDING) {
		return;
	}
	if (!due && !held) { // counted from the one before, not from this frame's start
		gap -= delta;
	}
	// A wave that refills up to max_alive, or whose timed repeat interval is
	// shorter than this tick, goes through as many rounds as due in one frame.
	int announce_budget = budget;
	for (;;) {
		const int64_t before = get_out();
		if (!send_round(budget, token)) {
			return;
		}
		if (!drain_coming(budget, token)) {
			return;
		}
		if (stage != Stage::RESTING || settings.next_repeat != NEXT_BY_TIME) {
			return;
		}
		const int64_t added = get_out() - before;
		if (added <= 0 || budget <= 0) {
			return;
		}
		if (settings.repeat_delay_sec <= TIME_EPSILON) { // (no time ever passes by less)
			if (get_out() >= settings.max_alive) {
				return;
			}
			if (!begin_round(0.0, token)) {
				return;
			}
			continue;
		}
		if (since_start < settings.repeat_delay_sec - TIME_EPSILON) {
			return;
		}
		if (settings.max_alive > 0 && get_out() >= settings.max_alive) {
			return;
		}
		if (settings.max_per_frame > 0) {
			announce_budget -= (int)added;
			if (announce_budget <= 0) {
				return;
			}
		}
		const double next_late = std::max(0.0, since_start - settings.repeat_delay_sec);
		if (!begin_round(next_late, token)) {
			return;
		}
	}
}

bool BulletWave2D::drain_coming(int &budget, uint64_t token) {
	while (budget > 0 && !coming.empty() && coming.front().left <= TIME_EPSILON) {
		const Coming one = coming.front();
		coming.pop_front();
		--budget;
		if (!arrive(one.what, one.round, &one.place, token)) {
			return false;
		}
	}
	return true;
}

// Whoever of the current round is due now. False: a handler ended it.
bool BulletWave2D::send_round(int &budget, uint64_t token) {
	held = false;
	while (next < templates.size() && gap <= TIME_EPSILON && budget > 0) {
		if (settings.max_alive > 0 && get_out() >= settings.max_alive) {
			gap = 0.0; // the next one comes as soon as there is room, not a crowd
			held = true;
			break;
		}
		size_t what = next;
		if (settings.sends == SENDS_AT_RANDOM && !choose_by_weight(what)) {
			gap = 0.0;
			held = true;
			break;
		}
		++next;
		const double overdue = std::min(gap, 0.0);
		gap += settings.stagger_sec;
		++rounds.back().out;
		const Vector2 place = choose_place(what);
		if (settings.spawn_warning_sec > 0.0) {
			const Coming item{ what, number, place, settings.spawn_warning_sec + overdue };
			auto pos = coming.end();
			while (pos != coming.begin() && std::prev(pos)->left > item.left) {
				--pos;
			}
			coming.insert(pos, item);
			emit_guarded2d(this, emit_guard, "about_to_spawn", place);
			if (!goes_on(token)) {
				return false;
			}
			continue;
		}
		--budget;
		if (!arrive(what, number, settings.spawn_place == PLACE_WHERE_THEY_ARE ? nullptr : &place, token)) {
			return false;
		}
	}
	if (next >= templates.size()) {
		rounds.back().all_sent = true;
		const bool over = (settings.repeat > 0 && number >= settings.repeat) || templates.empty();
		stage = over ? Stage::LAST : Stage::RESTING;
	}
	return true;
}

// ---- Preview -----------------------------------------------------------------------

NODE_PREVIEW_ACCESSORS2D(BulletWave2D)

// The rectangle or the ring they come in.
void BulletWave2D::refresh_preview() {
	if (destroying || !is_inside_tree()) {
		return;
	}
	if (settings.spawn_place != PLACE_RANDOM_IN_RECT && settings.spawn_place != PLACE_RING_AROUND_TARGET) {
		preview.item.hide();
		return;
	}
	if (!preview.begin(*this)) {
		return;
	}
	const Transform2D at = get_global_transform();
	PackedVector2Array points;
	if (settings.spawn_place == PLACE_RANDOM_IN_RECT) {
		const Rect2 &rect = settings.spawn_rect;
		for (const Vector2 &corner : { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1), Vector2(0, 0) }) {
			points.push_back(at.xform(rect.position + rect.size * corner));
		}
	} else {
		for (int k = 0; k <= 64; ++k) {
			const double angle = Math::TAU * (k % 64) / 64;
			points.push_back(at.get_origin() + Vector2((real_t)std::cos(angle), (real_t)std::sin(angle)) * (real_t)settings.ring_radius);
		}
	}
	for (int64_t k = 0; k < points.size(); ++k) {
		if (!points[k].is_finite()) {
			return; // the renderer gets no broken point
		}
	}
	RenderingServer::get_singleton()->canvas_item_add_polyline(preview.item.item, points, PackedColorArray({ preview.color }), 1.5);
}

Dictionary BulletWave2D::debug_get_preview() const {
	Dictionary info;
	info["alive"] = preview.item.valid();
	info["visible"] = preview.item.shown;
	info["draws"] = preview.item.draws;
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletWave2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
	NODE_PREVIEW_BINDS2D(BulletWave2D);

	ClassDB::bind_method(D_METHOD("start"), &BulletWave2D::start);
	ClassDB::bind_method(D_METHOD("stop"), &BulletWave2D::stop);
	ClassDB::bind_method(D_METHOD("restart"), &BulletWave2D::restart);
	ClassDB::bind_method(D_METHOD("get_alive_count"), &BulletWave2D::get_alive_count);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletWave2D::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_preview"), &BulletWave2D::debug_get_preview);

	ADD_SIGNAL(MethodInfo("wave_started", PropertyInfo(Variant::INT, "number")));
	ADD_SIGNAL(MethodInfo("about_to_spawn", PropertyInfo(Variant::VECTOR2, "place")));
	ADD_SIGNAL(MethodInfo("character_reused", PropertyInfo(Variant::OBJECT, "character", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "BulletCharacter2D")));
	ADD_SIGNAL(MethodInfo("enemy_spawned", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Node")));
	ADD_SIGNAL(MethodInfo("wave_cleared", PropertyInfo(Variant::INT, "number")));
	ADD_SIGNAL(MethodInfo("finished"));

	BIND_ENUM_CONSTANT(STARTS_AT_ONCE);
	BIND_ENUM_CONSTANT(STARTS_AFTER_PREVIOUS_CLEARED);
	BIND_ENUM_CONSTANT(STARTS_AFTER_PREVIOUS_STARTED);
	BIND_ENUM_CONSTANT(STARTS_BY_START);
	BIND_ENUM_CONSTANT(SENDS_EVERY_CHILD);
	BIND_ENUM_CONSTANT(SENDS_AT_RANDOM);
	BIND_ENUM_CONSTANT(PLACE_WHERE_THEY_ARE);
	BIND_ENUM_CONSTANT(PLACE_RANDOM_IN_RECT);
	BIND_ENUM_CONSTANT(PLACE_RING_AROUND_TARGET);
	BIND_ENUM_CONSTANT(PLACE_OUTSIDE_THE_SCREEN);
	BIND_ENUM_CONSTANT(NEXT_WHEN_CLEARED);
	BIND_ENUM_CONSTANT(NEXT_BY_TIME);
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
