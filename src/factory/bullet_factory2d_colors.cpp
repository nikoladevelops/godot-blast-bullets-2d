// The colors of everything drawn with a MultiMesh follow the HDR 2D switch of
// the viewport (core/instance_color2d.hpp): converted where they are written,
// and once more for all that is in the air when the switch changes.

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/instance_color2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "look/look_renderer2d.hpp"

using namespace godot;

namespace BlastBullets2D {

// Once per drawn frame (paused too: the switch may sit in a pause menu) and per
// sweep. Runs no user code.
void BulletFactory2D::follow_color_space() {
	if (is_tearing_down || is_iterating_bullets) {
		return;
	}
	// Sorted bullets are drawn below the node they are sorted in.
	const CanvasItem *root = is_y_sorting ? live_y_sort_root() : nullptr;
	const bool linear = takes_linear_colors2d(root != nullptr ? root : this);
	if (linear == linear_colors) {
		return;
	}
	linear_colors = linear;
	for (BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr) {
			volley->follow_color_space();
		}
	}
	for (std::vector<FXOneShotBake> *bakes : { &fx_bakes, &fx_manual_bakes }) {
		for (FXOneShotBake &bake : *bakes) {
			for (size_t i = 0; i < bake.slots.size(); ++i) {
				const FXOneShotSlot &slot = bake.slots[i];
				if (slot.active && slot.last_shard >= 0 && slot.last_shard < (int)bake.shards.size() && bake.shards[slot.last_shard] != nullptr) {
					bake.shard_multimesh(slot.last_shard)->set_instance_color((int)i, instance_color2d(slot.tint, linear));
				}
			}
		}
	}
	if (looks != nullptr) {
		looks->follow_color_space(linear);
	}
	touch_y_sort();
}

} // namespace BlastBullets2D
