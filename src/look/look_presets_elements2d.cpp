#include "look/bullet_look2d.hpp"
#include "look/look_presets2d.hpp"

using namespace godot;

namespace BlastBullets2D {

using L = LookLayer2D;
using P = BulletLook2D;

// Sand, rock, mud, crystal, ash.
void LookPresets2D::earth(int preset) {
	const Color pale(1.0f, 0.9f, 0.66f);
	const Color sand(0.9f, 0.7f, 0.38f);
	const Color ochre(0.55f, 0.36f, 0.16f);
	const Color none(0.55f, 0.36f, 0.16f, 0.0f);

	switch (preset) {
		case P::PRESET_SAND: {
			LookTail2D &stream = tail(2.2, 0.75, { { 0, Color(sand, 0.8f) }, { 0.6f, Color(sand, 0.35f) }, { 1, none } }, 1.0, 0.0);
			stream.fraying = 1.7;
			stream.flow_speed = 1.5;
			LookParticles2D &grains = particles(L::PICTURE_GRAINS, 14, 0.55, 0.55, 0.75, { { 0, pale }, { 0.5f, sand }, { 1, none } }, 1.0, 0.0);
			grains.area = 0.3;
			grains.speed = 0.9;
			grains.pull = Vector2(0, 3.5f);
			grains.spin_degrees = 90;
			body(L::PICTURE_SAND, 1.35, { { 0, pale }, { 0.5f, sand }, { 1, ochre } }, 1.05, 0.0).animation_speed = 0.5;
			satellites(L::PICTURE_GRAINS, 5, 0.42, 0.72, 260, { { 0, pale }, { 1, sand } }, 1.0, 0.0).radius_random = 0.2;
			break;
		}
		case P::PRESET_SANDSTORM: {
			// A whole cloud: grains whirl around while the wind drives through.
			LookParticles2D &dust = particles(L::PICTURE_SMOKE, 14, 0.9, 1.1, 1.9, { { 0, Color(sand, 0.0f) }, { 0.2f, Color(sand, 0.5f) }, { 1, none } }, 1.0, 0.0);
			dust.area = 0.6;
			dust.speed = 0.8;
			dust.spin_degrees = 70;
			dust.follow = 0.35;
			LookSatellites2D &back = satellites(L::PICTURE_GRAINS, 12, 0.8, 1.15, 320, { { 0, pale }, { 1, Color(ochre, 0.8f) } }, 1.0, 0.0);
			back.tilt_degrees = 58;
			back.radius_random = 0.45;
			LookParticles2D &whirl = particles(L::PICTURE_GRAINS, 26, 0.7, 0.45, 0.85, { { 0, Color(pale, 0.0f) }, { 0.2f, pale }, { 0.7f, sand }, { 1, none } }, 1.05, 0.0);
			whirl.area = 1.2;
			whirl.follow = 0.75;
			whirl.swirl_degrees = 330;
			LookParticles2D &gusts = particles(L::PICTURE_GUST, 7, 0.5, 1.3, 1.7, { { 0, Color(pale, 0.0f) }, { 0.3f, Color(1, 0.95f, 0.8f, 0.7f) }, { 1, none } }, 1.0, 0.0);
			gusts.area = 0.8;
			gusts.follow = 0.7;
			gusts.facing = L::FACING_FLIGHT;
			body(L::PICTURE_SAND, 1.7, { { 0, pale }, { 0.5f, sand }, { 1, ochre } }, 1.05, 0.0).animation_speed = 0.75;
			LookSatellites2D &stones = satellites(L::PICTURE_ROCK, 5, 0.3, 0.95, -230, { { 0, pale }, { 1, ochre } }, 0.95, 0.0);
			stones.radius_random = 0.3;
			stones.spin_degrees = 200;
			break;
		}
		case P::PRESET_ROCK: {
			const Color light(0.86f, 0.82f, 0.76f);
			const Color gray(0.5f, 0.46f, 0.42f);
			const Color dark(0.16f, 0.13f, 0.12f);
			LookParticles2D &dust = particles(L::PICTURE_SMOKE, 9, 0.8, 0.4, 1.1, { { 0, Color(0.7f, 0.62f, 0.52f, 0.0f) }, { 0.15f, Color(0.7f, 0.62f, 0.52f, 0.45f) }, { 1, Color(0.4f, 0.34f, 0.28f, 0) } }, 1.0, 0.0);
			dust.speed = 0.5;
			dust.spin_degrees = 40;
			LookParticles2D &crumbs = particles(L::PICTURE_ROCK, 9, 0.6, 0.24, 0.1, { { 0, light }, { 0.8f, gray }, { 1, Color(dark, 0.0f) } }, 1.0, 0.0);
			crumbs.area = 0.35;
			crumbs.speed = 1.3;
			crumbs.pull = Vector2(0, 7.0f);
			crumbs.spin_degrees = 360;
			body(L::PICTURE_BOULDER, 1.4, { { 0, light }, { 0.5f, gray }, { 1, dark } }, 1.05, 0.0).animation_speed = 0.375;
			LookSatellites2D &moons = satellites(L::PICTURE_ROCK, 4, 0.32, 0.95, 130, { { 0, light }, { 1, gray } }, 1.0, 0.0);
			moons.tilt_degrees = 48;
			moons.radius_random = 0.2;
			moons.spin_degrees = 150;
			break;
		}
		case P::PRESET_MUD: {
			const Color wet(0.75f, 0.56f, 0.38f);
			const Color brown(0.4f, 0.25f, 0.13f);
			const Color deep(0.13f, 0.07f, 0.04f);
			LookTail2D &smear = tail(1.7, 0.7, { { 0, Color(brown, 0.95f) }, { 1, Color(deep, 0.0f) } }, 1.0, 0.0);
			smear.fraying = 1.1;
			smear.flow_speed = 0.5;
			LookParticles2D &clods = particles(L::PICTURE_DROP, 9, 0.55, 0.32, 0.12, { { 0, wet }, { 0.5f, brown }, { 1, Color(deep, 0.2f) } }, 1.0, 0.0);
			clods.pull = Vector2(0, 9.0f);
			clods.speed = 1.4;
			LookParticles2D &pebbles = particles(L::PICTURE_ROCK, 4, 0.55, 0.16, 0.08, { { 0, wet }, { 1, Color(deep, 0.0f) } }, 0.9, 0.0);
			pebbles.pull = Vector2(0, 9.0f);
			pebbles.speed = 1.6;
			body(L::PICTURE_DROP, 1.35, { { 0, wet }, { 0.5f, brown }, { 1, deep } }, 1.0, 0.0).animation_speed = 0.25;
			break;
		}
		case P::PRESET_CRYSTAL: {
			const Color white(1, 1, 1);
			const Color lilac(0.86f, 0.6f, 1.0f);
			const Color violet(0.36f, 0.12f, 0.85f);
			LookTail2D &light = tail(2.4, 0.5, { { 0, Color(lilac, 0.7f) }, { 1, Color(violet, 0.0f) } }, 1.25, 0.95);
			light.fraying = 0.3;
			LookParticles2D &splinters = particles(L::PICTURE_SHARD, 11, 0.65, 0.34, 0.1, { { 0, white }, { 0.5f, lilac }, { 1, Color(violet, 0.0f) } }, 1.2, 0.3);
			splinters.area = 0.4;
			splinters.speed = 1.1;
			splinters.spin_degrees = 300;
			splinters.hue_random_degrees = 60;
			LookParticles2D &glints = particles(L::PICTURE_TWINKLE, 8, 0.5, 0.3, 0.05, { { 0, white }, { 1, Color(lilac, 0.0f) } }, 1.7, 1.0);
			glints.area = 0.6;
			glints.follow = 0.4;
			body(L::PICTURE_GLOW, 1.8, { { 0, Color(lilac, 0.35f) }, { 1, Color(violet, 0.25f) } }, 1.0, 1.0);
			body(L::PICTURE_CRYSTAL, 1.35, { { 0, white }, { 0.5f, lilac }, { 1, violet } }, 1.2, 0.2);
			LookSatellites2D &gems = satellites(L::PICTURE_GEM, 5, 0.34, 0.95, 170, { { 0, white }, { 0.5f, lilac }, { 1, violet } }, 1.2, 0.25);
			gems.breathing = 0.14;
			gems.hue_random_degrees = 80;
			break;
		}
		default: { // Ash
			const Color gray(0.62f, 0.6f, 0.6f);
			const Color soot(0.12f, 0.11f, 0.12f);
			const Color ember(1.0f, 0.45f, 0.1f);
			LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 12, 1.0, 0.5, 1.3, { { 0, Color(0.4f, 0.37f, 0.37f, 0.0f) }, { 0.15f, Color(0.32f, 0.3f, 0.31f, 0.6f) }, { 1, Color(soot, 0.0f) } }, 1.0, 0.0);
			smoke.spin_degrees = 35;
			smoke.pull = Vector2(0, -0.7f);
			LookParticles2D &flakes = particles(L::PICTURE_PAPER, 10, 1.1, 0.16, 0.08, { { 0, gray }, { 1, Color(soot, 0.0f) } }, 1.0, 0.0);
			flakes.area = 0.45;
			flakes.speed = 0.8;
			flakes.pull = Vector2(0, 0.7f);
			flakes.spin_degrees = 260;
			LookParticles2D &embers = particles(L::PICTURE_TWINKLE, 9, 0.8, 0.18, 0.04, { { 0, Color(1, 0.8f, 0.4f) }, { 0.6f, ember }, { 1, Color(0.6f, 0.05f, 0.02f, 0) } }, 1.7, 1.0);
			embers.area = 0.4;
			embers.speed = 0.9;
			embers.pull = Vector2(0, -0.9f);
			body(L::PICTURE_SMOKE, 1.2, { { 0, gray }, { 1, soot } }, 1.0, 0.0).spin_degrees = 45;
			body(L::PICTURE_FIRE, 0.75, { { 0, Color(1, 0.75f, 0.35f) }, { 0.5f, ember }, { 1, Color(0.4f, 0.05f, 0.03f) } }, 1.3, 0.7);
			break;
		}
	}

