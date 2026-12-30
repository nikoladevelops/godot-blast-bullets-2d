#include "combat/status_carrier2d.hpp"

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "combat/bullet_hurtbox2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/polygon2d.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

bool draws(CanvasItem &item) {
	return Object::cast_to<Sprite2D>(&item) != nullptr || Object::cast_to<AnimatedSprite2D>(&item) != nullptr || Object::cast_to<Polygon2D>(&item) != nullptr || Object::cast_to<MeshInstance2D>(&item) != nullptr || Object::cast_to<TextureRect>(&item) != nullptr || item.has_method("_draw");
}

// A part that has statuses of its own, or bullets.
bool is_apart(Node &node) {
	const BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(&node);
	return (hurtbox != nullptr && hurtbox->draws_itself()) || Object::cast_to<BulletFactory2D>(&node) != nullptr;
}

template <typename F>
void each_below(Node &body, const F &visit) {
	for (int i = 0; i < body.get_child_count(); ++i) {
		Node *child = body.get_child(i);
		if (child != nullptr && !is_apart(*child)) {
			visit(*child);
			each_below(*child, visit);
		}
	}
}

void collect_pictures(Node &body, std::vector<CanvasItem *> &r_found) {
	const auto take = [&](Node &node) {
		CanvasItem *item = Object::cast_to<CanvasItem>(&node);
		if (item != nullptr && draws(*item) && !item->get_use_parent_material()) {
			r_found.push_back(item);
		}
	};
	take(body);
	each_below(body, take);
}

// How many px across a picture is on the screen of the world, 0 when nobody knows.
double width_of(CanvasItem &item) {
	Vector2 size;
	if (const Sprite2D *sprite = Object::cast_to<Sprite2D>(&item)) {
		size = sprite->get_rect().size;
	} else if (const AnimatedSprite2D *animated = Object::cast_to<AnimatedSprite2D>(&item)) {
		const Ref<SpriteFrames> frames = animated->get_sprite_frames();
		if (frames.is_valid() && frames->has_animation(animated->get_animation()) && animated->get_frame() < frames->get_frame_count(animated->get_animation())) {
			const Ref<Texture2D> texture = frames->get_frame_texture(animated->get_animation(), animated->get_frame());
			size = texture.is_valid() ? texture->get_size() : Vector2();
		}
	} else if (const Control *control = Object::cast_to<Control>(&item)) {
		size = control->get_size();
	}
	const Transform2D at = item.get_global_transform();
	const double across = 0.5 * (size.x * (double)at.columns[0].length() + size.y * (double)at.columns[1].length());
	return std::isfinite(across) ? across : 0.0;
}

int drawn_z(CanvasItem *item) {
	int z = 0;
	while (item != nullptr) {
		z += item->get_z_index();
		if (!item->is_z_relative()) {
			break;
		}
		item = Object::cast_to<CanvasItem>(item->get_parent());
	}
	return Math::clamp(z, (int)RenderingServer::CANVAS_ITEM_Z_MIN, (int)RenderingServer::CANVAS_ITEM_Z_MAX - 1);
}

// Who slows a gun, and by how much. Only slowed guns are in here.
using GunRates = std::vector<std::pair<const StatusCarrier2D *, double>>;
std::unordered_map<uint64_t, GunRates> &slowed_by() {
	static std::unordered_map<uint64_t, GunRates> all;
	return all;
}

// Who paints a picture: the last one is seen.
std::unordered_map<uint64_t, std::vector<StatusCarrier2D *>> &painted_by() {
	static std::unordered_map<uint64_t, std::vector<StatusCarrier2D *>> all;
	return all;
}

void forget_painter(uint64_t id, const StatusCarrier2D *who) {
	const auto found = painted_by().find(id);
	if (found != painted_by().end()) {
		auto &list = found->second;
		list.erase(std::remove(list.begin(), list.end(), who), list.end());
		if (list.empty()) {
			painted_by().erase(found);
		}
	}
}

} // namespace

StatusCarrier2D::~StatusCarrier2D() {
	release_guns();
	for (const uint64_t id : worn) {
		forget_painter(id, this);
	}
}

std::vector<CanvasItem *> StatusCarrier2D::pictures_of(Node &body) {
	std::vector<CanvasItem *> found;
	collect_pictures(body, found);
	if (found.empty() && Object::cast_to<CollisionObject2D>(&body) != nullptr && body.get_parent() != nullptr) {
		collect_pictures(*body.get_parent(), found); // the hurtbox of an enemy: the enemy
	}
	return found;
}

StatusSpot2D StatusCarrier2D::spot_of(Node &body) {
	StatusSpot2D spot;
	spot.size = 0.0;
	if (const Node2D *node = Object::cast_to<Node2D>(&body)) {
		spot.at = node->get_global_position();
	} else if (const Control *control = Object::cast_to<Control>(&body)) {
		spot.at = control->get_global_rect().get_center();
	}
	for (CanvasItem *picture : pictures_of(body)) {
		spot.size = std::max(spot.size, width_of(*picture));
		spot.z_index = std::max(spot.z_index, drawn_z(picture) + 1);
	}
	if (!(spot.size > 0.0)) {
		spot.size = 32.0;
	}
	return spot;
}

