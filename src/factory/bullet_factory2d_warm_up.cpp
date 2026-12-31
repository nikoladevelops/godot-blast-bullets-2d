// warm_up: what the first shot of something would make the game wait for
// (frames cut out of their sheet, looks painted, shaders compiled) happens now.

#include "combat/status_paint2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "sprite/sprite_anim2d.hpp"

using namespace godot;

namespace BlastBullets2D {

bool BulletFactory2D::warm_up(const Ref<Resource> &resource) {
	if (resource.is_null()) {
		UtilityFunctions::push_error("BulletFactory2D.warm_up: resource is null.");
		return false;
	}
	if (refused_in_editor("warm_up")) {
		return false;
	}
	if (is_tearing_down || !is_inside_tree()) {
		UtilityFunctions::push_error("BulletFactory2D.warm_up: the factory is not in the scene tree. Add it first.");
		return false;
	}
	WarmUpList2D list;
	if (!list.add(resource)) {
		UtilityFunctions::push_error("BulletFactory2D.warm_up: nothing is drawn with a " + resource->get_class() + ". Pass a BulletVolleyData2D, LaserData2D, BulletPickupData2D, BulletSplitData2D, BulletLook2D, LookBurst2D, LaserBodyLook2D, LaserLightning2D, EffectLayerData2D, LaserEffectData2D, BulletStatus2D or BulletExplosion2D.");
		return false;
	}
	return warm_up_all(list, true);
}

// A crowd of mobs brings the same few resources: only new ones are looked at.
void BulletFactory2D::warm_up_new(const std::vector<Ref<Resource>> &resources) {
	if (is_tearing_down || !is_inside_tree()) {
		return;
	}
	WarmUpList2D list;
	bool any = false;
	for (const Ref<Resource> &one : resources) {
		if (one.is_valid() && warmed_gifts.insert((uint64_t)one->get_instance_id()).second) {
			any = list.add(one) || any;
		}
	}
	if (warmed_gifts.size() > FrameTextureCache2D::MAX_ENTRIES) {
		warmed_gifts.clear();
	}
	if (any) {
		warm_up_all(list, level_begins());
	}
}

// The first hit of a level paints a body white: with the shader of the statuses,
// also where nothing gives one.
void BulletFactory2D::warm_up_flash(DrawnAs2D body, const Ref<Mesh> &mesh) {
	if (warmed_flash[(size_t)body] || is_tearing_down || !is_inside_tree()) {
		return;
	}
	warmed_flash[(size_t)body] = true;
	std::vector<Ref<ShaderInclude>> own;
	Ref<ShaderMaterial> painted;
	painted.instantiate();
	painted->set_shader(StatusPaint2D::settle(*LookLibrary2D::get(), false, {}, own));
	draw_warm_up.draw_once(this, painted, body, level_begins(), mesh);
}

bool BulletFactory2D::warm_up_all(const WarmUpList2D &list, bool at_once) {
	const LifeWatch watch = watch_life();
	// User code inside: handlers of looks edited in place.
	guarded_user_call2d(this, emit_guard, [&]() {
		FrameImageReader2D reader;
		const LookPaint2D::TextureBake bake = [&](const Ref<Texture2D> &texture) { return frame_cache.drawable(texture, reader); };
		for (const WarmUpList2D::Frames &wanted : list.frames) {
			const uint64_t how = ((uint64_t)wanted.animation.hash() << 1) | (wanted.whiten ? 1u : 0u);
			if (!warmed_frames.emplace((uint64_t)wanted.frames->get_instance_id(), how).second) {
				continue;
			}
			const SpriteAnimChoice2D choice = resolve_sprite_animation2d(wanted.frames, wanted.animation);
			if (choice.usable()) { // whatever is wrong with them is said at the shot
				SpriteAnimBakeOptions2D options;
				options.whiten = wanted.whiten;
				options.cache = &frame_cache;
				SpriteAnim2D unused;
				SpriteAnimBakeReport2D report;
				bake_sprite_animation2d(wanted.frames, choice.anim, options, unused, report);
			}
		}
		if (warmed_frames.size() > FrameTextureCache2D::MAX_ENTRIES) {
			warmed_frames.clear();
		}
		for (const WarmUpList2D::Look &wanted : list.looks) {
			wanted.look->refresh();
		}
		for (const Ref<LookBurst2D> &burst : list.bursts) {
			burst->refresh();
		}
		if (!is_inside_tree()) {
			return;
		}
		const auto paint_once = [&](const LookPaint2D &paint, bool colored) {
			if (paint.quads > 0) {
				draw_warm_up.draw_once(this, paint.material, colored ? DrawnAs2D::COLORED_LOOK_BULLETS : DrawnAs2D::LOOK_BULLETS, at_once, paint.mesh);
			}
		};
		for (const WarmUpList2D::Look &wanted : list.looks) {
			const auto &stage = look_renderer().stage_for(wanted.look, wanted.art, bake);
			// Whatever a bullet leaves behind has a color.
			stage->each_paint([&](const LookPaint2D &paint) { paint_once(paint, wanted.colored || &paint != &stage->flight); });
			if (wanted.tinted && is_y_sorting) {
				paint_once(stage->flight, true);
			}
		}
		for (const Ref<LookBurst2D> &burst : list.bursts) {
			paint_once(look_renderer().burst_for(burst, bake).ghosts.paint, true);
		}
		for (const Ref<LaserBodyLook2D> &look : list.beam_looks) {
			draw_warm_up.draw_once(this, look->material_in_use(), DrawnAs2D::BEAM, at_once);
		}
		for (const Ref<LaserLightning2D> &arc : list.arcs) {
			bake(arc->texture_in_use());
			draw_warm_up.draw_once(this, arc->material_in_use(), DrawnAs2D::BEAM, at_once);
		}
		for (const auto &[material, as] : list.materials) {
			draw_warm_up.draw_once(this, material, as, at_once);
		}
		if (is_y_sorting) {
			for (const Ref<Material> &material : list.tinted) {
				draw_warm_up.draw_once(this, material, DrawnAs2D::COLORED_BULLETS, at_once);
			}
		}
	});
	return !watch.died() && !is_queued_for_deletion();
}

void BulletFactory2D::step_draw_warm_up() {
	if (!draw_warm_up.is_empty()) {
		guarded_user_call2d(this, emit_guard, [&]() { draw_warm_up.step(); });
	}
}

} // namespace BlastBullets2D
