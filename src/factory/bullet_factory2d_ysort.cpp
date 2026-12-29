// Y-Sorting: bullets drawn among the children of a y-sorted node, so they pass
// behind and in front of characters and trees by their place on the y axis.

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "laser/laser_volley2d.hpp"
#include "ysort/y_sort_stage2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <iterator>

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::set_y_sort_bullets(bool value) {
	if (y_sort_bullets == value) {
		return;
	}
	y_sort_bullets = value;
	y_sort_warned = false;
	follow_y_sort_root();
}

void BulletFactory2D::set_y_sort_root(const NodePath &value) {
	if (y_sort_root == value) {
		return;
	}
	y_sort_root = value;
	y_sort_warned = false;
	y_sort_root_id = 0;
	follow_y_sort_root();
}

void BulletFactory2D::set_y_sort_step(double value) {
	if (!Math::is_finite(value) || value < 1.0) {
		UtilityFunctions::push_error("BulletFactory2D: y_sort_step must be finite and >= 1, keeping the old value.");
		return;
	}
	if (y_sort_step == value) {
		return;
	}
	y_sort_step = value;
	touch_y_sort();
}

CanvasItem *BulletFactory2D::find_y_sort_root() {
	if (!is_inside_tree()) {
		return nullptr;
	}
	if (!y_sort_root.is_empty()) {
		CanvasItem *named = Object::cast_to<CanvasItem>(get_node_or_null(y_sort_root));
		return named != nullptr && named->is_inside_tree() && named->is_y_sort_enabled() ? named : nullptr;
	}
	for (Node *node = get_parent(); node != nullptr; node = node->get_parent()) {
		CanvasItem *item = Object::cast_to<CanvasItem>(node);
		if (item != nullptr && item->is_y_sort_enabled()) {
			return item;
		}
	}
	return is_y_sort_enabled() ? this : nullptr;
}

CanvasItem *BulletFactory2D::live_y_sort_root() const {
	CanvasItem *root = Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(y_sort_root_id)));
	return root != nullptr && root->is_inside_tree() && root->is_y_sort_enabled() ? root : nullptr;
}

// Runs no user code. Every sweep while the switch is on: the node may leave,
// come later or have its own sorting switched.
void BulletFactory2D::follow_y_sort_root() {
	CanvasItem *root = nullptr;
	if (y_sort_bullets && !is_tearing_down && is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		root = live_y_sort_root();
		if (root == nullptr) {
			root = find_y_sort_root();
		}
	}
	const uint64_t id = root != nullptr ? (uint64_t)root->get_instance_id() : 0;
	if (id != y_sort_root_id) {
		y_sort_root_id = id;
		y_sort_changed = true;
	}
	if (is_y_sorting != (root != nullptr)) {
		is_y_sorting = root != nullptr;
		RenderingServer *rs = RenderingServer::get_singleton();
		const Callable before_frame = callable_mp_safe(this, &BulletFactory2D::y_sort_before_frame);
		if (is_y_sorting) {
			rs->connect("frame_pre_draw", before_frame);
		} else {
			rs->disconnect("frame_pre_draw", before_frame);
		}
		for (BulletVolley2D *volley : all_volleys) {
			if (volley != nullptr) {
				volley->set_y_sorted(is_y_sorting);
			}
		}
		for (LaserVolley2D *laser : all_lasers) {
			if (laser != nullptr) {
				laser->set_y_sorted(is_y_sorting);
			}
		}
		const Node2D *effects = sprite_effects_container.get();
		if (effects != nullptr) {
			y_sort_hide_item2d(effects, is_y_sorting);
		}
	}
	if (!is_y_sorting) {
		drop_y_sort_stage();
		y_sort_changed = false;
	}
}

void BulletFactory2D::warn_without_y_sort_root() {
	if (y_sort_warned || is_y_sorting) {
		return;
	}
	const std::vector<BulletVolley2D *> &living = living_volleys.in_order();
	if (std::none_of(living.begin(), living.end(), [](const BulletVolley2D *volley) { return volley->is_active; })) {
		return; // nothing to sort yet (parked volleys draw nothing)
	}
	y_sort_warned = true;
	UtilityFunctions::push_warning(y_sort_root.is_empty()
					? String("BulletFactory2D: y_sort_bullets is on but no node above the factory has Y Sort Enabled on: the bullets are drawn unsorted. Switch it on for the node that holds your characters and put the factory below it, or point y_sort_root at that node.")
					: "BulletFactory2D: y_sort_bullets is on but y_sort_root (" + String(y_sort_root) + ") names no CanvasItem in the tree with Y Sort Enabled on: the bullets are drawn unsorted.");
}