	// What it is made of, flying apart.
	const bool gem = preset == P::PRESET_CRYSTAL;
	const bool stone = preset == P::PRESET_ROCK;
	const bool wet = preset == P::PRESET_MUD;
	const bool storm = preset == P::PRESET_SANDSTORM;
	const bool ash = preset == P::PRESET_ASH;
	const Color high = gem ? Color(1, 1, 1) : (stone || ash ? Color(0.82f, 0.78f, 0.74f) : (wet ? Color(0.75f, 0.56f, 0.38f) : pale));
	const Color low = gem ? Color(0.5f, 0.2f, 1.0f) : (stone || ash ? Color(0.32f, 0.28f, 0.27f) : (wet ? Color(0.25f, 0.15f, 0.08f) : ochre));
	burst(ON_HIT, 0.16, 0.6, storm ? 2.0 : 1.4).scale = storm ? 1.5 : 1.0;
	LookParticles2D &cloud = thrown(L::PICTURE_SMOKE, storm ? 12 : 8, 0.85, 0.55, 1.5, { { 0, Color(high.lerp(low, 0.35f), wet ? 0.25f : 0.6f) }, { 1, Color(low, 0.0f) } }, 3.0, 3.0, 1.0, gem ? 0.8 : 0.0);
	cloud.spin_degrees = 45;
	const int piece = gem ? L::PICTURE_SHARD : (wet ? L::PICTURE_DROP : (stone ? L::PICTURE_ROCK : (ash ? L::PICTURE_PAPER : L::PICTURE_GRAINS)));
	LookParticles2D &pieces = thrown(piece, storm ? 22 : 14, 0.6, ash ? 0.2 : (stone || wet ? 0.36 : 0.5), ash || stone || wet || gem ? 0.12 : 0.6, { { 0, high }, { 0.6f, high.lerp(low, 0.5f) }, { 1, Color(low, 0.0f) } }, 7.0, 2.2, gem ? 1.25 : 1.0, gem ? 0.3 : 0.0);
	pieces.pull = Vector2(0, gem || ash ? 4.0f : 14.0f);
	pieces.spin_degrees = 320;
	if (gem) {
		pieces.hue_random_degrees = 60;
		thrown(L::PICTURE_TWINKLE, 9, 0.6, 0.4, 0.05, { { 0, high }, { 1, Color(low, 0.0f) } }, 5.0, 4.0, 1.7, 1.0);
		body(L::PICTURE_RING, 1.9, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(low, 0.5f) } }, 1.3, 1.0);
	} else if (stone || wet) {
		LookParticles2D &grit = thrown(L::PICTURE_GRAINS, 8, 0.45, 0.4, 0.6, { { 0, high }, { 1, Color(low, 0.0f) } }, 5.0, 3.0, 1.0, 0.0);
		grit.pull = Vector2(0, 10.0f);
	} else if (ash) {
		thrown(L::PICTURE_TWINKLE, 12, 0.7, 0.26, 0.04, { { 0, Color(1, 0.8f, 0.4f) }, { 1, Color(1, 0.2f, 0.02f, 0) } }, 6.0, 3.0, 1.8, 1.0);
	}
}

