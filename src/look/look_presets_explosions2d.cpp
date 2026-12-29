// The parts of BulletExplosion2D's presets. Sizes count in how wide the
// explosion is (twice its radius), so a particle thrown with a speed of 2 and a
// drag of 4 ends at its rim; delay_sec puts the parts one after another.
#include "look/look_presets2d.hpp"

#include "combat/bullet_explosion2d.hpp"

using namespace godot;

namespace BlastBullets2D {

namespace {
using L = LookLayer2D;
using E = BulletExplosion2D;
} // namespace

TypedArray<LookBurst2D> LookPresets2D::make_explosion_bursts(int preset) {
	LookPresets2D made;
	made.explosion(preset);
	return made.bursts;
}

void LookPresets2D::explosion(int preset) {
	const Color white(1, 1, 1);
	const auto part = [this](double delay_sec, double flash_sec = 0.15, double flash_from = 0.6, double flash_to = 1.4) {
		burst(0, flash_sec, flash_from, flash_to).delay_sec = delay_sec;
	};
	// The light of it: gone before one can look at it.
	const auto flash = [this, &white](const Color &tone, double size) {
		body(L::PICTURE_GLOW, size, { { 0, white }, { 0.4f, Color(tone.lerp(Color(1, 1, 1), 0.4f), 0.95f) }, { 1, Color(tone, 0.55f) } }, 1.9, 1.0);
	};
	const auto ring = [this](const Color &tone, double size, double brightness = 1.4) {
		body(L::PICTURE_RING, size, { { 0, Color(tone.lerp(Color(1, 1, 1), 0.6f), 0.9f) }, { 1, Color(tone, 0.6f) } }, brightness, 1.0);
	};
	const auto sparks = [this, &white](const Color &tone, int count, double size, double speed, double life_sec) {
		LookParticles2D &made = thrown(L::PICTURE_SPARK, count, life_sec, size, size * 0.2, { { 0, white }, { 0.4f, tone }, { 1, Color(tone, 0) } }, speed, 4.0, 2.0, 1.0);
		made.facing = L::FACING_OUTWARD;
		made.stretch = 1.9;
		made.size_random = 0.6;
	};
	const auto smoke = [this](const Color &light, const Color &dark, int count, double life_sec, double size, double speed) -> LookParticles2D & {
		LookParticles2D &made = thrown(L::PICTURE_SMOKE, count, life_sec, size, size * 1.9, { { 0, Color(light, 0) }, { 0.12f, light }, { 0.5f, Color(light.lerp(dark, 0.6f), light.a * 0.7f) }, { 1, Color(dark, 0) } }, speed, 3.2, 1.0, 0.0);
		made.pull = Vector2(0, -0.35f);
		made.spin_degrees = 50;
		made.size_random = 0.45;
		made.area = 0.12;
		return made;
	};

	switch (preset) {
		case E::PRESET_FIREBALL:
		case E::PRESET_BIG_BLAST:
		case E::PRESET_CLUSTER: {
			const bool big = preset == E::PRESET_BIG_BLAST;
			const Color orange(1.0f, 0.46f, 0.07f);
			const auto fire = [&](int count, double life_sec, double size, double speed) {
				LookParticles2D &made = thrown(L::PICTURE_FLAME, count, life_sec, size, size * 0.45, { { 0, Color(1, 0.97f, 0.78f) }, { 0.18f, Color(1, 0.75f, 0.25f) }, { 0.5f, Color(1, 0.33f, 0.05f, 0.85f) }, { 1, Color(0.3f, 0.03f, 0.02f, 0) } }, speed, 4.5, 1.7, 0.75);
				made.spin_degrees = 140;
				made.size_random = 0.45;
				made.area = 0.1;
			};
			if (preset == E::PRESET_CLUSTER) {
				// Small ones around the first, one after another.
				for (int k = 0; k < 7; ++k) {
					part(k == 0 ? 0.0 : 0.09 + 0.055 * k, 0.14, 0.5, 1.2);
					const double turn = 2.4 * k;
					open_burst->offset = k == 0 ? Vector2() : Vector2((real_t)(0.3 * Math::cos(turn)), (real_t)(0.3 * Math::sin(turn)));
					open_burst->scatter = k == 0 ? 0.0 : 0.08;
					smoke(Color(0.33f, 0.24f, 0.2f, 0.7f), Color(0.08f, 0.07f, 0.08f), 5, 0.9, 0.22, 0.45);
					fire(9, 0.38, 0.24, 0.75);
					sparks(Color(1, 0.6f, 0.15f), 6, 0.13, 1.5, 0.35);
					flash(orange, 0.55);
				}
				break;
			}
			part(0.06);
			smoke(Color(0.34f, 0.25f, 0.21f, 0.8f), Color(0.07f, 0.06f, 0.07f), big ? 20 : 12, big ? 1.7 : 1.1, 0.36, 1.05);
			part(0.0, big ? 0.3 : 0.2, 0.35, 1.0);
			fire(big ? 26 : 18, big ? 0.62 : 0.46, 0.42, 1.55);
			sparks(Color(1, 0.6f, 0.15f), big ? 26 : 14, 0.17, 3.4, 0.5);
			LookParticles2D &embers = thrown(L::PICTURE_TWINKLE, big ? 22 : 10, big ? 1.2 : 0.8, 0.07, 0.02, { { 0, Color(1, 0.93f, 0.6f) }, { 1, Color(1, 0.25f, 0.03f, 0) } }, 1.9, 2.6, 2.2, 1.0);
			embers.pull = Vector2(0, 0.5f);
			embers.size_random = 0.6;
			flash(orange, big ? 1.5 : 1.25);
			if (big) {
				part(0.0, 0.42, 0.15, 1.35);
				ring(Color(1.0f, 0.55f, 0.2f), 1.0, 1.2);
				part(0.1, 0.16, 0.5, 1.0); // it goes off a second time
				fire(14, 0.5, 0.34, 0.9);
				flash(Color(1.0f, 0.35f, 0.05f), 0.9);
			}
			break;
		}
		case E::PRESET_FROST_NOVA:
		case E::PRESET_ICE_SHATTER: {
			const bool nova = preset == E::PRESET_FROST_NOVA;
			const Color ice(0.55f, 0.85f, 1.0f);
			part(0.0, nova ? 0.4 : 0.2, 0.15, nova ? 1.0 : 0.9);
			LookParticles2D &fog = smoke(Color(0.78f, 0.93f, 1, 0.42f), Color(0.3f, 0.55f, 0.95f), nova ? 16 : 6, 1.0, 0.32, nova ? 1.5 : 0.8);
			fog.pull = Vector2();
			LookParticles2D &shards = thrown(L::PICTURE_SHARD, nova ? 26 : 16, nova ? 0.75 : 0.7, nova ? 0.17 : 0.26, 0.05, { { 0, white }, { 0.5f, Color(0.72f, 0.93f, 1) }, { 1, Color(0.2f, 0.5f, 1, 0) } }, nova ? 2.4 : 2.1, 3.4, 1.35, 0.25);
			shards.pull = nova ? Vector2() : Vector2(0, 2.6f);
			shards.spin_degrees = nova ? 0 : 420;
			shards.facing = nova ? L::FACING_OUTWARD : L::FACING_RANDOM;
			shards.stretch = nova ? 1.7 : 1.2;
			shards.size_random = 0.6;
			LookParticles2D &flakes = thrown(L::PICTURE_SNOWFLAKE, nova ? 14 : 5, 1.1, 0.12, 0.05, { { 0, white }, { 1, Color(0.6f, 0.85f, 1, 0) } }, 1.2, 2.4, 1.4, 0.8);
			flakes.spin_degrees = 180;
			flakes.pull = Vector2(0, 0.3f);
			flash(ice, nova ? 0.9 : 0.7);
			if (nova) {
				ring(ice, 1.0, 1.7);
				part(0.09, 0.4, 0.1, 1.0);
				ring(Color(0.35f, 0.7f, 1.0f), 0.82, 1.3);
				body(L::PICTURE_SNOWFLAKE, 0.95, { { 0, Color(1, 1, 1, 0.95f) }, { 1, Color(0.5f, 0.85f, 1, 0.6f) } }, 1.4, 0.8);
			}
			break;
		}
		case E::PRESET_TOXIC_CLOUD: {
			part(0.0, 0.25, 0.3, 0.8);
			LookParticles2D &cloud = smoke(Color(0.36f, 0.72f, 0.16f, 0.62f), Color(0.05f, 0.16f, 0.04f), 22, 2.4, 0.34, 0.9);
			cloud.pull = Vector2(0, -0.08f);
			cloud.swirl_degrees = 40;
			LookParticles2D &bubbles = thrown(L::PICTURE_BUBBLE, 16, 1.6, 0.07, 0.13, { { 0, Color(0.7f, 1, 0.35f, 0) }, { 0.1f, Color(0.7f, 1, 0.35f) }, { 0.9f, Color(0.6f, 1, 0.3f, 0.8f) }, { 1, Color(0.6f, 1, 0.3f, 0) } }, 0.9, 2.2, 1.3, 0.4);
			bubbles.area = 0.3;
			bubbles.pull = Vector2(0, -0.35f);
			bubbles.facing = L::FACING_UPRIGHT;
			flash(Color(0.55f, 1, 0.2f), 0.7);
			part(0.18);
			LookParticles2D &skull = thrown(L::PICTURE_SKULL, 1, 1.1, 0.42, 0.55, { { 0, Color(0.85f, 1, 0.6f, 0) }, { 0.2f, Color(0.85f, 1, 0.6f, 0.75f) }, { 1, Color(0.4f, 0.8f, 0.2f, 0) } }, 0, 0, 1.2, 0.5);
			skull.area = 0;
			skull.facing = L::FACING_UPRIGHT;
			skull.pull = Vector2(0, -0.35f);
			break;
		}
		case E::PRESET_ACID_SPLASH:
		case E::PRESET_WATER_SPLASH:
		case E::PRESET_BLOOD_BURST: {
			const bool acid = preset == E::PRESET_ACID_SPLASH;
			const bool water = preset == E::PRESET_WATER_SPLASH;
			const Color light = acid ? Color(0.9f, 1.0f, 0.35f) : water ? Color(0.78f, 0.94f, 1.0f)
																		: Color(0.95f, 0.16f, 0.14f);
			const Color deep = acid ? Color(0.3f, 0.62f, 0.05f) : water ? Color(0.08f, 0.35f, 0.85f)
																		: Color(0.35f, 0.0f, 0.02f);
			const double glow = acid ? 0.45 : water ? 0.2
													: 0.0;
			part(0.0, 0.32, 0.2, 0.95);
			LookParticles2D &spray = smoke(Color(light.lerp(deep, 0.35f), water ? 0.4f : 0.5f), deep, 9, 0.6, 0.26, 1.1);
			spray.pull = Vector2(0, 0.3f);
			LookParticles2D &drops = thrown(L::PICTURE_TEAR, 24, 0.7, 0.13, 0.05, { { 0, light }, { 0.6f, light.lerp(deep, 0.5f) }, { 1, Color(deep, 0) } }, 2.3, 2.6, 1.15, glow);
			drops.facing = L::FACING_FLIGHT;
			drops.pull = Vector2(0, 2.8f);
			drops.size_random = 0.6;
			LookParticles2D &blobs = thrown(L::PICTURE_DROP, 8, 0.6, 0.2, 0.06, { { 0, light }, { 0.5f, light.lerp(deep, 0.35f) }, { 1, Color(deep, 0) } }, 1.4, 2.4, 1.05, glow * 0.6);
			blobs.pull = Vector2(0, 2.0f);
			blobs.size_random = 0.5;
			if (water || acid) {
				ring(light, 0.95, water ? 1.0 : 1.2);
			}
			if (acid) {
				part(0.2);
				LookParticles2D &fizz = thrown(L::PICTURE_BUBBLE, 14, 0.9, 0.05, 0.1, { { 0, Color(light, 0) }, { 0.15f, light }, { 1, Color(light, 0) } }, 0.3, 1.0, 1.3, 0.5);
				fizz.area = 0.38;
				fizz.pull = Vector2(0, -0.6f);
			}
			break;
		}
		case E::PRESET_THUNDERCLAP: {
			const Color blue(0.35f, 0.62f, 1.0f);
			part(0.0, 0.14, 0.7, 1.1);
			flash(blue, 1.35);
			body(L::PICTURE_ELECTRIC, 1.1, { { 0, white }, { 1, blue } }, 1.8, 1.0);
			sparks(Color(0.6f, 0.82f, 1), 22, 0.16, 3.4, 0.4);
			part(0.0, 0.3, 0.1, 1.15);
			ring(blue, 1.0, 1.7);
			for (int k = 0; k < 3; ++k) { // it strikes again and again
				part(0.07 + 0.075 * k, 0.09, 0.9, 1.05);
				LookBody2D &arcs = body(L::PICTURE_ELECTRIC, 1.0 - 0.14 * k, { { 0, white }, { 1, Color(blue, 0.7f) } }, 1.7, 1.0);
				arcs.rotation_degrees = 70.0 * (k + 1);
			}
			part(0.1);
			smoke(Color(0.4f, 0.48f, 0.62f, 0.35f), Color(0.08f, 0.1f, 0.18f), 8, 0.9, 0.3, 0.9);
			break;
		}
		case E::PRESET_LAVA_BURST: {
			part(0.05);
			smoke(Color(0.26f, 0.15f, 0.13f, 0.75f), Color(0.06f, 0.05f, 0.06f), 12, 1.3, 0.34, 0.9);
			part(0.0, 0.24, 0.3, 1.0);
			LookParticles2D &blobs = thrown(L::PICTURE_DROP, 18, 1.0, 0.19, 0.07, { { 0, Color(1, 0.95f, 0.6f) }, { 0.35f, Color(1, 0.5f, 0.07f) }, { 0.8f, Color(0.6f, 0.1f, 0.03f) }, { 1, Color(0.2f, 0.03f, 0.02f, 0) } }, 2.2, 2.0, 1.6, 0.4);
			blobs.pull = Vector2(0, 2.4f);
			blobs.size_random = 0.6;
			LookParticles2D &rocks = thrown(L::PICTURE_ROCK, 9, 0.9, 0.15, 0.09, { { 0, Color(0.5f, 0.24f, 0.14f) }, { 1, Color(0.16f, 0.1f, 0.1f, 0) } }, 1.9, 1.8, 1.0, 0.0);
			rocks.pull = Vector2(0, 2.6f);
			rocks.spin_degrees = 360;
			sparks(Color(1, 0.5f, 0.1f), 12, 0.13, 2.8, 0.5);
			flash(Color(1, 0.4f, 0.05f), 1.1);
			break;
		}
		case E::PRESET_SAND_BLAST:
		case E::PRESET_STONE_CRUMBLE: {
			const bool stone = preset == E::PRESET_STONE_CRUMBLE;
			const Color light = stone ? Color(0.72f, 0.69f, 0.64f) : Color(0.96f, 0.8f, 0.5f);
			const Color dark = stone ? Color(0.27f, 0.26f, 0.26f) : Color(0.55f, 0.36f, 0.17f);
			part(0.0, 0.35, 0.2, 1.0);
			LookParticles2D &dust = smoke(Color(light, 0.65f), dark, stone ? 12 : 18, stone ? 1.1 : 1.4, 0.34, 1.25);
			dust.pull = Vector2(0, -0.1f);
			if (stone) {
				LookParticles2D &rocks = thrown(L::PICTURE_ROCK, 16, 0.95, 0.23, 0.17, { { 0, light }, { 0.8f, light.lerp(dark, 0.4f) }, { 1, Color(dark, 0) } }, 1.7, 1.9, 1.0, 0.0);
				rocks.pull = Vector2(0, 3.4f);
				rocks.spin_degrees = 300;
				rocks.size_random = 0.65;
			} else {
				LookParticles2D &grains = thrown(L::PICTURE_GRAINS, 22, 1.0, 0.26, 0.34, { { 0, light }, { 0.7f, Color(light.lerp(dark, 0.4f), 0.8f) }, { 1, Color(dark, 0) } }, 2.0, 2.6, 1.05, 0.0);
				grains.pull = Vector2(0, 0.8f);
				grains.spin_degrees = 90;
				grains.size_random = 0.5;
				ring(light, 0.95, 0.9);
			}
			break;
		}
		case E::PRESET_VOID_COLLAPSE: {
			const Color violet(0.62f, 0.2f, 1.0f);
			// First everything is drawn in ...
			part(0.0, 0.34, 1.25, 0.15);
			ring(violet, 1.0, 1.5);
			body(L::PICTURE_DARK, 0.8, { { 0, Color(0.55f, 0.2f, 0.9f) }, { 0.5f, Color(0.12f, 0.02f, 0.22f) }, { 1, Color(0, 0, 0.02f) } }, 1.0, 0.0);
			LookParticles2D &drawn = thrown(L::PICTURE_TWINKLE, 18, 0.34, 0.1, 0.03, { { 0, Color(violet, 0) }, { 0.3f, Color(0.85f, 0.6f, 1) }, { 1, violet } }, 0.0, 0.0, 1.8, 1.0);
			drawn.area = 0.5;
			drawn.swirl_degrees = 160;
			// ... then it bursts.
			part(0.3, 0.3, 0.1, 1.1);
			LookParticles2D &wisps = smoke(Color(0.34f, 0.08f, 0.55f, 0.75f), Color(0.03f, 0, 0.06f), 14, 1.0, 0.3, 1.45);
			wisps.pull = Vector2();
			wisps.swirl_degrees = 90;
			sparks(Color(0.8f, 0.45f, 1), 18, 0.14, 2.9, 0.45);
			flash(violet, 0.95);
			ring(Color(0.8f, 0.5f, 1.0f), 1.0, 1.6);
			break;
		}
		case E::PRESET_HOLY_FLASH: {
			const Color gold(1.0f, 0.82f, 0.35f);
			part(0.0, 0.36, 0.3, 1.05);
			body(L::PICTURE_STAR, 1.25, { { 0, white }, { 0.5f, Color(1, 0.95f, 0.7f) }, { 1, Color(gold, 0.6f) } }, 1.6, 1.0);
			flash(gold, 1.3);
			ring(gold, 1.0, 1.6);
			LookParticles2D &rays = thrown(L::PICTURE_SPARK, 16, 0.5, 0.3, 0.1, { { 0, white }, { 1, Color(gold, 0) } }, 2.2, 4.0, 1.7, 1.0);
			rays.facing = L::FACING_OUTWARD;
			rays.stretch = 2.4;
			part(0.08);
			LookParticles2D &motes = thrown(L::PICTURE_TWINKLE, 20, 1.3, 0.11, 0.03, { { 0, white }, { 0.5f, Color(1, 0.92f, 0.6f) }, { 1, Color(gold, 0) } }, 1.0, 2.0, 2.0, 1.0);
			motes.pull = Vector2(0, -0.3f);
			motes.size_random = 0.6;
			break;
		}
		case E::PRESET_PLASMA_BURST: {
			const Color teal(0.1f, 1.0f, 0.85f);
			const Color pink(1.0f, 0.2f, 0.85f);
			part(0.0, 0.26, 0.2, 1.05);
			LookParticles2D &blobs = thrown(L::PICTURE_ORB, 14, 0.5, 0.18, 0.03, { { 0, white }, { 0.4f, teal }, { 1, Color(0.1f, 0.4f, 1, 0) } }, 2.2, 4.2, 1.7, 0.9);
			blobs.size_random = 0.6;
			sparks(teal, 18, 0.14, 3.2, 0.4);
			body(L::PICTURE_ELECTRIC, 0.95, { { 0, white }, { 1, teal } }, 1.6, 1.0);
			flash(teal, 1.1);
			part(0.05, 0.34, 0.1, 1.1);
			ring(pink, 1.0, 1.7);
			part(0.11, 0.34, 0.1, 0.95);
			ring(teal, 1.0, 1.5);
			break;
		}
		case E::PRESET_SHOCKWAVE: {
			part(0.0, 0.4, 0.08, 1.05);
			ring(Color(0.85f, 0.93f, 1.0f), 1.0, 1.5);
			part(0.06, 0.4, 0.05, 0.86);
			ring(Color(0.55f, 0.72f, 0.95f), 1.0, 1.1);
			part(0.0, 0.12, 0.6, 1.2);
			flash(Color(0.8f, 0.9f, 1.0f), 0.5);
			LookParticles2D &dust = thrown(L::PICTURE_GUST, 14, 0.45, 0.2, 0.3, { { 0, Color(0.9f, 0.95f, 1, 0.0f) }, { 0.2f, Color(0.9f, 0.95f, 1, 0.6f) }, { 1, Color(0.7f, 0.8f, 1, 0) } }, 2.4, 4.6, 1.0, 0.5);
			dust.facing = L::FACING_OUTWARD;
			break;
		}
		case E::PRESET_SMOKE_PUFF: {
			part(0.0);
			LookParticles2D &puff = smoke(Color(0.86f, 0.87f, 0.9f, 0.8f), Color(0.42f, 0.43f, 0.48f), 18, 1.4, 0.36, 1.15);
			puff.pull = Vector2(0, -0.2f);
			break;
		}
		case E::PRESET_SCRAP_METAL: {
			const Color steel(0.78f, 0.82f, 0.88f);
			part(0.05);
			smoke(Color(0.24f, 0.24f, 0.26f, 0.7f), Color(0.06f, 0.06f, 0.07f), 10, 1.1, 0.32, 0.95);
			part(0.0, 0.18, 0.4, 1.0);
			const auto scrap = [&](int picture, int count, double size, const Color &tone) {
				LookParticles2D &made = thrown(picture, count, 1.0, size, size * 0.85, { { 0, tone }, { 0.85f, tone.darkened(0.35f) }, { 1, Color(tone.darkened(0.6f), 0) } }, 1.9, 1.8, 1.05, 0.0);
				made.pull = Vector2(0, 3.0f);
				made.spin_degrees = 540;
				made.size_random = 0.5;
			};
			scrap(L::PICTURE_GEAR, 6, 0.17, Color(0.85f, 0.65f, 0.32f));
			scrap(L::PICTURE_METAL, 7, 0.14, steel);
			scrap(L::PICTURE_SHARD, 8, 0.15, steel);
			LookParticles2D &fire = thrown(L::PICTURE_FLAME, 12, 0.4, 0.34, 0.14, { { 0, Color(1, 0.95f, 0.7f) }, { 0.4f, Color(1, 0.5f, 0.1f, 0.9f) }, { 1, Color(0.3f, 0.04f, 0.02f, 0) } }, 1.4, 4.6, 1.6, 0.8);
			fire.spin_degrees = 140;
			sparks(Color(1, 0.75f, 0.3f), 20, 0.13, 3.6, 0.5);
			flash(Color(1, 0.7f, 0.3f), 1.0);
			break;
		}
		default: { // Confetti
			part(0.0, 0.2, 0.3, 1.0);
			const auto paper = [this](int picture, int count, double size, double glow) {
				LookParticles2D &made = thrown(picture, count, 1.7, size, size * 0.8, { { 0, Color(1, 0.3f, 0.35f) }, { 0.85f, Color(1, 0.3f, 0.35f) }, { 1, Color(1, 0.3f, 0.35f, 0) } }, 2.3, 2.6, 1.2, glow);
				made.hue_random_degrees = 180;
				made.pull = Vector2(0, 0.75f);
				made.spin_degrees = 480;
				made.size_random = 0.4;
			};
			paper(L::PICTURE_PAPER, 34, 0.1, 0.0);
			paper(L::PICTURE_TWINKLE, 12, 0.13, 0.9);
			paper(L::PICTURE_STAR, 6, 0.12, 0.5);
			flash(Color(1, 0.85f, 0.5f), 0.8);
			break;
		}
	}
}

} // namespace BlastBullets2D
