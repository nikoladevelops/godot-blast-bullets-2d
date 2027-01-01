// Factory-owned sprite effects: one-shot effect bakes (spawn/hit/destroy/bounce/
// clear flashes) fired by volleys or by spawn_layer_effect, aged every physics
// frame. Volley trails live on the volley (bullet_volley2d_effects.cpp).

#include "core/color_math2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/emit_guard2d.hpp"
#include "core/instance_color2d.hpp"
#include "core/upright_quad2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "core/warn_once2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"

using namespace godot;

namespace BlastBullets2D {

//// SPRITE EFFECT (ONE-SHOT) MANAGER ////

// Zero-scale hide for effect instances (Transform2D has no
// (rotation, position, scale) constructor in godot-cpp).
static const Transform2D FX_HIDDEN_TRANSF = Transform2D(0.0, Vector2(0, 0)).scaled(Vector2(0, 0));

static double fx_clamp01(double v) {
	return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

// Ring size for one-shot bakes: explicit caps win, 0 means auto (one slot
// per bullet plus margin, 32 floor). Clamped hard: a misconfigured layer
// can never preallocate unbounded memory.
static constexpr int FX_MAX_RING_SIZE = 4096;
static int fx_ring_size_for_layer(const Ref<EffectLayerData2D> &layer, int amount_bullets) {
	if (layer.is_valid() && layer->max_instances > 0) {
		return Math::clamp(layer->max_instances, 1, FX_MAX_RING_SIZE);
	}
	return Math::clamp(Math::max(32, 2 * Math::min(amount_bullets, FX_MAX_RING_SIZE)), 1, FX_MAX_RING_SIZE);
}

// A manual bake on the auto size (max_instances 0) has nothing to size its
// ring by: it starts at this many slots and doubles while the oldest slot is
// still playing, so a burst of explosions never cuts off running ones.
static constexpr int FX_MANUAL_RING_START = 64;
static int fx_manual_ring_start(const Ref<EffectLayerData2D> &layer) {
	return fx_ring_size_for_layer(layer, FX_MANUAL_RING_START / 2);
}

// Continuous spin: rewrites the slot transform every frame from the fixed
// base pose plus spin at the slot's age (no-op when spin is 0, so static
// layers keep their write-once behavior). last_angle mirrors the write
// for debug (same headless-readback caveat as colors).
static void fx_apply_slot_spin(BulletFactory2D::FXOneShotBake &bake, int slot_index, double age, Node2D *container) {
	if (bake.layer.is_null() || bake.layer->spin_degrees_per_sec == 0.0 || !Math::is_finite(bake.layer->spin_degrees_per_sec) || !Math::is_finite(age)) {
		return;
	}
	if (slot_index < 0 || slot_index >= (int)bake.slots.size()) {
		return;
	}
	BulletFactory2D::FXOneShotSlot &slot = bake.slots[slot_index];
	if (!slot.active || slot.last_shard < 0 || slot.last_shard >= (int)bake.shards.size() || bake.shards[slot.last_shard] == nullptr) {
		return;
	}
	if (!slot.fixed.is_finite()) {
		return;
	}
	const float spin = (float)Math::fposmod(bake.layer->spin_degrees_per_sec * Math::PI / 180.0 * age, Math::TAU);
	Transform2D spun = slot.fixed.rotated_local(spin);
	if (!spun.get_origin().is_finite()) {
		return;
	}
	Transform2D local = spun;
	if (container != nullptr) {
		const Transform2D node_global = container->get_global_transform();
		if (BulletVolley2D::is_transform_invertible_safe(node_global)) {
			local = node_global.affine_inverse() * spun;
		}
	}
	if (!local.get_origin().is_finite()) {
		return;
	}
	bake.shard_multimesh(slot.last_shard)->set_instance_transform_2d(slot_index, local);
	slot.spin = spin;
	slot.last_angle = spun.get_rotation();
	slot.angle_shard = slot.last_shard;
}

// Per-instance ramp sampling plus fade envelope (no-op without either):
// tint-over-life for one-shots, loop-phase tint for trails. Shard
// self_modulate multiplies on top, exactly like CanvasItem modulate chains.
// Trails never reach here with fades (their layers ignore the knobs, so a
// trail tick stays the pure ramp path it always was). `fresh`: the slot just
// started on its shard (a fire, a frame change): without a ramp or fade it
// is written its own modulate (white unless spawn_layer_effect got one),
// never the tint an earlier effect left in that instance.
static void fx_refresh_slot_color(BulletFactory2D::FXOneShotBake &bake, int slot_index, double age, bool linear, bool fresh = false) {
	if (bake.layer.is_null()) {
		return;
	}
	const bool has_ramp = !bake.layer->color_ramp.is_null() && bake.anim.total > 0.0;
	const bool has_fade = (bake.layer->fade_in_sec > 0.0 || bake.layer->fade_out_sec > 0.0) && Math::is_finite(age) && bake.anim.total > 0.0;
	if (!has_ramp && !has_fade && !fresh) {
		return;
	}
	if (slot_index < 0 || slot_index >= (int)bake.slots.size()) {
		return;
	}
	BulletFactory2D::FXOneShotSlot &slot = bake.slots[slot_index];
	if (!slot.active || slot.last_shard < 0 || slot.last_shard >= (int)bake.shards.size() || bake.shards[slot.last_shard] == nullptr) {
		return;
	}
	Color tint = slot.modulate;
	if (has_ramp) {
		const Color sampled = bake.layer->color_ramp->sample((float)fx_clamp01(age / bake.anim.total));
		// A NaN/Inf ramp point would land in the instance color: white stands.
		if (color_is_finite2d(sampled)) {
			tint *= sampled;
		}
	}
	if (has_fade) {
		double alpha = 1.0;
		if (bake.layer->fade_in_sec > 0.0 && age < bake.layer->fade_in_sec) {
			alpha = age / bake.layer->fade_in_sec;
		}
		const double remaining = bake.anim.total - age;
		if (bake.layer->fade_out_sec > 0.0 && remaining < bake.layer->fade_out_sec) {
			const double out_alpha = remaining / bake.layer->fade_out_sec;
			if (out_alpha < alpha) {
				alpha = out_alpha;
			}
		}
		tint.a *= (float)Math::clamp(alpha, 0.0, 1.0);
	}
	bake.shard_multimesh(slot.last_shard)->set_instance_color(slot_index, instance_color2d(tint, linear));
	slot.tint = tint;
	slot.tint_shard = slot.last_shard;
}

Vector2 BulletFactory2D::fx_quad_size_for_texture(const Ref<Texture2D> &tex) {
	return frame_draw_size2d(tex, Vector2(32, 32));
}

std::unique_ptr<FXShard2D> BulletFactory2D::fx_create_shard(CanvasItem *parent, const Ref<Texture2D> &tex, const Vector2 &quad_size, const Ref<Material> &mat, const Color &col, int z, bool z_rel, int vis, int light, int instance_count, bool with_colors, bool fill) {
	Ref<MultiMesh> mm;
	mm.instantiate();
	mm->set_transform_format(MultiMesh::TRANSFORM_2D);
	if (with_colors) {
		mm->set_use_colors(true);
	}
	mm->set_mesh(make_upright_quad2d(quad_size));
	// Same never-cull box as the bullet volleys: effects live all over the level.
	mm->set_custom_aabb(never_culled_aabb2d());
	mm->set_instance_count(Math::max(1, instance_count));
	for (int i = 0; fill && i < mm->get_instance_count(); ++i) {
		mm->set_instance_transform_2d(i, FX_HIDDEN_TRANSF);
		if (with_colors) {
			mm->set_instance_color(i, Color(1, 1, 1, 1));
		}
	}
	// A canvas item, never a node: creating, showing and hiding it runs no
	// user code (no node_added, no visibility_changed), and no script can
	// free it. It opts out of the engine's interpolation like the node did
	// (the plugin interpolates the instance writes itself).
	std::unique_ptr<FXShard2D> shard(new FXShard2D());
	shard->multimesh = mm;
	shard->texture = tex;
	shard->material = mat;
	shard->modulate = col;
	shard->quad_size = quad_size;
	shard->z_index = z;
	shard->z_as_relative = z_rel;
	shard->visibility_layer = vis;
	shard->light_mask = light;
	shard->create(parent);
	return shard;
}

Ref<Texture2D> BulletFactory2D::debug_read_frame(const Ref<Texture2D> &texture, bool whiten) {
	if (texture.is_null()) {
		UtilityFunctions::push_error("BulletFactory2D.debug_read_frame: texture is null.");
		return Ref<Texture2D>();
	}
	FrameImageReader2D reader;
	return whiten ? frame_cache.whitened(texture, reader) : frame_cache.drawable(texture, reader);
}

void BulletFactory2D::fx_ensure_effects_container() {
	if (sprite_effects_container.get() != nullptr) {
		return;
	}
	// First use, or a script freed the container (and the shards with it):
	// make a new one. Bakes whose shards died stay invisible until they are
	// registered again (their volley's next life); manual bakes rebuild.
	Node2D *container = memnew(Node2D);
	sprite_effects_container.set(container);
	container->set_name("SpriteEffectsContainer");
	// Same opt-out as the volley (bullet_volley2d.cpp): shards inherit this
	// mode, and without the opt-out every one-shot instance write lerps.
	container->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
	run_user_code2d([&]() { add_child(container); });
}

// Frees one bake's shards (their canvas items go with them) and drops the
// record. Runs no user code, so teardown and reseed paths share it.
void BulletFactory2D::fx_erase_bake(FXOneShotBake &bake) {
	bake.shards.clear();
	bake.shard_multimeshes.clear();
	bake.slots.clear();
	bake.anim.clear();
	bake.active_count = 0;
	bake.ring_cursor = 0;
}

bool BulletFactory2D::fx_register_volley_bake(uint64_t volley_id, int layer_index, const Ref<EffectLayerData2D> &layer, int amount_bullets) {
	if (volley_id == 0 || layer.is_null() || !layer->enabled) {
		return false;
	}
	if (layer->trigger == EFFECT_TRAIL_FOLLOW) {
		return false;
	}
	fx_unregister_volley_bake(volley_id, layer_index);
	fx_ensure_effects_container();
	if (sprite_effects_container.get() == nullptr) {
		UtilityFunctions::push_error("BulletFactory2D: sprite effects container missing, one-shot layer not registered.");
		return false;
	}
	FXOneShotBake bake;
	if (!layer->bake_effect_animation(layer->animation, &frame_cache, bake.anim)) {
		return false;
	}
	bake.volley_id = volley_id;
	bake.layer_index = layer_index;
	bake.layer = layer;
	const int ring = fx_ring_size_for_layer(layer, amount_bullets);
	bake.slots.assign(ring, FXOneShotSlot());
	const std::vector<Ref<Texture2D>> &frames = bake.anim.frames;
	// Shards are canvas items: building them runs no user code.
	Node2D *container = sprite_effects_container.get();
	for (size_t f = 0; f < frames.size(); ++f) {
		bake.add_shard(fx_create_shard(container, frames[f], fx_quad_size_for_texture(frames[f]), layer->material, layer->self_modulate, layer->z_index, layer->z_as_relative, layer->visibility_layer, layer->light_mask, ring, true));
	}
	fx_bakes.push_back(std::move(bake));
	return true;
}

void BulletFactory2D::fx_unregister_volley(uint64_t volley_id) {
	fx_unregister_volley_bake(volley_id, -1);
}

void BulletFactory2D::fx_unregister_volley_bake(uint64_t volley_id, int layer_index) {
	// The bakes hold their layers: moved out first (the erase then drops
	// nothing mid-move), dropped from a local under the guard (a script
	// layer's PREDELETE freeing this factory is refused, then queued).
	std::vector<FXOneShotBake> dropped;
	for (size_t i = 0; i < fx_bakes.size();) {
		if (fx_bakes[i].volley_id == volley_id && (layer_index < 0 || fx_bakes[i].layer_index == layer_index)) {
			fx_erase_bake(fx_bakes[i]);
			dropped.push_back(std::move(fx_bakes[i]));
			fx_bakes.erase(fx_bakes.begin() + i);
		} else {
			++i;
		}
	}
	if (!dropped.empty()) {
		guarded_user_call2d(this, emit_guard, [&]() { dropped.clear(); });
	}
}

void BulletFactory2D::fx_unregister_all_bakes() {
	for (size_t i = 0; i < fx_bakes.size(); ++i) {
		fx_erase_bake(fx_bakes[i]);
	}
	for (size_t i = 0; i < fx_manual_bakes.size(); ++i) {
		fx_erase_bake(fx_manual_bakes[i]);
	}
	// The bakes hold their layers: the last Ref's script PREDELETE is user
	// code that may free this factory. They drop from locals, after every
	// write, under the guard (a free is refused, then queue_free).
	std::vector<FXOneShotBake> dropped_bakes;
	dropped_bakes.swap(fx_bakes);
	std::vector<FXOneShotBake> dropped_manual;
	dropped_manual.swap(fx_manual_bakes);
	fx_clock = 0.0;
	guarded_user_call2d(this, emit_guard, [&]() {
		dropped_bakes.clear();
		dropped_manual.clear();
	});
}

// Shared fire path for volley triggers and the manual hatch: chance gate,
// ring allocate (recycling the oldest slot), pose compose with layer
// offset plus randomization, first-frame write. `scale` and `modulate` belong
// to this one play (spawn_layer_effect): the scale grows the offset with the
// art. Returns the slot index.
int BulletFactory2D::fx_fire_into_bake(FXOneShotBake &bake, const Transform2D &at, float scale, const Color &modulate, double y_sort_offset) {
	if (bake.layer.is_null() || bake.anim.empty() || bake.shards.empty() || bake.slots.empty() || !(bake.anim.total > 0.0)) {
		return -1;
	}
	if (!at.get_origin().is_finite() || !Math::is_finite(at.get_rotation())) {
		return -1;
	}
	EffectLayerData2D *layer = bake.layer.ptr();
	debugger_first_draw(layer->material, DrawnAs2D::COLORED_BULLETS, layer->material.ptr());
	if (layer->trigger_chance < 1.0) {
		if (!Math::is_finite((double)layer->trigger_chance) || CosmeticRng2D::randf() > layer->trigger_chance) {
			return -1;
		}
	}
	FXOneShotSlot &slot = bake.slots[bake.ring_cursor];
	const int slot_index = bake.ring_cursor;
	bake.ring_cursor = (bake.ring_cursor + 1) % (int)bake.slots.size();
	if (slot.active && slot.last_shard >= 0 && slot.last_shard < (int)bake.shards.size() && bake.shards[slot.last_shard] != nullptr) {
		bake.shard_multimesh(slot.last_shard)->set_instance_transform_2d(slot_index, FX_HIDDEN_TRANSF);
	} else if (!slot.active) {
		++bake.active_count;
	}
	Transform2D t(at.get_rotation(), at.get_origin() + (layer->offset * scale).rotated(at.get_rotation()));
	if (Math::is_finite(layer->rotation_degrees) && layer->rotation_degrees != 0.0) {
		t = t.rotated_local(layer->rotation_degrees * Math::PI / 180.0);
	}
	if (layer->randomize_rotation) {
		t = t.rotated_local(CosmeticRng2D::randf_range(0.0f, (float)Math::TAU));
	}
	Vector2 s = layer->scale;
	if (!s.is_finite()) {
		s = Vector2(1, 1);
	}
	// Any range is applied (a fixed pair too); only the default (1, 1) is off
	// and draws nothing from the cosmetic generator.
	if (layer->random_scale_max >= layer->random_scale_min && !(layer->random_scale_min == 1.0 && layer->random_scale_max == 1.0) && Math::is_finite(layer->random_scale_min) && Math::is_finite(layer->random_scale_max)) {
		const float mul = layer->random_scale_min == layer->random_scale_max ? (float)layer->random_scale_min : CosmeticRng2D::randf_range((float)layer->random_scale_min, (float)layer->random_scale_max);
		if (Math::is_finite((double)mul) && mul > 0.0f) {
			s *= mul;
		}
	}
	s *= scale;
	if (s.is_finite()) {
		t = t.scaled_local(s);
	}
	slot.fixed = t;
	slot.place = at.get_origin();
	slot.y_sort_offset = (float)(y_sort_offset + layer->y_sort_offset);
	slot.modulate = modulate;
	slot.birth = fx_clock;
	slot.birth_sweep = sweep_counter;
	slot.birth_needs_rebase = (fx_aged_sweep != sweep_counter);
	slot.duration = bake.anim.total;
	slot.start_age = (layer->random_start_frame && bake.anim.total > 0.0) ? (double)CosmeticRng2D::randf_range(0.0f, (float)bake.anim.total) : 0.0;
	slot.active = true;
	const int frame = bake.anim.frame_at_looped(slot.start_age);
	slot.last_shard = frame;
	// Spin starts at the slot's own age (usually 0): the written pose is
	// the base spun forward, and last_angle mirrors it for debug.
	Transform2D spun = t;
	slot.spin = 0.0f;
	if (layer->spin_degrees_per_sec != 0.0 && Math::is_finite(layer->spin_degrees_per_sec) && Math::is_finite(slot.start_age)) {
		slot.spin = (float)Math::fposmod(layer->spin_degrees_per_sec * Math::PI / 180.0 * slot.start_age, Math::TAU);
		spun = spun.rotated_local(slot.spin);
	}
	slot.last_angle = spun.is_finite() ? spun.get_rotation() : t.get_rotation();
	if (frame >= 0 && frame < (int)bake.shards.size() && bake.shards[frame] != nullptr) {
		Transform2D local = spun;
		if (const Node2D *container = sprite_effects_container.get()) {
			const Transform2D node_global = container->get_global_transform();
			if (BulletVolley2D::is_transform_invertible_safe(node_global)) {
				// MUST convert the SPUN pose, matching the aging path
				// (fx_apply_slot_spin). Converting the unspun base here wrote a
				// pose that disagreed with slot.last_angle and with every
				// later frame, so a spinning one-shot visibly snapped by
				// spin * start_age on its second frame.
				local = node_global.affine_inverse() * spun;
			}
		}
		if (local.get_origin().is_finite()) {
			bake.shard_multimesh(frame)->set_instance_transform_2d(slot_index, local);
			slot.angle_shard = frame;
			fx_refresh_slot_color(bake, slot_index, slot.start_age, linear_colors, true);
			// A canvas item: showing it runs no user code.
			FXShard2D *shard = bake.shards[frame].get();
			if (!shard->is_visible()) {
				shard->set_visible(true);
			}
		}
	}
	touch_y_sort();
	return slot_index;
}

// Doubles a manual bake's ring: the shards' MultiMeshes are resized (which
// empties them), every playing slot keeps its index and is written back at
// its pose, spin and tint. O(slots x frames), amortized O(1) per effect.
void BulletFactory2D::fx_grow_manual_ring(FXOneShotBake &bake) {
	const int old_size = (int)bake.slots.size();
	const int new_size = Math::min(old_size * 2, FX_MAX_RING_SIZE);
	if (new_size <= old_size) {
		return;
	}
	for (size_t f = 0; f < bake.shards.size(); ++f) {
		MultiMesh *mm = bake.shards[f] != nullptr ? bake.shard_multimesh((int)f) : nullptr;
		if (mm == nullptr) {
			continue;
		}
		mm->set_instance_count(new_size);
		for (int i = 0; i < new_size; ++i) {
			mm->set_instance_transform_2d(i, FX_HIDDEN_TRANSF);
			mm->set_instance_color(i, Color(1, 1, 1, 1));
		}
	}
	bake.slots.resize(new_size);
	Transform2D to_container;
	if (const Node2D *container = sprite_effects_container.get()) {
		const Transform2D node_global = container->get_global_transform();
		if (BulletVolley2D::is_transform_invertible_safe(node_global)) {
			to_container = node_global.affine_inverse();
		}
	}
	for (int i = 0; i < old_size; ++i) {
		const FXOneShotSlot &slot = bake.slots[i];
		if (!slot.active || slot.last_shard < 0 || slot.last_shard >= (int)bake.shards.size() || bake.shards[slot.last_shard] == nullptr) {
			continue;
		}
		const Transform2D shown = to_container * slot.fixed.rotated_local(slot.spin);
		if (shown.get_origin().is_finite()) {
			bake.shard_multimesh(slot.last_shard)->set_instance_transform_2d(i, shown);
			bake.shard_multimesh(slot.last_shard)->set_instance_color(i, instance_color2d(slot.tint, linear_colors));
		}
	}
	bake.ring_cursor = old_size; // the first new slot
}

int BulletFactory2D::fx_fire_manual(FXOneShotBake &bake, const Transform2D &at, float scale, const Color &modulate, double y_sort_offset) {
	if (bake.layer->max_instances <= 0 && !bake.slots.empty() && bake.slots[bake.ring_cursor].active) {
		fx_grow_manual_ring(bake);
	}
	return fx_fire_into_bake(bake, at, scale, modulate, y_sort_offset);
}

void BulletFactory2D::fx_fire(uint64_t volley_id, int layer_index, const Transform2D &at, double y_sort_offset) {
	if (volley_id == 0) {
		return;
	}
	for (size_t i = 0; i < fx_bakes.size(); ++i) {
		if (fx_bakes[i].volley_id == volley_id && fx_bakes[i].layer_index == layer_index) {
			fx_fire_into_bake(fx_bakes[i], at, 1.0f, Color(1, 1, 1, 1), y_sort_offset);
			return;
		}
	}
}

void BulletFactory2D::age_fx_effects(double delta) {
	if (!Math::is_finite(delta) || delta < 0.0) {
		return;
	}
	fx_clock += delta;
	fx_last_delta = delta;
	fx_aged_sweep = sweep_counter;
	if (is_y_sorting && get_active_effect_count() > 0) {
		touch_y_sort(); // the next frame of an animation, or its end
	}
	// Index loops with per-access size (same pattern as the timer loops):
	// user code never runs here, but manual-hatch registration can append
	// bakes from any GDScript context, so never hold a reference across it.
	for (size_t b = 0; b < fx_bakes.size(); ++b) {
		// Shared worker with the manual bakes below: one maintenance point
		// for slot aging + occupancy. Index loop (not a reference held
		// across calls): aging never grows the vector itself.
		age_fx_bake(fx_bakes[b]);
	}
	for (size_t m = 0; m < fx_manual_bakes.size();) {
		FXOneShotBake &bake = fx_manual_bakes[m];
		age_fx_bake(bake);
		// Idle and held only by this bake: the layer is gone from the game.
		if (bake.active_count <= 0 && bake.layer.is_valid() && bake.layer->get_reference_count() == 1) {
			// The erase drops the layer's last Ref: a scripted layer's
			// PREDELETE is user code that may free this factory. It runs on
			// a local under the guard (refused, then queue_free), never in
			// the middle of the vector's own erase.
			Ref<EffectLayerData2D> dropped = bake.layer;
			fx_erase_bake(bake);
			fx_manual_bakes.erase(fx_manual_bakes.begin() + (int64_t)m);
			guarded_user_call2d(this, emit_guard, [&]() { dropped.unref(); });
			continue;
		}
		++m;
	}
}

void BulletFactory2D::age_fx_bake(FXOneShotBake &bake) {
	if (bake.active_count <= 0 || bake.slots.empty() || bake.shards.empty()) {
		return;
	}
	Node2D *container = sprite_effects_container.get();
	for (size_t s = 0; s < bake.slots.size(); ++s) {
		FXOneShotSlot &slot = bake.slots[s];
		if (!slot.active) {
			continue;
		}
		if (slot.birth_sweep == sweep_counter) {
			if (slot.birth_needs_rebase) {
				slot.birth += fx_last_delta;
				slot.birth_needs_rebase = false;
			}
			continue; // born this sweep: shows frame zero, ages next sweep
		}
		const double age = slot.start_age + (fx_clock - slot.birth);
		if (!Math::is_finite(age) || age >= slot.duration) {
			if (slot.last_shard >= 0 && slot.last_shard < (int)bake.shards.size() && bake.shards[slot.last_shard] != nullptr) {
				bake.shard_multimesh(slot.last_shard)->set_instance_transform_2d((int)s, FX_HIDDEN_TRANSF);
			}
			slot.active = false;
			slot.last_shard = -1;
			--bake.active_count;
			if (bake.active_count < 0) {
				bake.active_count = 0;
			}
			continue;
		}
		if (age < 0.0) {
			continue;
		}
		// The frame first: the tint and the spin below land on the shard
		// the slot shows now (a frame change once wrote them to the old one
		// and left the new instance unspun and with a stale tint).
		const int frame = bake.anim.frame_at_looped(age);
		bool fresh = false;
		if (frame != slot.last_shard && frame >= 0 && frame < (int)bake.shards.size()) {
			fresh = true;
			if (slot.last_shard >= 0 && slot.last_shard < (int)bake.shards.size() && bake.shards[slot.last_shard] != nullptr) {
				bake.shard_multimesh(slot.last_shard)->set_instance_transform_2d((int)s, FX_HIDDEN_TRANSF);
			}
			slot.last_shard = frame;
			if (bake.shards[frame] != nullptr) {
				Transform2D local = slot.fixed;
				if (container != nullptr) {
					const Transform2D node_global = container->get_global_transform();
					if (BulletVolley2D::is_transform_invertible_safe(node_global)) {
						local = node_global.affine_inverse() * slot.fixed;
					}
				}
				if (local.get_origin().is_finite()) {
					bake.shard_multimesh(frame)->set_instance_transform_2d((int)s, local);
					slot.angle_shard = frame;
					if (!bake.shards[frame]->is_visible()) {
						bake.shards[frame]->set_visible(true);
					}
				}
			}
		}
		fx_refresh_slot_color(bake, (int)s, age, linear_colors, fresh);
		fx_apply_slot_spin(bake, (int)s, age, container);
	}
	fx_occupancy_scratch.assign(bake.shards.size(), 0);
	std::vector<int> &occupancy = fx_occupancy_scratch;
	for (size_t s = 0; s < bake.slots.size(); ++s) {
		if (bake.slots[s].active && bake.slots[s].last_shard >= 0 && bake.slots[s].last_shard < (int)occupancy.size()) {
			++occupancy[bake.slots[s].last_shard];
		}
	}
	for (size_t s = 0; s < bake.shards.size(); ++s) {
		FXShard2D *shard = bake.shards[s].get();
		if (shard != nullptr && shard->is_visible() != (occupancy[s] > 0)) {
			shard->set_visible(occupancy[s] > 0);
		}
	}
}

bool BulletFactory2D::fx_volley_bakes_intact(uint64_t volley_id) const {
	for (const FXOneShotBake &bake : fx_bakes) {
		if (bake.volley_id == volley_id && bake.any_shard_lost()) {
			return false;
		}
	}
	return true;
}

int BulletFactory2D::get_active_effect_count() const {
	int total = 0;
	for (size_t i = 0; i < fx_bakes.size(); ++i) {
		if (fx_bakes[i].active_count > 0) {
			total += fx_bakes[i].active_count;
		}
	}
	for (size_t i = 0; i < fx_manual_bakes.size(); ++i) {
		if (fx_manual_bakes[i].active_count > 0) {
			total += fx_manual_bakes[i].active_count;
		}
	}
	return total;
}

// Everything a manual bake froze into its shards (the volley path compares
// the same snapshot, BulletVolley2D::FXLayerSnapshot): an edit of any of it
// since the bake rebuilds the bake.
static bool fx_shards_match_layer(const BulletFactory2D::FXOneShotBake &bake, const Ref<EffectLayerData2D> &layer) {
	// An auto-sized ring may have grown past its start (fx_grow_manual_ring).
	const int ring = fx_manual_ring_start(layer);
	if (layer->max_instances > 0 ? (int)bake.slots.size() != ring : (int)bake.slots.size() < ring) {
		return false;
	}
	for (const std::unique_ptr<FXShard2D> &shard : bake.shards) {
		if (shard != nullptr) {
			return shard->material == layer->material && shard->modulate == layer->self_modulate && shard->z_index == layer->z_index && shard->z_as_relative == layer->z_as_relative && shard->visibility_layer == layer->visibility_layer && shard->light_mask == layer->light_mask;
		}
	}
	return true;
}

int BulletFactory2D::spawn_layer_effect(const Ref<EffectLayerData2D> &layer, const Transform2D &at, double scale, const Color &modulate) {
	if (layer.is_null() || !layer->enabled) {
		UtilityFunctions::push_error("BulletFactory2D.spawn_layer_effect: layer is null or disabled.");
		return -1;
	}
	if (!is_finite_float2d(scale) || !(scale > 0.0)) {
		UtilityFunctions::push_error("BulletFactory2D.spawn_layer_effect: scale must be a finite number > 0, nothing spawned.");
		return -1;
	}
	if (!color_is_finite2d(modulate)) {
		UtilityFunctions::push_error("BulletFactory2D.spawn_layer_effect: modulate must be finite, nothing spawned.");
		return -1;
	}
	return fx_spawn_manual(layer, at, "BulletFactory2D.spawn_layer_effect", nullptr, (float)scale, modulate);
}

bool BulletFactory2D::fx_play_laser_effect(const Ref<EffectLayerData2D> &layer, const Transform2D &at, double y_sort_offset) {
	if (layer.is_null() || !layer->enabled || is_tearing_down) {
		return false;
	}
	const uint64_t id = (uint64_t)layer->get_instance_id();
	if (layer->trigger == EffectLayerData2D::EFFECT_TRAIL_FOLLOW) {
		if (WarnOnce2D::first(id, 28u, 0, 0)) {
			UtilityFunctions::push_warning("LaserEffectData2D: effect is a trail layer (a trail follows a bullet), nothing plays.");
		}
		return false;
	}
	const auto failed = fx_failed_laser_layers.find(id);
	if (failed != fx_failed_laser_layers.end() && failed->second == layer->get_bake_version()) {
		return false;
	}
	bool unplayable = false;
	const LifeWatch watch = watch_life();
	if (fx_spawn_manual(layer, at, "LaserEffectData2D.effect", &unplayable, 1.0f, Color(1, 1, 1, 1), y_sort_offset) < 0) {
		// Latched only when the layer CANNOT play (until it is edited); a
		// skipped trigger_chance roll is not a failure, the next event rolls again.
		if (unplayable && !watch.died()) {
			// Bounded like WarnOnce2D and the sound mixer's channel map: a game
			// minting a broken layer per shot must not keep every entry for the
			// factory's whole life. An entry whose layer is gone can only grow
			// the map (instance ids are never reused), so drop those first.
			constexpr size_t kMaxFailedLaserLayers = 64;
			if (fx_failed_laser_layers.size() >= kMaxFailedLaserLayers) {
				for (auto it = fx_failed_laser_layers.begin(); it != fx_failed_laser_layers.end();) {
					if (ObjectDB::get_instance(ObjectID(it->first)) == nullptr) {
						it = fx_failed_laser_layers.erase(it);
					} else {
						++it;
					}
				}
			}
			fx_failed_laser_layers[id] = layer->get_bake_version();
		}
		return false;
	}
	if (failed != fx_failed_laser_layers.end()) {
		fx_failed_laser_layers.erase(id);
	}
	return true;
}

int BulletFactory2D::fx_spawn_manual(const Ref<EffectLayerData2D> &layer, const Transform2D &at, const char *caller, bool *r_unplayable, float scale, const Color &modulate, double y_sort_offset) {
	for (size_t i = 0; i < fx_manual_bakes.size(); ++i) {
		// Same resource, edited content: the stored generation trails the
		// layer's, so drop the stale bake and rebuild below. Same when a
		// script freed its shards (or the whole effects container).
		if (fx_manual_bakes[i].layer == layer && (fx_manual_bakes[i].layer_version != layer->get_bake_version() || fx_manual_bakes[i].any_shard_lost() || !fx_shards_match_layer(fx_manual_bakes[i], layer))) {
			fx_erase_bake(fx_manual_bakes[i]);
			fx_manual_bakes.erase(fx_manual_bakes.begin() + i);
			break;
		}
		if (fx_manual_bakes[i].layer == layer) {
			return fx_fire_manual(fx_manual_bakes[i], at, scale, modulate, y_sort_offset);
		}
	}
	// Baked first: a layer that cannot play once never builds shards nor
	// drops another manual bake.
	FXOneShotBake bake;
	if (!layer->bake_effect_animation(layer->animation, &frame_cache, bake.anim)) {
		if (r_unplayable != nullptr) {
			*r_unplayable = true;
		}
		return -1;
	}
	if (!(bake.anim.total > 0.0)) {
		UtilityFunctions::push_error(String(caller) + ": the layer's animation has no playable time (speed 0 holds its frame), nothing spawned.");
		if (r_unplayable != nullptr) {
			*r_unplayable = true;
		}
		return -1;
	}
	// No cap on distinct layers: an idle bake whose layer nothing else holds
	// any more is released by age_fx_effects, so the set stays as large as
	// the layers the game still uses.
	fx_ensure_effects_container();
	if (sprite_effects_container.get() == nullptr) {
		UtilityFunctions::push_error("BulletFactory2D: sprite effects container missing, manual effect not spawned.");
		return -1;
	}
	bake.volley_id = 0;
	bake.layer_index = -1;
	bake.layer = layer;
	bake.layer_version = layer->get_bake_version();
	const int ring = fx_manual_ring_start(layer);
	bake.slots.assign(ring, FXOneShotSlot());
	const std::vector<Ref<Texture2D>> &frames = bake.anim.frames;
	// Shards are canvas items: building them runs no user code.
	Node2D *container = sprite_effects_container.get();
	for (size_t f = 0; f < frames.size(); ++f) {
		bake.add_shard(fx_create_shard(container, frames[f], fx_quad_size_for_texture(frames[f]), layer->material, layer->self_modulate, layer->z_index, layer->z_as_relative, layer->visibility_layer, layer->light_mask, ring, true));
	}
	fx_manual_bakes.push_back(std::move(bake));
	return fx_fire_manual(fx_manual_bakes[fx_manual_bakes.size() - 1], at, scale, modulate, y_sort_offset);
}

void BulletFactory2D::clear_sprite_effects() {
	// Dropping a bake drops its layer: a scripted layer's PREDELETE is user
	// code that may free this factory. Refused (then queue_free) until done.
	GuardedScope2D drop_guard(this, emit_guard);
	// Volley bakes keep their configs (triggers keep working); only live
	// visuals stop. The manual bake is dropped entirely.
	for (size_t i = 0; i < fx_bakes.size(); ++i) {
		FXOneShotBake &bake = fx_bakes[i];
		for (size_t s = 0; s < bake.slots.size(); ++s) {
			bake.slots[s].active = false;
			bake.slots[s].last_shard = -1;
		}
		for (size_t s = 0; s < bake.shards.size(); ++s) {
			if (FXShard2D *shard = bake.shards[s].get()) {
				const Ref<MultiMesh> &mm = shard->get_multimesh();
				if (mm.is_valid()) {
					const Transform2D hidden = FX_HIDDEN_TRANSF;
					for (int k = 0; k < mm->get_instance_count(); ++k) {
						mm->set_instance_transform_2d(k, hidden);
					}
				}
				shard->set_visible(false);
			}
		}
		bake.active_count = 0;
		bake.ring_cursor = 0;
	}
	for (size_t i = 0; i < fx_manual_bakes.size(); ++i) {
		fx_erase_bake(fx_manual_bakes[i]);
	}
	fx_manual_bakes.clear();
}

void BulletFactory2D::debug_set_effect_log_enabled(bool enabled) {
	debug_effect_log_enabled = enabled;
	if (!enabled) {
		debug_effect_log.clear();
	}
}

void BulletFactory2D::debug_log_effect(int trigger, uint64_t volley_id, int life_id, int bullet_index, const Vector2 &position) {
	if (!debug_effect_log_enabled) {
		return;
	}
	if (debug_effect_log.size() >= 4096) {
		debug_effect_log.remove_at(0);
	}
	Dictionary e;
	e["trigger"] = trigger;
	e["volley"] = (int64_t)volley_id;
	e["life"] = life_id;
	e["bullet"] = bullet_index;
	e["position"] = position;
	e["frame"] = (int64_t)Engine::get_singleton()->get_physics_frames();
	debug_effect_log.push_back(e);
}

void BulletFactory2D::debug_log_laser_effect(int trigger, uint64_t laser_id, int life_id, int beam_index, const Vector2 &position) {
	if (!debug_effect_log_enabled) {
		return;
	}
	if (debug_effect_log.size() >= 4096) {
		debug_effect_log.remove_at(0);
	}
	Dictionary e;
	e["trigger"] = trigger;
	e["volley"] = (int64_t)0;
	e["life"] = life_id;
	e["bullet"] = -1;
	e["laser"] = (int64_t)laser_id;
	e["beam"] = beam_index;
	e["position"] = position;
	e["frame"] = (int64_t)Engine::get_singleton()->get_physics_frames();
	debug_effect_log.push_back(e);
}

void BulletFactory2D::debug_set_bullet_event_log_enabled(bool enabled) {
	debug_bullet_event_log_enabled = enabled;
	if (!enabled) {
		debug_bullet_event_log.clear();
		debug_bullet_event_log_dropped = 0;
	}
}

void BulletFactory2D::debug_log_bullet_event(const char *kind, const char *cause, uint64_t volley_id, int life_id, int bullet_index, uint64_t epoch) {
	if (!debug_bullet_event_log_enabled) {
		return;
	}
	if (debug_bullet_event_log.size() >= 65536) {
		debug_bullet_event_log.remove_at(0);
		++debug_bullet_event_log_dropped;
	}
	Dictionary e;
	e["kind"] = String(kind);
	e["cause"] = String(cause != nullptr ? cause : "");
	e["volley"] = (int64_t)volley_id;
	e["life"] = life_id;
	e["bullet"] = bullet_index;
	e["epoch"] = (int64_t)epoch;
	e["frame"] = (int64_t)Engine::get_singleton()->get_physics_frames();
	debug_bullet_event_log.push_back(e);
}

Dictionary BulletFactory2D::debug_get_effect_state() const {
	Dictionary d;
	d["clock"] = fx_clock;
	d["bake_count"] = (int)fx_bakes.size();
	d["active_total"] = get_active_effect_count();
	int manual_active = 0;
	int manual_frames = 0;
	for (size_t i = 0; i < fx_manual_bakes.size(); ++i) {
		manual_active += fx_manual_bakes[i].active_count;
		manual_frames += fx_manual_bakes[i].anim.size();
	}
	d["manual_active"] = manual_active;
	d["manual_frames"] = manual_frames;
	d["manual_bakes"] = (int)fx_manual_bakes.size();
	d["failed_laser_layers"] = (int)fx_failed_laser_layers.size();
	d["container_valid"] = sprite_effects_container.get() != nullptr;
	// One row per bake: the volley bakes, then (under "manual") the manual hatch's.
	auto describe = [](const FXOneShotBake &bake) {
		Dictionary e;
		e["volley"] = (int64_t)bake.volley_id;
		e["layer"] = bake.layer_index;
		e["active"] = bake.active_count;
		e["slots"] = (int)bake.slots.size();
		const FXShard2D *first = bake.shards.empty() ? nullptr : bake.shards[0].get();
		if (first != nullptr) {
			e["z_index"] = first->z_index;
			e["visibility_layer"] = first->visibility_layer;
			e["light_mask"] = first->light_mask;
		}
		// What each shard draws (tests decode the buffers; the shards are
		// canvas items, not nodes).
		Array shard_rows;
		for (const std::unique_ptr<FXShard2D> &shard : bake.shards) {
			shard_rows.push_back(shard != nullptr ? shard->describe() : Dictionary());
		}
		e["shard_draws"] = shard_rows;
		int busy = 0;
		std::vector<uint8_t> seen(bake.shards.size(), 0);
		for (size_t s = 0; s < bake.slots.size(); ++s) {
			if (bake.slots[s].active && bake.slots[s].last_shard >= 0 && bake.slots[s].last_shard < (int)seen.size() && !seen[bake.slots[s].last_shard]) {
				seen[bake.slots[s].last_shard] = 1;
				++busy;
			}
		}
		e["shards_busy"] = busy;
		Array live;
		for (size_t s = 0; s < bake.slots.size(); ++s) {
			if (!bake.slots[s].active) {
				continue;
			}
			Dictionary row;
			row["slot"] = (int)s;
			row["shard"] = bake.slots[s].last_shard;
			row["tint"] = bake.slots[s].tint;
			row["rotation"] = bake.slots[s].last_angle;
			row["fixed"] = bake.slots[s].fixed;
			row["tint_shard"] = bake.slots[s].tint_shard;
			row["rotation_shard"] = bake.slots[s].angle_shard;
			live.push_back(row);
		}
		e["live_slots"] = live;
		return e;
	};
	Array bakes;
	for (const FXOneShotBake &bake : fx_bakes) {
		bakes.push_back(describe(bake));
	}
	d["bakes"] = bakes;
	Array manual;
	for (const FXOneShotBake &bake : fx_manual_bakes) {
		manual.push_back(describe(bake));
	}
	d["manual"] = manual;
	return d;
}

} // namespace BlastBullets2D
