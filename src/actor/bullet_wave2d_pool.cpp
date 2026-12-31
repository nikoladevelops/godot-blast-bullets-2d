#include "actor/bullet_wave2d.hpp"

#include "actor/bullet_actor2d.hpp"
#include "actor/bullet_player2d.hpp"
#include "bullet_spawner/pattern_spawner2d.hpp"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/material.hpp>

#include <algorithm>
#include <utility>

namespace BlastBullets2D {

namespace {
BulletCharacter2D *detached(uint64_t id) {
	auto *c = Object::cast_to<BulletCharacter2D>(ObjectDB::get_instance(ObjectID(id)));
	return c && !c->is_queued_for_deletion() && !c->get_parent() ? c : nullptr;
}

// Area2D, for example, disconnects its own tree hooks when physics reports
// the end of an overlap, which can be a step after remove_child(). Native
// method pointers are Class::method in debug and anonymous in an export.
// A bound script method or lambda still has a method name. Managed delegates
// can have an empty method but retain their printable description.
bool native_tree_listener(const StringName &signal, const Callable &listener) {
	if (!listener.is_custom() || (signal != StringName("tree_entered") && signal != StringName("tree_exiting") && signal != StringName("tree_exited"))) {
		return false;
	}
	const String method = listener.get_method();
	if (method.is_empty()) {
		return Variant(listener).stringify().is_empty();
	}
	const int64_t separator = method.find("::");
	Object *target = listener.get_object();
	return separator > 0 && target && target->is_class(method.left(separator));
}

// A resource remains shared, just as on instantiation. The containers
// themselves must not let one life edit the starting values of the next.
BulletHurtbox2D::HurtboxSettings2D copy_health(const BulletHurtbox2D::HurtboxSettings2D &from) {
	auto copy = from;
	copy.start_statuses = from.start_statuses.duplicate();
	copy.touch_statuses = from.touch_statuses.duplicate();
	return copy;
}
} // namespace

// One immutable starting point per template, never a copy per enemy. Nodes
// wait outside the tree, referred to only by id: a script can still free one.
struct WaveLife2D {
	std::vector<uint64_t> parked;
	struct Body {
		BulletHurtbox2D::HurtboxSettings2D health;
		BulletCharacter2D::Look look;
		BulletActor2D::ActorSettings actor;
		BulletPlayer2D::PlayerSettings player;
		uint32_t guns = 0, layer, mask;
		bool monitoring, monitorable;
		bool preview_enabled, preview_runtime, preview_relative;
		int preview_z;
		Color preview_color;
		explicit Body(BulletHurtbox2D &h) :
				health(copy_health(h.hurtbox)) {
			layer = h.get_collision_layer();
			mask = h.get_collision_mask();
			monitoring = h.is_monitoring();
			monitorable = h.is_monitorable();
			preview_enabled = h.preview.enabled;
			preview_runtime = h.preview.during_runtime;
			preview_relative = h.preview.item.z_as_relative;
			preview_z = h.preview.item.z_index;
			preview_color = h.preview.color;
			if (auto *c = Object::cast_to<BulletCharacter2D>(&h)) {
				look = c->look;
				guns = c->gun_layers;
			}
			if (auto *a = Object::cast_to<BulletActor2D>(&h)) {
				actor = a->settings;
			} else if (auto *p = Object::cast_to<BulletPlayer2D>(&h)) {
				player = p->settings;
			}
		}