// Wind, steam, slime, ink.
void LookPresets2D::flow(int preset) {
	const Color white(1, 1, 1);
	switch (preset) {
		case P::PRESET_WIND: {
			const Color mint(0.75f, 1.0f, 0.92f);
			const Color teal(0.25f, 0.75f, 0.7f);
			for (int k = 0; k < 3; ++k) {
				LookTail2D &ribbon = tail(3.4 - 0.5 * k, 0.16, { { 0, Color(1, 1, 1, 0.85f) }, { 1, Color(teal, 0.0f) } }, 1.1, 0.6);
				ribbon.fraying = 0.0;
				ribbon.wave = 0.36 - 0.06 * k;
				ribbon.wave_count = 1.0;
				ribbon.wave_speed = 1.5;
				ribbon.wave_phase_degrees = 120.0 * k;
				ribbon.pieces = 16;
			}
			LookParticles2D &gusts = particles(L::PICTURE_GUST, 6, 0.45, 0.9, 1.3, { { 0, Color(mint, 0.0f) }, { 0.3f, Color(mint, 0.7f) }, { 1, Color(teal, 0.0f) } }, 1.1, 0.5);
			gusts.facing = L::FACING_FLIGHT;
			gusts.follow = 0.45;
			gusts.area = 0.35;
			LookParticles2D &leaves = particles(L::PICTURE_LEAF, 3, 0.8, 0.26, 0.18, { { 0, Color(0.8f, 1, 0.6f) }, { 1, Color(0.3f, 0.7f, 0.3f, 0) } }, 1.0, 0.0);
			leaves.swirl_degrees = 200;
			leaves.area = 0.6;
			leaves.spin_degrees = 260;
			body(L::PICTURE_SWIRL, 1.35, { { 0, white }, { 0.5f, mint }, { 1, Color(teal, 0.7f) } }, 1.1, 0.6).animation_speed = 1.0;
			LookSatellites2D &streaks = satellites(L::PICTURE_SPARK, 6, 0.6, 0.85, 480, { { 0, white }, { 1, mint } }, 1.1, 0.8);
			streaks.tilt_degrees = 40;
			streaks.radius_random = 0.2;
			burst(ON_HIT, 0.2, 0.5, 1.9);
			LookParticles2D &out = thrown(L::PICTURE_GUST, 9, 0.45, 0.8, 1.5, { { 0, Color(1, 1, 1, 0.9f) }, { 1, Color(teal, 0.0f) } }, 7.0, 4.0, 1.1, 0.5);
			out.facing = L::FACING_OUTWARD;
			body(L::PICTURE_SWIRL, 1.6, { { 0, white }, { 0.5f, mint }, { 1, teal } }, 1.1, 0.8);
			break;
		}
		case P::PRESET_STEAM: {
			// Made for streams, like Flame.
			const Color mist(0.93f, 0.96f, 1.0f);
			LookParticles2D &puffs = particles(L::PICTURE_SMOKE, 12, 0.55, 0.4, 1.35, { { 0, Color(mist, 0.0f) }, { 0.12f, Color(mist, 0.55f) }, { 1, Color(0.8f, 0.87f, 0.95f, 0) } }, 1.05, 0.25);
			puffs.follow = 0.4;
			puffs.speed = 0.9;
			puffs.pull = Vector2(0, -2.2f);
			puffs.spin_degrees = 60;
			puffs.size_random = 0.4;
			LookParticles2D &drops = particles(L::PICTURE_TEAR, 4, 0.4, 0.12, 0.06, { { 0, white }, { 1, Color(0.6f, 0.8f, 1, 0) } }, 1.1, 0.3);
			drops.facing = L::FACING_MOTION;
			drops.speed = 1.5;
			drops.pull = Vector2(0, 6.0f);
			burst(ON_HIT | ON_END, 0.2);
			LookParticles2D &cloud = thrown(L::PICTURE_SMOKE, 10, 0.9, 0.5, 1.7, { { 0, Color(mist, 0.6f) }, { 1, Color(mist, 0.0f) } }, 3.0, 3.0, 1.05, 0.25);
			cloud.pull = Vector2(0, -2.0f);
			break;
		}
		case P::PRESET_SLIME: {
			const Color shine(0.92f, 1.0f, 0.85f);
			const Color lime(0.4f, 0.95f, 0.35f);
			const Color deep(0.04f, 0.42f, 0.2f);
			LookTail2D &goo = tail(1.8, 0.8, { { 0, Color(lime, 0.85f) }, { 0.7f, Color(lime, 0.5f) }, { 1, Color(deep, 0.0f) } }, 1.0, 0.1);
			goo.fraying = 0.35;
			goo.flow_speed = 0.375;
			goo.wave = 0.08;
			goo.wave_speed = 1.0;
			LookParticles2D &drips = particles(L::PICTURE_TEAR, 7, 0.6, 0.28, 0.14, { { 0, shine }, { 0.4f, lime }, { 1, Color(deep, 0.2f) } }, 1.0, 0.1);
			drips.facing = L::FACING_MOTION;
			drips.pull = Vector2(0, 8.0f);
			drips.speed = 0.7;
			LookBody2D &blob = body(L::PICTURE_DROP, 1.45, { { 0, shine }, { 0.4f, lime }, { 1, deep } }, 1.05, 0.1);
			blob.animation_speed = 0.75;
			blob.pulse = 0.1;
			blob.pulse_speed = 2.0;
			satellites(L::PICTURE_BUBBLE, 4, 0.2, 0.3, 70, { { 0, shine }, { 1, lime } }, 1.1, 0.2).radius_random = 0.35;
			burst(ON_HIT | ON_BOUNCE, 0.18, 0.7, 1.3);
			LookParticles2D &splat = thrown(L::PICTURE_TEAR, 15, 0.55, 0.42, 0.12, { { 0, shine }, { 0.4f, lime }, { 1, Color(deep, 0.2f) } }, 6.0, 1.5, 1.0, 0.1);
			splat.facing = L::FACING_MOTION;
			splat.pull = Vector2(0, 15.0f);
			thrown(L::PICTURE_BUBBLE, 6, 0.7, 0.14, 0.4, { { 0, shine }, { 1, Color(lime, 0.0f) } }, 2.0, 2.0, 1.1, 0.3).pull = Vector2(0, -2.0f);
			break;
		}
		default: { // Ink
			const Color wet(0.42f, 0.46f, 0.75f);
			const Color black(0.05f, 0.05f, 0.12f);
			LookTail2D &stroke = tail(3.0, 0.8, { { 0, black }, { 0.6f, Color(black, 0.85f) }, { 1, Color(black, 0.0f) } }, 1.0, 0.0);
			stroke.fraying = 1.4;
			stroke.flow_speed = 0.25;
			LookParticles2D &blots = particles(L::PICTURE_SOFT, 7, 1.0, 0.22, 0.6, { { 0, Color(black, 0.9f) }, { 1, Color(black, 0.0f) } }, 1.0, 0.0);
			blots.speed = 0.5;
			blots.size_random = 0.5;
			LookParticles2D &drops = particles(L::PICTURE_TEAR, 6, 0.5, 0.26, 0.1, { { 0, wet }, { 0.3f, black }, { 1, Color(black, 0.3f) } }, 1.0, 0.0);
			drops.facing = L::FACING_MOTION;
			drops.pull = Vector2(0, 8.0f);
			drops.speed = 1.4;
			body(L::PICTURE_DROP, 1.3, { { 0, wet }, { 0.35f, black }, { 1, Color(0.01f, 0.01f, 0.03f) } }, 1.0, 0.0).animation_speed = 0.375;
			burst(ON_HIT, 0.25, 0.6, 1.3);
			LookParticles2D &splash = thrown(L::PICTURE_TEAR, 16, 0.6, 0.46, 0.12, { { 0, wet }, { 0.25f, black }, { 1, Color(black, 0.2f) } }, 7.0, 2.0, 1.0, 0.0);
			splash.facing = L::FACING_MOTION;
			splash.pull = Vector2(0, 10.0f);
			thrown(L::PICTURE_SMOKE, 7, 1.0, 0.6, 1.5, { { 0, Color(black, 0.8f) }, { 1, Color(black, 0.0f) } }, 2.2, 3.0, 1.0, 0.0);
			break;
		}
	}
}