// There is something new to show: once per drawn frame, however often the world
// ticks and whoever changes it (y_sort_before_frame).
void BulletFactory2D::touch_y_sort() {
	if (!is_y_sorting || y_sort_changed) {
		return;
	}
	y_sort_changed = true;
	if (y_sort_stage != nullptr) {
		y_sort_stage->ask_for_a_frame();
	}
}

// Godot is about to draw: everything has moved by now, tweens too. The bullets
// stand in the world, not in the node they are sorted in: that one moving on
// must not take them along.
void BulletFactory2D::y_sort_before_frame() {
	if (!is_y_sorting || sweep_running || is_iterating_bullets) {
		return;
	}
	const CanvasItem *root = live_y_sort_root();
	if (y_sort_changed || root == nullptr || root->get_global_transform() != y_sort_drawn_from) {
		draw_y_sorted();
	}
}

// Plain reads and RenderingServer calls: no user code.
void BulletFactory2D::draw_y_sorted() {
	y_sort_changed = false;
	if (!is_y_sorting || is_tearing_down) {
		return;
	}
	CanvasItem *root = live_y_sort_root();
	if (root == nullptr) {
		follow_y_sort_root(); // gone since the sweep began
		if (!is_y_sorting) {
			return;
		}
		y_sort_changed = false;
		root = live_y_sort_root();
	}
	const uint64_t begun = Time::get_singleton()->get_ticks_usec();
	++y_sort_drawings;
	if (y_sort_stage == nullptr) {
		y_sort_stage.reset(new YSortStage2D());
	}
	const Transform2D place = root->get_global_transform();
	y_sort_drawn_from = place;
	const bool has_size = is_transform_invertible_safe2d(place);
	y_sort_stage->begin(root->get_canvas_item(), has_size ? place.affine_inverse() : Transform2D(), y_sort_step);
	if (has_size) {
		// Forward+ and Mobile read a node's modulate as sRGB in an HDR viewport,
		// but take the colors of a MultiMesh as they are.
		const Viewport *viewport = root->get_viewport();
		const bool to_linear = viewport != nullptr && viewport->is_using_hdr_2d() && RenderingServer::get_singleton()->get_current_rendering_method() != String("gl_compatibility");
		// The newer ones over the older ones, whoever came out of the pool.
		const auto is_older = [](const auto *a, const auto *b) { return a->life_number < b->life_number; };
		y_sort_volleys.clear();
		for (BulletVolley2D *volley : living_volleys.in_order()) {
			if (volley->is_active) {
				y_sort_volleys.push_back(volley);
			}
		}
		std::sort(y_sort_volleys.begin(), y_sort_volleys.end(), is_older);
		for (BulletVolley2D *volley : y_sort_volleys) {
			volley->draw_y_sorted(*y_sort_stage, y_sort_stage->from_canvas(), to_linear);
		}
		y_sort_lasers.clear();
		for (LaserVolley2D *laser : living_lasers.in_order()) {
			if (laser->active) {
				y_sort_lasers.push_back(laser);
			}
		}
		std::sort(y_sort_lasers.begin(), y_sort_lasers.end(), is_older);
		for (const LaserVolley2D *laser : y_sort_lasers) {
			laser->draw_y_sorted(*y_sort_stage, y_sort_stage->from_canvas());
		}
		const Node2D *effects = sprite_effects_container.get();
		if (effects != nullptr) {
			y_sort_hide_item2d(effects, true); // new, or a script showed it again
			if (effects->is_visible_in_tree()) {
				const TextureSettings2D settings = TextureSettings2D::of(effects);
				const Color tint = effects->get_modulate() * effects->get_self_modulate();
				for (std::vector<FXOneShotBake> *bakes : { &fx_bakes, &fx_manual_bakes }) {
					for (const FXOneShotBake &bake : *bakes) {
						draw_y_sorted_effects(bake, tint, settings, to_linear);
					}
				}
				if (looks != nullptr) {
					looks->draw_y_sorted(*y_sort_stage, settings);
				}
			}
		}
	}
	y_sort_stage->show();
	keep_y_sort_farewells();
	y_sort_stage->set_usec(Time::get_singleton()->get_ticks_usec() - begun);
}