		void restore(BulletHurtbox2D &h) const {
			// Hold old resources until the assignment is complete: their last
			// reference can run a script. No public revive or health signals.
			const auto old_health = std::move(h.hurtbox);

			const auto old_statuses = h.carrier.stack.take_all();
			++h.incarnation;
			h.hurtbox = copy_health(health);
			h.health = h.max_health_seen = health.max_health;
			h.dead = h.death_finished = h.hid_body = h.start_statuses_given = false;
			h.invulnerable_left = h.unhurt_sec = h.flash_left = 0;
			h.touched.clear();
			h.set_hit_filter(Callable());
			h.settle_monitorable();
			h.was_monitorable = monitorable;
			h.set_monitorable(monitorable);
			h.set_monitoring(monitoring);
			h.set_collision_layer(layer);
			h.set_collision_mask(mask);
			h.preview.enabled = preview_enabled;
			h.preview.during_runtime = preview_runtime;
			h.preview.item.z_as_relative = preview_relative;
			h.preview.item.z_index = preview_z;
			h.preview.color = preview_color;
			auto *character = Object::cast_to<BulletCharacter2D>(&h);
			if (!character) {
				return;
			}
			auto &c = *character;
			const auto old_look = std::move(c.look);
			c.gun_layers = guns;
			c.look = look;
			c.blink_hidden = false;
			if (old_look.sprite_frames != look.sprite_frames || old_look.animation != look.animation) {
				c.bake();
			} else {
				c.play_state();
			}
			if (auto *a = Object::cast_to<BulletActor2D>(&c)) {
				a->settings = actor;
				a->reset_life(); // also invalidates each state's use count and cooldown
				a->focused = {};
				a->started = a->dying = a->had_target = a->has_destination = false;
				a->rest = a->limit = a->repath_left = a->dash_from = a->wait = a->offset = 0;
				a->route.clear();
				a->route_target = a->curve_id = 0;
				a->point = 0;
				if (actor.seed) {
					a->rng->set_seed((uint64_t)actor.seed);
				} else {
					a->rng->randomize();
				}
			} else if (auto *p = Object::cast_to<BulletPlayer2D>(&c)) {
				p->settings = player;
				p->drop();
				p->focused = {};
				p->velocity = {};
				p->started = p->pressed = p->toggled = p->firing = p->waiting = false;
				p->lost = 0;
				p->search_left = p->wait = p->blink_time = 0;
			}
		}
	};

	struct Part {
		NodePath path;
		StringName type;
		int children;
		Node::ProcessMode process;
		Transform2D transform;
		Color modulate, self_modulate;
		bool visible = true, relative = true, top_level = false, parent_material = false;
		Ref<Material> material;
		std::unique_ptr<Body> body;
		int z = 0;
		std::unique_ptr<ActorState2D::Settings> state;
		std::vector<std::pair<StringName, Variant>> gun;
		std::vector<StringName> signal_names;
	};
	std::vector<Part> parts;

	void remember(Node *node, Node *root) {
		Part &part = parts.emplace_back();
		part.path = root->get_path_to(node);
		part.type = node->get_class();
		part.children = node->get_child_count();
		part.process = node->get_process_mode();
		if (auto *item = Object::cast_to<Node2D>(node)) {
			part.transform = item->get_transform();
			part.visible = item->is_visible();
			part.modulate = item->get_modulate();
			part.self_modulate = item->get_self_modulate();
			part.z = item->get_z_index();
			part.relative = item->is_z_relative();
			part.top_level = item->is_set_as_top_level();
			part.material = item->get_material();
			part.parent_material = item->get_use_parent_material();
		}
		if (auto *h = Object::cast_to<BulletHurtbox2D>(node)) {
			part.body = std::make_unique<Body>(*h);
		}
		if (auto *s = Object::cast_to<ActorState2D>(node)) {
			part.state = std::make_unique<ActorState2D::Settings>(s->cfg);
		}
		if (auto *gun = Object::cast_to<PatternSpawner2D>(node)) {
			// Both kinds of gun expose their settings through the inspector.
			// ClassDB avoids script getter hooks and custom property lists.
			auto *db = ClassDBSingleton::get_singleton();
			for (StringName type = part.type; !type.is_empty() && type != Node2D::get_class_static(); type = db->get_parent_class(type)) {
				const TypedArray<Dictionary> props = db->class_get_property_list(type, true);
				for (int i = 0; i < props.size(); ++i) {
					const Dictionary prop = props[i];
					const StringName key = prop["name"];
					if ((int64_t)prop["usage"] & PROPERTY_USAGE_STORAGE) {
						part.gun.emplace_back(key, db->class_get_property(gun, key).duplicate(false));
					}
				}
			}
		}
		const int children = part.children;
		for (int i = 0; i < children; ++i) {
			remember(node->get_child(i), root);
		}
	}

	explicit WaveLife2D(BulletCharacter2D &c) {
		remember(&c, &c);
	}

