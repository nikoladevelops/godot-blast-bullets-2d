// PatternSpawner2D: the Clash group (shared by BulletSpawner2D and
// LaserSpawner2D). Everything a shot fires while clash_enabled is on clashes
// by `clash` (BulletClash2D); the config is shared with what it armed, so the
// switch and the resource reach bullets and beams in flight.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/user_code_scope2d.hpp"

using namespace godot;

namespace BlastBullets2D {

bool PatternSpawner2D::get_clash_enabled() const {
	return clash_enabled;
}

void PatternSpawner2D::set_clash_enabled(bool value) {
	if (clash_enabled == value) {
		return;
	}
	clash_enabled = value;
	apply_clash_config();
	queue_warm_up();
	on_config_changed();
	notify_property_list_changed();
}

Ref<BulletClash2D> PatternSpawner2D::get_clash() const {
	return clash;
}

void PatternSpawner2D::set_clash(const Ref<BulletClash2D> &value) {
	if (clash == value) {
		return;
	}
	// Dropping the old member Ref may destroy a script resource whose
	// PREDELETE frees this spawner: capture the id first.
	const uint64_t self_id = get_instance_id();
	clash = value;
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	apply_clash_config();
	if (user_code_freed2d(this, self_id)) {
		return; // the shared config's own Ref drop freed this spawner
	}
	queue_warm_up();
	on_config_changed();
}

void PatternSpawner2D::apply_clash_config() {
	if (clash_shared == nullptr) {
		return; // nothing armed yet: the first shot copies the settings
	}
	clash_shared->enabled = clash_enabled;
	clash_shared->clash = clash; // the old Ref drops here (callers re-check by id)
}

std::shared_ptr<ClashConfig2D> PatternSpawner2D::clash_config_for_shot() {
	if (!clash_enabled || clash.is_null()) {
		return nullptr;
	}
	if (clash_shared == nullptr) {
		clash_shared = std::shared_ptr<ClashConfig2D>(new ClashConfig2D());
		clash_shared->clash = clash;
		clash_shared->enabled = clash_enabled;
	}
	return clash_shared;
}

} // namespace BlastBullets2D