void StatusCarrier2D::dress(CanvasItem &picture, const Ref<ShaderMaterial> &material) {
	const uint64_t id = (uint64_t)picture.get_instance_id();
	const Ref<Material> has = picture.get_material();
	if (has == material) {
		return;
	}
	if (has.is_valid()) {
		const auto found = painted_by().find(id);
		const bool of_a_status = found != painted_by().end() && std::any_of(found->second.begin(), found->second.end(), [&](const StatusCarrier2D *one) { return one->painter.is_ours(has); });
		if (!of_a_status) {
			worn.erase(std::remove(worn.begin(), worn.end(), id), worn.end());
			forget_painter(id, this);
			if (!refusal_said) {
				refusal_said = true;
				UtilityFunctions::push_warning("BulletStatus2D: ", String(picture.get_name()), " has a material of its own, so the surface of a status can't be painted over it (everything else about the status works).");
			}
			return;
		}
	}
	std::vector<StatusCarrier2D *> &painters = painted_by()[id];
	if (std::find(painters.begin(), painters.end(), this) == painters.end()) {
		painters.push_back(this);
		worn.push_back(id);
	}
	if (painters.back() == this) {
		picture.set_material(material); // (user code: nothing of ours is touched after it)
	}
}

void StatusCarrier2D::undress(uint64_t id) {
	forget_painter(id, this);
	CanvasItem *picture = Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(id)));
	if (picture != nullptr && painter.is_ours(picture->get_material())) {
		const auto found = painted_by().find(id);
		picture->set_material(found != painted_by().end() ? found->second.back()->painter.get_material() : Ref<ShaderMaterial>());
	}
}

void StatusCarrier2D::paint(Node &body, const Color &flash) {
	const Ref<ShaderMaterial> material = painter.material_for(stack, flash);
	if (material.is_null()) {
		take_off();
		return;
	}
	if (!pictures_known) {
		pictures_known = true;
		pictures.clear();
		for (CanvasItem *picture : pictures_of(body)) {
			pictures.push_back((uint64_t)picture->get_instance_id());
		}
	}
	const std::vector<uint64_t> all = pictures; // a node's signal may ask for others
	for (const uint64_t id : all) {
		if (CanvasItem *picture = Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(id)))) {
			dress(*picture, material);
		}
	}
}

void StatusCarrier2D::take_off() {
	if (worn.empty()) {
		pictures_known = false;
		return;
	}
	const std::vector<uint64_t> all = std::move(worn);
	worn.clear();
	pictures_known = false;
	for (const uint64_t id : all) {
		undress(id);
	}
}

bool StatusCarrier2D::throw_bursts(BulletFactory2D &factory, const std::vector<Ref<LookBurst2D>> &bursts, const StatusSpot2D &spot) {
	const BulletFactory2D::LifeWatch watch = factory.watch_life();
	const Vector2 size((real_t)spot.size, (real_t)spot.size);
	for (const Ref<LookBurst2D> &burst : bursts) {
		if (!spot.at.is_finite() || !factory.is_inside_tree()) {
			return true;
		}
		factory.throw_burst(burst, Transform2D(0.0, spot.at), size, Vector2(), Color(1, 1, 1), spot.z_index, 0.0);
		if (watch.died()) {
			return false;
		}
	}
	return true;
}

void StatusCarrier2D::release_guns() {
	for (const uint64_t id : slowed_guns) {
		const auto found = slowed_by().find(id);
		if (found == slowed_by().end()) {
			continue;
		}
		GunRates &rates = found->second;
		rates.erase(std::remove_if(rates.begin(), rates.end(), [&](const auto &one) { return one.first == this; }), rates.end());
		double rate = 1.0;
		for (const auto &one : rates) {
			rate *= one.second;
		}
		if (PatternSpawner2D *gun = Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(id)))) {
			gun->status_fire_rate = std::isfinite(rate) ? rate : 1.0;
		}
		if (rates.empty()) {
			slowed_by().erase(found);
		}
	}
	slowed_guns.clear();
}

void StatusCarrier2D::slow_guns(Node &body, double rate) {
	guns_now.clear();
	if (rate != 1.0) {
		each_below(body, [&](Node &node) {
			if (Object::cast_to<PatternSpawner2D>(&node) != nullptr) {
				guns_now.push_back((uint64_t)node.get_instance_id());
			}
		});
	}
	if (guns_now == slowed_guns && (rate == guns_rate || guns_now.empty())) {
		return;
	}
	release_guns();
	guns_rate = rate;
	slowed_guns.swap(guns_now);
	for (const uint64_t id : slowed_guns) {
		GunRates &rates = slowed_by()[id];
		rates.emplace_back(this, rate);
		double all = 1.0;
		for (const auto &one : rates) {
			all *= one.second;
		}
		Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(id)))->status_fire_rate = std::isfinite(all) ? all : 1.0;
	}
}

} // namespace BlastBullets2D