	// The declarations belong to the template, the listeners to each instance.
	// Asking for every signal dictionary on every return costs more than a copy.
	template <typename Visit>
	void outside_connections(BulletCharacter2D &root, Visit visit) {
		for (Part &part : parts) {
			Node *node = &part == &parts.front() ? &root : root.get_node_or_null(part.path);
			if (!node || node->is_queued_for_deletion()) {
				continue;
			}
			if (part.signal_names.empty()) {
				const TypedArray<Dictionary> signals = node->get_signal_list();
				for (int i = 0; i < signals.size(); ++i) {
					part.signal_names.push_back(Dictionary(signals[i])["name"]);
				}
			}
			for (const StringName &name : part.signal_names) {
				if (!node->has_connections(name)) {
					continue;
				}
				const TypedArray<Dictionary> connections = node->get_signal_connection_list(name);
				for (int i = 0; i < connections.size(); ++i) {
					const Callable listener = Dictionary(connections[i])["callable"];
					Node *target = Object::cast_to<Node>(listener.get_object());
					if ((!target || (target != &root && !root.is_ancestor_of(target))) && !native_tree_listener(name, listener)) {
						visit(node->get_instance_id(), name, listener);
					}
				}
			}
		}
	}

	void remember_connections(BulletCharacter2D &root) {
		outside_connections(root, [&](uint64_t id, const StringName &name, const Callable &listener) {
			root.initial_wires.push_back({ id, name, listener });
		});
	}

	void end_connections(BulletCharacter2D &root) {
		// Hold every callable until the walk and all disconnects are over.
		// Dropping the last bound Ref may run user code and remove a sibling.
		using Wire = BulletCharacter2D::WaveWire;
		std::vector<Wire> drop;
		outside_connections(root, [&](uint64_t id, const StringName &name, const Callable &listener) {
			const auto same = [&](const Wire &wire) { return wire.source == id && wire.signal == name && wire.listener == listener; };
			if (std::none_of(root.initial_wires.begin(), root.initial_wires.end(), same)) {
				drop.push_back({ id, name, listener });
			}
		});
		for (const Wire &wire : drop) {
			Object *node = ObjectDB::get_instance(ObjectID(wire.source));
			while (node && node->is_connected(wire.signal, wire.listener)) {
				node->disconnect(wire.signal, wire.listener); // CONNECT_REFERENCE_COUNTED may need several
			}
		}
	}

