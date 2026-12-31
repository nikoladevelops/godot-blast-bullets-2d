// BulletSpawner2D (split from bullet_spawner2d.cpp, same class): the Formation
// group. Every bullet a shot fires flies into a slot of the BulletFormation2D
// at formation_path; what happens to it there is the formation's business.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "formation/bullet_formation2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletSpawner2D::set_formation_path(const NodePath &value) {
	if (formation_path == value) {
		return;
	}
	formation_path = value;
	formation_problem_reported = false;
	on_config_changed();
	notify_property_list_changed();
}

void BulletSpawner2D::set_formation_fill_only(bool value) {
	if (formation_fill_only == value) {
		return;
	}
	formation_fill_only = value;
	on_config_changed();
}

BulletFormation2D *BulletSpawner2D::get_formation() const {
	if (formation_path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	BulletFormation2D *formation = Object::cast_to<BulletFormation2D>(get_node_or_null(formation_path));
	return formation != nullptr && !formation->is_queued_for_deletion() ? formation : nullptr;
}

int BulletSpawner2D::formation_room() const {
	const BulletFormation2D *formation = formation_fill_only ? get_formation() : nullptr;
	return formation != nullptr && formation->is_running() ? formation->get_room() : INT32_MAX;
}

void BulletSpawner2D::apply_volley_formation(BulletVolley2D *volley) {
	if (formation_path.is_empty()) {
		return;
	}
	BulletFormation2D *formation = get_formation();
	const char *problem = nullptr;
	if (formation == nullptr) {
		problem = "formation_path does not point at a BulletFormation2D: the bullets fly on their own.";
	} else if (!formation->is_running()) {
		return; // off: it takes nobody in, the bullets fly on their own
	} else if (formation->join_volley(*volley, 0, volley->get_amount_bullets() - 1) < 0) {
		problem = "the formation at formation_path still holds bullets of another BulletFactory2D: the bullets fly on their own.";
	}
	if (problem != nullptr && !formation_problem_reported) {
		formation_problem_reported = true; // once per formation_path
		UtilityFunctions::push_warning(String(get_class()) + " (" + String(get_name()) + "): " + problem);
	}
}

} // namespace BlastBullets2D