// Soul fire and the storms: one bullet that fills its corner of the screen.
void LookPresets2D::storm(int preset) {
	const Color white(1, 1, 1);
	switch (preset) {
		case P::PRESET_SOUL_FIRE: {
			const Color pale(0.85f, 1.0f, 0.95f);
			const Color ghost(0.2f, 0.95f, 0.85f);
			const Color deep(0.05f, 0.2f, 0.6f);
			LookTail2D &flames = tail(2.8, 0.9, { { 0, Color(ghost, 0.9f) }, { 0.5f, Color(0.1f, 0.55f, 0.9f, 0.6f) }, { 1, Color(deep, 0.0f) } }, 1.35, 0.85);
			flames.fraying = 1.2;
			flames.flow_speed = 1.5;
			LookParticles2D &licks = particles(L::PICTURE_FLAME, 13, 0.4, 0.6, 0.12, { { 0, Color(pale, 0.9f) }, { 0.5f, Color(ghost, 0.6f) }, { 1, Color(deep, 0.0f) } }, 1.35);
			licks.area = 0.22;
			licks.pull = Vector2(0, -1.8f);
			licks.spin_degrees = 90;
			LookParticles2D &souls = particles(L::PICTURE_SKULL, 3, 1.1, 0.3, 0.42, { { 0, Color(pale, 0.0f) }, { 0.25f, Color(pale, 0.75f) }, { 1, Color(ghost, 0.0f) } }, 1.2, 0.5);
			souls.facing = L::FACING_UPRIGHT;
			souls.area = 0.6;
			souls.pull = Vector2(0, -2.0f);
			body(L::PICTURE_FIRE, 1.6, { { 0, white }, { 0.45f, ghost }, { 1, deep } }, 1.5, 0.8).animation_speed = 0.625;
			LookBody2D &skull = body(L::PICTURE_SKULL, 0.72, { { 0, white }, { 1, Color(0.02f, 0.16f, 0.25f) } }, 1.3, 0.1);
			skull.upright = true;
			satellites(L::PICTURE_SOFT, 5, 0.34, 0.95, 230, { { 0, white }, { 1, ghost } }, 1.5, 1.0).tilt_degrees = 55;
			burst(ON_HIT, 0.2, 0.6, 1.8);
			LookParticles2D &blast = thrown(L::PICTURE_FLAME, 14, 0.4, 0.7, 0.15, { { 0, Color(pale, 0.95f) }, { 0.5f, Color(ghost, 0.7f) }, { 1, Color(deep, 0.0f) } }, 7.0, 5.0, 1.5);
			blast.spin_degrees = 180;
			LookParticles2D &freed = thrown(L::PICTURE_SKULL, 5, 1.0, 0.4, 0.55, { { 0, pale }, { 1, Color(ghost, 0.0f) } }, 2.6, 3.0, 1.2, 0.5);
			freed.facing = L::FACING_UPRIGHT;
			freed.pull = Vector2(0, -3.0f);
			body(L::PICTURE_GLOW, 2.0, { { 0, white }, { 0.5f, Color(ghost, 0.8f) }, { 1, Color(deep, 0.5f) } }, 1.5, 1.0);
			break;
		}
		case P::PRESET_BLIZZARD: {
			const Color pale(0.75f, 0.94f, 1.0f);
			const Color blue(0.2f, 0.55f, 1.0f);
			const Color none(0.15f, 0.45f, 1.0f, 0.0f);
			LookParticles2D &fog = particles(L::PICTURE_SMOKE, 13, 0.9, 1.0, 1.9, { { 0, Color(0.85f, 0.96f, 1, 0.0f) }, { 0.2f, Color(0.75f, 0.92f, 1, 0.42f) }, { 1, none } }, 1.05, 0.5);
			fog.area = 0.6;
			fog.follow = 0.35;
			fog.spin_degrees = 60;
			LookParticles2D &snow = particles(L::PICTURE_TWINKLE, 26, 0.8, 0.22, 0.12, { { 0, Color(1, 1, 1, 0.0f) }, { 0.2f, white }, { 1, none } }, 1.4, 1.0);
			snow.area = 1.4;
			snow.follow = 0.7;
			snow.swirl_degrees = 260;
			LookParticles2D &flakes = particles(L::PICTURE_SNOWFLAKE, 14, 0.9, 0.46, 0.24, { { 0, Color(1, 1, 1, 0.0f) }, { 0.2f, white }, { 1, Color(0.6f, 0.85f, 1, 0) } }, 1.3, 0.7);
			flakes.area = 1.2;
			flakes.follow = 0.6;
			flakes.swirl_degrees = 200;
			flakes.spin_degrees = 220;
			LookParticles2D &chips = particles(L::PICTURE_SHARD, 12, 0.5, 0.34, 0.1, { { 0, white }, { 0.5f, pale }, { 1, none } }, 1.2, 0.3);
			chips.area = 0.5;
			chips.speed = 2.6;
			chips.facing = L::FACING_MOTION;
			LookParticles2D &gusts = particles(L::PICTURE_GUST, 5, 0.45, 1.3, 1.8, { { 0, Color(1, 1, 1, 0.0f) }, { 0.3f, Color(0.9f, 0.98f, 1, 0.7f) }, { 1, none } }, 1.1, 0.7);
			gusts.facing = L::FACING_FLIGHT;
			gusts.follow = 0.6;
			gusts.area = 0.8;
			body(L::PICTURE_GLOW, 2.2, { { 0, Color(0.5f, 0.85f, 1, 0.35f) }, { 1, Color(0.1f, 0.4f, 1, 0.25f) } }, 1.0, 1.0);
			body(L::PICTURE_CRYSTAL, 1.45, { { 0, white }, { 0.5f, Color(0.55f, 0.88f, 1) }, { 1, Color(0.06f, 0.2f, 0.75f) } }, 1.15, 0.15);
			LookSatellites2D &inner = satellites(L::PICTURE_CRYSTAL, 5, 0.5, 1.0, 230, { { 0, white }, { 0.5f, pale }, { 1, blue } }, 1.15, 0.2);
			inner.facing = L::FACING_OUTWARD;
			inner.breathing = 0.15;
			LookSatellites2D &outer = satellites(L::PICTURE_SHARD, 9, 0.38, 1.55, -170, { { 0, white }, { 1, pale } }, 1.2, 0.25);
			outer.radius_random = 0.2;
			outer.tilt_degrees = 35;
			burst(ON_HIT, 0.22, 0.6, 2.2).scale = 1.6;
			LookParticles2D &shards = thrown(L::PICTURE_SHARD, 26, 0.6, 0.5, 0.12, { { 0, white }, { 0.5f, pale }, { 1, none } }, 9.0, 3.0, 1.25, 0.25);
			shards.facing = L::FACING_MOTION;
			shards.stretch = 1.4;
			shards.pull = Vector2(0, 5.0f);
			thrown(L::PICTURE_SNOWFLAKE, 10, 1.0, 0.5, 0.15, { { 0, white }, { 1, none } }, 4.0, 2.5, 1.3, 0.8).spin_degrees = 200;
			thrown(L::PICTURE_SMOKE, 10, 0.9, 0.7, 1.9, { { 0, Color(0.8f, 0.95f, 1, 0.5f) }, { 1, none } }, 3.0, 3.0, 1.0, 0.5);
			body(L::PICTURE_RING, 2.4, { { 0, Color(0.9f, 0.98f, 1, 0.9f) }, { 1, Color(0.3f, 0.7f, 1, 0.5f) } }, 1.3, 1.0);
			break;
		}
		case P::PRESET_INFERNO: {
			const Color hot(1.0f, 0.94f, 0.65f);
			const Color orange(1.0f, 0.5f, 0.08f);
			const Color red(0.75f, 0.07f, 0.02f);
			const Color none(0.3f, 0.03f, 0.02f, 0.0f);
			LookParticles2D &smoke = particles(L::PICTURE_SMOKE, 14, 1.2, 0.9, 2.1, { { 0, Color(0.45f, 0.18f, 0.1f, 0.0f) }, { 0.15f, Color(0.3f, 0.17f, 0.14f, 0.6f) }, { 1, Color(0.06f, 0.05f, 0.06f, 0) } }, 1.0, 0.0);
			smoke.pull = Vector2(0, -1.2f);
			smoke.spin_degrees = 45;
			LookTail2D &flames = tail(4.4, 1.5, { { 0, Color(1, 0.55f, 0.12f, 0.95f) }, { 0.5f, Color(1, 0.24f, 0.04f, 0.6f) }, { 1, none } }, 1.45);
			flames.fraying = 1.3;
			flames.flow_speed = 2.0;
			flames.pieces = 14;
			LookTail2D &heart = tail(2.6, 0.7, { { 0, Color(1, 0.95f, 0.7f, 0.9f) }, { 1, Color(1, 0.4f, 0.05f, 0) } }, 1.7, 1.0);
			heart.fraying = 0.9;
			heart.flow_speed = 2.5;
			LookParticles2D &licks = particles(L::PICTURE_FLAME, 28, 0.42, 0.85, 0.15, { { 0, Color(1, 0.8f, 0.3f, 0.9f) }, { 0.5f, Color(1, 0.3f, 0.05f, 0.65f) }, { 1, none } }, 1.4);
			licks.area = 0.45;
			licks.pull = Vector2(0, -2.0f);
			licks.spin_degrees = 140;
			LookParticles2D &embers = particles(L::PICTURE_TWINKLE, 22, 0.8, 0.2, 0.04, { { 0, hot }, { 1, Color(1, 0.18f, 0.03f, 0) } }, 1.9, 1.0);
			embers.area = 0.7;
			embers.speed = 2.0;
			embers.swirl_degrees = 160;
			embers.pull = Vector2(0, -1.5f);
			body(L::PICTURE_FIRE, 2.3, { { 0, hot }, { 0.5f, orange }, { 1, red } }, 1.55, 0.75).animation_speed = 0.75;
			LookSatellites2D &balls = satellites(L::PICTURE_FIRE, 4, 0.62, 1.25, 260, { { 0, hot }, { 0.5f, orange }, { 1, red } }, 1.4, 0.8);
			balls.tilt_degrees = 52;
			LookSatellites2D &coals = satellites(L::PICTURE_ROCK, 7, 0.28, 1.5, -150, { { 0, Color(1, 0.7f, 0.3f) }, { 1, Color(0.3f, 0.08f, 0.05f) } }, 1.1, 0.1);
			coals.radius_random = 0.35;
			coals.spin_degrees = 180;
			burst(ON_HIT | ON_END, 0.2, 0.7, 2.6).scale = 1.9;
			thrown(L::PICTURE_SMOKE, 14, 1.1, 0.7, 1.8, { { 0, Color(0.5f, 0.2f, 0.1f, 0.7f) }, { 0.3f, Color(0.25f, 0.18f, 0.16f, 0.5f) }, { 1, Color(0.08f, 0.08f, 0.08f, 0) } }, 3.4, 3.0, 1.0, 0.0).pull = Vector2(0, -1.0f);
			LookParticles2D &blast = thrown(L::PICTURE_FLAME, 24, 0.45, 0.9, 0.18, { { 0, Color(1, 0.88f, 0.45f) }, { 0.5f, Color(1, 0.36f, 0.05f, 0.8f) }, { 1, none } }, 8.0, 5.0, 1.6);
			blast.spin_degrees = 200;
			LookParticles2D &sparks = thrown(L::PICTURE_SPARK, 22, 0.5, 0.45, 0.08, { { 0, Color(1, 0.95f, 0.7f) }, { 1, Color(1, 0.3f, 0.05f, 0) } }, 14.0, 4.0, 1.9, 1.0);
			sparks.facing = L::FACING_MOTION;
			sparks.stretch = 1.8;
			sparks.pull = Vector2(0, 9.0f);
			LookParticles2D &lumps = thrown(L::PICTURE_ROCK, 8, 0.7, 0.34, 0.12, { { 0, Color(1, 0.75f, 0.3f) }, { 0.4f, Color(0.7f, 0.2f, 0.06f) }, { 1, Color(0.15f, 0.06f, 0.05f, 0) } }, 7.0, 1.5, 1.2, 0.1);
			lumps.pull = Vector2(0, 14.0f);
			lumps.spin_degrees = 360;
			body(L::PICTURE_GLOW, 2.4, { { 0, white }, { 0.5f, Color(1, 0.6f, 0.15f, 0.85f) }, { 1, Color(1, 0.2f, 0.03f, 0.5f) } }, 1.7, 1.0);
			body(L::PICTURE_RING, 2.3, { { 0, Color(1, 0.9f, 0.7f, 0.8f) }, { 1, Color(1, 0.45f, 0.15f, 0.4f) } }, 1.4, 1.0);
			break;
		}
		default: { // Thunderstorm
			const Color sky(0.55f, 0.82f, 1.0f);
			const Color violet(0.4f, 0.3f, 1.0f);
			const Color none(0.2f, 0.15f, 0.9f, 0.0f);
			LookParticles2D &clouds = particles(L::PICTURE_SMOKE, 14, 1.0, 1.0, 1.8, { { 0, Color(0.28f, 0.3f, 0.45f, 0.0f) }, { 0.2f, Color(0.22f, 0.24f, 0.38f, 0.75f) }, { 1, Color(0.08f, 0.08f, 0.16f, 0) } }, 1.0, 0.0);
			clouds.area = 0.6;
			clouds.follow = 0.3;
			clouds.spin_degrees = 45;
			for (int k = 0; k < 4; ++k) {
				LookTail2D &arc = tail(3.6, 0.15, { { 0, white }, { 0.5f, Color(k % 2 == 0 ? sky : violet, 0.9f) }, { 1, none } }, 1.9, 1.0);
				arc.fraying = 0.0;
				arc.jaggedness = 0.35 + 0.1 * k;
				arc.pieces = 14;
			}
			LookParticles2D &rain = particles(L::PICTURE_SPARK, 14, 0.45, 0.4, 0.3, { { 0, Color(0.7f, 0.85f, 1, 0.0f) }, { 0.2f, Color(0.7f, 0.88f, 1, 0.8f) }, { 1, Color(0.4f, 0.6f, 1, 0) } }, 1.1, 0.5);
			rain.area = 0.9;
			rain.follow = 0.4;
			rain.speed = 0.0;
			rain.pull = Vector2(0, 12.0f);
			rain.facing = L::FACING_MOTION;
			LookParticles2D &sparks = particles(L::PICTURE_SPARK, 12, 0.28, 0.42, 0.08, { { 0, white }, { 0.5f, sky }, { 1, none } }, 1.9, 1.0);
			sparks.facing = L::FACING_OUTWARD;
			sparks.speed = 4.5;
			sparks.stretch = 1.7;
			body(L::PICTURE_ELECTRIC, 2.3, { { 0, white }, { 0.5f, sky }, { 1, violet } }, 1.6, 1.0);
			body(L::PICTURE_SMOKE, 1.5, { { 0, Color(0.45f, 0.48f, 0.68f) }, { 1, Color(0.12f, 0.12f, 0.25f) } }, 1.0, 0.0).spin_degrees = 60;
			body(L::PICTURE_ELECTRIC, 1.2, { { 0, white }, { 0.5f, Color(0.8f, 0.93f, 1) }, { 1, sky } }, 1.8, 1.0);
			LookSatellites2D &motes = satellites(L::PICTURE_ELECTRIC, 6, 0.5, 1.35, 380, { { 0, white }, { 0.5f, sky }, { 1, violet } }, 1.5, 1.0);
			motes.radius_random = 0.35;
			motes.breathing = 0.25;
			motes.breathing_speed = 3.0;
			burst(ON_HIT | ON_BOUNCE, 0.14, 0.8, 2.1).scale = 1.6;
			LookParticles2D &shower = thrown(L::PICTURE_SPARK, 26, 0.36, 0.6, 0.1, { { 0, white }, { 0.5f, sky }, { 1, none } }, 15.0, 6.0, 1.9, 1.0);
			shower.facing = L::FACING_OUTWARD;
			shower.stretch = 2.0;
			thrown(L::PICTURE_SMOKE, 10, 0.9, 0.7, 1.7, { { 0, Color(0.3f, 0.32f, 0.5f, 0.7f) }, { 1, Color(0.08f, 0.08f, 0.16f, 0) } }, 3.0, 3.0, 1.0, 0.0);
			body(L::PICTURE_ELECTRIC, 2.6, { { 0, white }, { 0.5f, sky }, { 1, violet } }, 1.9, 1.0);
			body(L::PICTURE_RING, 2.2, { { 0, Color(0.9f, 0.97f, 1, 0.8f) }, { 1, Color(violet, 0.4f) } }, 1.4, 1.0);
			break;
		}
	}
}

} // namespace BlastBullets2D