void BulletFactory2D::draw_y_sorted_effects(const FXOneShotBake &bake, const Color &tint, const TextureSettings2D &settings, bool to_linear) {
	if (bake.active_count <= 0) {
		return;
	}
	const size_t slots = bake.slots.size();
	y_sort_effect_floats.resize(slots * 12);
	y_sort_effect_places.resize(slots * 8);
	y_sort_effect_offsets.resize(slots);
	for (size_t s = 0; s < bake.shards.size(); ++s) {
		const FXShard2D *shard = bake.shards[s].get();
		if (shard == nullptr || !shard->is_visible()) {
			continue;
		}
		y_sort_effect_slots.clear();
		for (size_t i = 0; i < slots; ++i) {
			const FXOneShotSlot &slot = bake.slots[i];
			if (!slot.active || slot.last_shard != (int)s) {
				continue;
			}
			const Transform2D shown = slot.fixed.rotated_local(slot.spin);
			if (!shown.is_finite()) {
				continue;
			}
			y_sort_effect_slots.push_back((int)i);
			float *w = y_sort_effect_floats.data() + i * 12;
			write_multimesh_transform2d(w, shown);
			w[8] = slot.tint.r;
			w[9] = slot.tint.g;
			w[10] = slot.tint.b;
			w[11] = slot.tint.a;
			y_sort_effect_places[i * 8 + 3] = slot.place.x;
			y_sort_effect_places[i * 8 + 7] = slot.place.y;
			y_sort_effect_offsets[i] = slot.y_sort_offset;
		}
		YSortSource2D source;
		source.floats = y_sort_effect_floats.data();
		source.bullets = &y_sort_effect_slots;
		source.stride = 12;
		source.has_colors = true;
		source.to_root = y_sort_stage->from_canvas();
		source.tint = tint * shard->modulate;
		if (to_linear) {
			source.tint = source.tint.srgb_to_linear();
		}
		source.places = y_sort_effect_places.data();
		source.offsets = y_sort_effect_offsets.data();
		int hint = -1;
		YSortLook2D look = y_sort_stage->look_of(*shard, YSortKind2D::EFFECT, 0, true, settings);
		y_sort_stage->add(look, source, hint);
	}
}

void BulletFactory2D::drop_y_sort_stage() {
	if (y_sort_stage != nullptr) {
		y_sort_stage->clear();
		keep_y_sort_farewells();
		y_sort_stage.reset();
	}
}

// A material or texture may be a script's: letting go of the last one runs its
// farewell, which must not find the plugin in the middle of a drawing.
void BulletFactory2D::keep_y_sort_farewells() {
	std::vector<YSortLook2D> left = y_sort_stage->take_farewells();
	if (left.empty()) {
		return;
	}
	if (y_sort_farewells.empty()) {
		callable_mp_safe(this, &BulletFactory2D::say_y_sort_farewells).call_deferred();
	}
	y_sort_farewells.insert(y_sort_farewells.end(), std::make_move_iterator(left.begin()), std::make_move_iterator(left.end()));
}

void BulletFactory2D::say_y_sort_farewells() {
	if (!y_sort_farewells.empty()) {
		guarded_user_call2d(this, emit_guard, [&]() {
			const std::vector<YSortLook2D> gone = std::move(y_sort_farewells);
			y_sort_farewells.clear();
		});
	}
}

// Out of the tree or torn down: the rows hang below a node that stays.
void BulletFactory2D::drop_y_sort() {
	drop_y_sort_stage();
	y_sort_root_id = 0;
	y_sort_changed = is_y_sorting;
}

// Without a window Godot draws no frames: whoever looks at the rows sees them
// like the next one would.
Dictionary BulletFactory2D::debug_get_y_sort_stats() {
	y_sort_before_frame();
	const YSortStage2D::Stats stats = y_sort_stage != nullptr ? y_sort_stage->get_stats() : YSortStage2D::Stats();
	Dictionary out;
	out["active"] = is_y_sorting;
	out["root"] = is_y_sorting ? live_y_sort_root() : nullptr;
	out["looks"] = stats.looks;
	out["rows"] = stats.rows;
	out["bullets"] = stats.bullets;
	out["triangles"] = stats.triangles;
	out["usec"] = stats.usec;
	out["drawings"] = y_sort_drawings;
	return out;
}

TypedArray<Dictionary> BulletFactory2D::debug_get_y_sort_rows() {
	y_sort_before_frame();
	return y_sort_stage != nullptr ? y_sort_stage->describe() : TypedArray<Dictionary>();
}

} // namespace BlastBullets2D