	bool restore(BulletCharacter2D &c) const {
		const uint64_t id = c.get_instance_id();
		for (const Part &part : parts) {
			if (!detached(id)) {
				return false;
			}
			Node *node = &part == &parts.front() ? &c : c.get_node_or_null(part.path);
			if (!node || node->is_queued_for_deletion() || node->get_class() != part.type || node->get_child_count() != part.children) {
				return false; // a changed scene needs a real copy
			}
			const uint64_t part_id = node->get_instance_id();
			const auto gone = [&]() { return user_code_freed2d(node, part_id) || !detached(id) || (node != &c && !c.is_ancestor_of(node)); };
			if (part.body) {
				part.body->restore(*static_cast<BulletHurtbox2D *>(node));
			} else if (part.state) {
				auto *s = static_cast<ActorState2D *>(node);
				const auto old = std::move(s->cfg);
				s->cfg = *part.state;
			}
			if (gone()) {
				return false;
			}
			if (auto *gun = Object::cast_to<PatternSpawner2D>(node)) {
				gun->restore_settings();
				if (gone()) {
					return false;
				}
				gun->movement_stop(true);
				if (gone()) {
					return false;
				}
				gun->reset_spin_angle();
				auto *db = ClassDBSingleton::get_singleton();
				for (const auto &setting : part.gun) {
					if (gone()) {
						return false;
					}
					if (db->class_get_property(gun, setting.first) != setting.second) {
						db->class_set_property(gun, setting.first, setting.second.duplicate(false));
					}
				}
				if (gone()) {
					return false;
				}
				if (gun->get_movement_enabled() && gun->get_movement_autostart()) {
					gun->set_movement_enabled(false);
					if (gone()) {
						return false;
					}
					gun->set_movement_enabled(true);
					if (gone()) {
						return false;
					}
				}
				gun->reset_shooting();
				if (gone()) {
					return false;
				}
			}
			const TypedArray<StringName> groups = node->get_groups();
			for (int i = 0; i < groups.size(); ++i) {
				const StringName group = groups[i];
				if (!String(group).begins_with("_")) {
					node->remove_from_group(group);
				}
			}
			if (node->get_process_mode() != part.process) {
				node->set_process_mode(part.process);
				if (gone()) {
					return false;
				}
			}
			if (auto *item = Object::cast_to<Node2D>(node)) {
				if (item->get_material() != part.material) {
					item->set_material(part.material);
					if (gone()) {
						return false;
					}
				}
				item->set_use_parent_material(part.parent_material);
				item->set_z_as_relative(part.relative);
				if (item->is_set_as_top_level() != part.top_level) {
					item->set_as_top_level(part.top_level);
					if (gone()) {
						return false;
					}
				}
				item->set_modulate(part.modulate);
				item->set_self_modulate(part.self_modulate);
				item->set_z_index(part.z);
				item->set_transform(part.transform);
				if (gone()) {
					return false;
				}
				item->set_visible(part.visible);
				if (gone()) {
					return false;
				}
			}
		}
		if (auto *a = Object::cast_to<BulletActor2D>(&c)) {
			a->note_state_marks_changed();
		}
		return true;
	}
};

bool BulletWave2D::prepare(size_t what, Node *node) {
	auto *c = Object::cast_to<BulletCharacter2D>(node);
	if (!c) {
		return false;
	}
	auto &pool = templates[what].pool;
	if (!pool) {
		// Not make_shared: its type tag is a GNU unique symbol (14_pitfalls).
		pool = std::shared_ptr<WaveLife2D>(new WaveLife2D(*c));
	}
	return true;
}

void BulletWave2D::remember_connections(size_t what, Node *node) {
	templates[what].pool->remember_connections(*static_cast<BulletCharacter2D *>(node));
}

void BulletWave2D::collect(const Sent &one, Node *node) {
	auto *c = static_cast<BulletCharacter2D *>(node);
	if (c->wave_id != get_instance_id() || (c->get_parent() && c->get_parent() != this)) {
		return;
	}
	if (c->get_parent()) {
		remove_child(c);
	}
	c = detached(one.id);
	if (!c || c->wave_id != get_instance_id()) {
		return;
	}
	templates[one.what].pool->end_connections(*c);
	c = detached(one.id);
	if (!c || c->wave_id != get_instance_id()) {
		return;
	}
	if (!settings.reuse_characters || (settings.max_pooled_characters && pooled >= (size_t)settings.max_pooled_characters)) {
		c->queue_free();
		return;
	}
	templates[one.what].pool->parked.push_back(one.id);
	++pooled;
}

BulletCharacter2D *BulletWave2D::reuse(size_t what, uint64_t token) {
	const auto &pool = templates[what].pool;
	while (pool && !pool->parked.empty() && goes_on(token)) {
		const uint64_t id = pool->parked.back();
		pool->parked.pop_back();
		--pooled;
		auto *c = detached(id);
		if (!c || c->wave_id != get_instance_id()) {
			continue;
		}
		c->wave_id = 0;
		if (pool->restore(*c)) {
			c->set_name(templates[what].name);
			return detached(id);
		}
		if (auto *broken = detached(id)) {
			broken->queue_free();
		}
	}
	return nullptr;
}

void BulletWave2D::trim_pool() {
	if (settings.reuse_characters && !settings.max_pooled_characters) {
		return;
	}
	const size_t limit = settings.reuse_characters ? (size_t)settings.max_pooled_characters : 0;
	for (Template &one : templates) {
		while (pooled > limit && one.pool && !one.pool->parked.empty()) {
			const uint64_t id = one.pool->parked.back();
			one.pool->parked.pop_back();
			--pooled;
			if (auto *c = detached(id); c && c->wave_id == get_instance_id()) {
				c->queue_free();
			}
		}
	}
}

void BulletWave2D::free_pool(Template &one) {
	if (one.pool) {
		for (uint64_t id : one.pool->parked) {
			if (auto *c = detached(id); c && c->wave_id == get_instance_id()) {
				memdelete(c);
			}
		}
	}
}
} // namespace BlastBullets2D
