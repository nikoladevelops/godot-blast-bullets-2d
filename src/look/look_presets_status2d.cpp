// What a status throws off whoever has it (BulletStatus2D's presets). Sizes
// count in how big that one is; a burst with every_sec goes on until the status
// ends, one without it is thrown once, when it begins.
#include "look/look_presets2d.hpp"

#include "combat/bullet_status2d.hpp"

using namespace godot;

namespace BlastBullets2D {

namespace {
using L = LookLayer2D;
using S = BulletStatus2D;
} // namespace

TypedArray<LookBurst2D> LookPresets2D::make_status_bursts(int preset) {
	LookPresets2D made;
	made.status(preset);
	return made.bursts;
}

void LookPresets2D::status(int preset) {
	const Color white(1, 1, 1);
	// A few particles, over and over.
	const auto again = [this](double every_sec) {
		burst(0).every_sec = every_sec;
	};
	switch (preset) {
		case S::PRESET_BURNING:
		case S::PRESET_MOLTEN: {
			const bool lava = preset == S::PRESET_MOLTEN;
			again(0.11);
			LookParticles2D &flames = thrown(L::PICTURE_FLAME, 3, 0.55, 0.42, 0.12, { { 0, Color(1, 0.86f, 0.42f, 0.0f) }, { 0.15f, Color(1, 0.72f, 0.25f, 0.9f) }, { 0.55f, Color(1, 0.32f, 0.05f, 0.6f) }, { 1, Color(0.4f, 0.04f, 0.02f, 0) } }, 0.25, 0.5, 1.5);
			flames.area = 0.42;
			flames.pull = Vector2(0, -2.6f);
			flames.spin_degrees = 70;
			LookParticles2D &embers = thrown(L::PICTURE_TWINKLE, 2, 0.8, 0.11, 0.03, { { 0, Color(1, 0.92f, 0.55f) }, { 1, Color(1, 0.25f, 0.03f, 0) } }, 0.5, 0.6, 2.0, 1.0);
			embers.area = 0.45;
			embers.pull = Vector2(0, -2.0f);
			again(0.3);
			LookParticles2D &smoke = thrown(L::PICTURE_SMOKE, 1, 1.0, 0.35, 0.85, { { 0, Color(0.16f, 0.12f, 0.12f, 0.0f) }, { 0.3f, Color(0.14f, 0.11f, 0.11f, 0.32f) }, { 1, Color(0.06f, 0.06f, 0.07f, 0) } }, 0.2, 0.5, 1.0, 0.0);
			smoke.area = 0.3;
			smoke.pull = Vector2(0, -1.9f);
			if (lava) {
				again(0.35);
				LookParticles2D &drops = thrown(L::PICTURE_DROP, 2, 0.55, 0.16, 0.08, { { 0, Color(1, 0.9f, 0.5f) }, { 0.4f, Color(1, 0.4f, 0.05f) }, { 1, Color(0.35f, 0.04f, 0.02f, 0) } }, 0.3, 0.3, 1.5, 0.5);
				drops.area = 0.4;
				drops.pull = Vector2(0, 5.0f);
			}
			break;
		}
		case S::PRESET_FROZEN:
		case S::PRESET_CHILLED: {
			if (preset == S::PRESET_FROZEN) { // it snaps shut
				burst(0, 0.22, 1.5, 0.85);
				body(L::PICTURE_RING, 1.5, { { 0, Color(0.9f, 0.98f, 1, 0.9f) }, { 1, Color(0.35f, 0.7f, 1, 0.5f) } }, 1.3, 1.0);
				LookParticles2D &chips = thrown(L::PICTURE_SHARD, 9, 0.45, 0.2, 0.06, { { 0, white }, { 1, Color(0.45f, 0.75f, 1, 0) } }, 2.6, 4.0, 1.2, 0.3);
				chips.area = 0.4;
				chips.spin_degrees = 300;
			}
			again(preset == S::PRESET_FROZEN ? 0.22 : 0.3);
			LookParticles2D &mist = thrown(L::PICTURE_SMOKE, 1, 1.0, 0.45, 0.8, { { 0, Color(0.75f, 0.92f, 1, 0.0f) }, { 0.3f, Color(0.75f, 0.92f, 1, 0.3f) }, { 1, Color(0.4f, 0.7f, 1, 0) } }, 0.15, 0.4, 1.0, 0.5);
			mist.area = 0.4;
			mist.pull = Vector2(0, 0.5f);
			LookParticles2D &flakes = thrown(L::PICTURE_SNOWFLAKE, 1, 0.9, 0.17, 0.08, { { 0, white }, { 1, Color(0.6f, 0.85f, 1, 0) } }, 0.25, 0.4, 1.3, 0.8);
			flakes.area = 0.5;
			flakes.pull = Vector2(0, 0.9f);
			flakes.spin_degrees = 160;
			break;
		}
		case S::PRESET_POISONED:
		case S::PRESET_CORRODED: {
			const bool acid = preset == S::PRESET_CORRODED;
			const Color tone = acid ? Color(0.85f, 1.0f, 0.2f) : Color(0.5f, 1.0f, 0.25f);
			again(0.24);
			LookParticles2D &bubbles = thrown(L::PICTURE_BUBBLE, 2, 0.85, 0.16, 0.24, { { 0, Color(tone, 0.0f) }, { 0.15f, Color(tone, 0.95f) }, { 0.85f, Color(tone, 0.8f) }, { 1, Color(tone, 0) } }, 0.2, 0.4, 1.3, 0.4);
			bubbles.area = 0.45;
			bubbles.pull = Vector2(0, -1.3f);
			bubbles.facing = L::FACING_UPRIGHT;
			again(0.45);
			LookParticles2D &fumes = thrown(L::PICTURE_SMOKE, 1, 1.1, 0.4, 0.9, { { 0, Color(tone * 0.5f, 0.0f) }, { 0.3f, Color(tone * 0.45f, 0.35f) }, { 1, Color(tone * 0.2f, 0) } }, 0.2, 0.4, 1.0, acid ? 0.5 : 0.2);
			fumes.area = 0.35;
			fumes.pull = Vector2(0, -1.0f);
			if (acid) {
				LookParticles2D &drips = thrown(L::PICTURE_TEAR, 1, 0.5, 0.17, 0.1, { { 0, tone }, { 1, Color(tone * 0.5f, 0) } }, 0.1, 0.1, 1.3, 0.4);
				drips.area = 0.4;
				drips.facing = L::FACING_UPRIGHT;
				drips.pull = Vector2(0, 5.0f);
			}
			break;
		}
		case S::PRESET_SHOCKED: {
			again(0.13);
			LookParticles2D &arcs = thrown(L::PICTURE_ELECTRIC, 1, 0.12, 0.95, 1.15, { { 0, Color(0.9f, 0.97f, 1) }, { 1, Color(0.3f, 0.55f, 1, 0.2f) } }, 0.0, 0.0, 1.5, 1.0);
			arcs.area = 0.15;
			LookParticles2D &sparks = thrown(L::PICTURE_SPARK, 3, 0.25, 0.22, 0.06, { { 0, white }, { 1, Color(0.35f, 0.6f, 1, 0) } }, 3.0, 4.0, 1.8, 1.0);
			sparks.area = 0.35;
			sparks.facing = L::FACING_OUTWARD;
			break;
		}
		case S::PRESET_PETRIFIED: {
			burst(0);
			LookParticles2D &dust = thrown(L::PICTURE_SMOKE, 8, 0.9, 0.35, 0.8, { { 0, Color(0.6f, 0.56f, 0.5f, 0.6f) }, { 1, Color(0.35f, 0.33f, 0.3f, 0) } }, 1.0, 2.0, 1.0, 0.0);
			dust.area = 0.4;
			again(0.5);
			LookParticles2D &grit = thrown(L::PICTURE_ROCK, 1, 0.6, 0.13, 0.08, { { 0, Color(0.7f, 0.66f, 0.6f) }, { 1, Color(0.4f, 0.38f, 0.35f, 0) } }, 0.2, 0.2, 1.0, 0.0);
			grit.area = 0.4;
			grit.pull = Vector2(0, 5.0f);
			grit.spin_degrees = 240;
			break;
		}
		case S::PRESET_SOAKED: {
			again(0.2);
			LookParticles2D &drops = thrown(L::PICTURE_TEAR, 2, 0.5, 0.17, 0.1, { { 0, Color(0.75f, 0.93f, 1, 0.9f) }, { 1, Color(0.2f, 0.5f, 1, 0) } }, 0.2, 0.2, 1.1, 0.3);
			drops.area = 0.42;
			drops.facing = L::FACING_UPRIGHT;
			drops.pull = Vector2(0, 5.5f);
			break;
		}
		case S::PRESET_CURSED: {
			again(0.2);
			LookParticles2D &wisps = thrown(L::PICTURE_SMOKE, 1, 0.9, 0.4, 0.7, { { 0, Color(0.35f, 0.08f, 0.55f, 0.0f) }, { 0.3f, Color(0.3f, 0.06f, 0.5f, 0.6f) }, { 1, Color(0.05f, 0, 0.1f, 0) } }, 0.3, 0.4, 1.0, 0.1);
			wisps.area = 0.42;
			wisps.pull = Vector2(0, -1.3f);
			again(1.1);
			LookParticles2D &skull = thrown(L::PICTURE_SKULL, 1, 1.0, 0.36, 0.5, { { 0, Color(0.85f, 0.6f, 1, 0.0f) }, { 0.2f, Color(0.85f, 0.6f, 1, 0.9f) }, { 1, Color(0.5f, 0.15f, 0.9f, 0) } }, 0.0, 0.0, 1.2, 0.6);
			skull.area = 0.2;
			skull.facing = L::FACING_UPRIGHT;
			skull.pull = Vector2(0, -1.6f);
			break;
		}
		case S::PRESET_BLESSED: {
			again(0.2);
			LookParticles2D &motes = thrown(L::PICTURE_TWINKLE, 2, 0.9, 0.2, 0.06, { { 0, Color(1, 1, 0.85f, 0) }, { 0.2f, Color(1, 0.97f, 0.75f) }, { 1, Color(1, 0.75f, 0.25f, 0) } }, 0.2, 0.3, 1.7, 1.0);
			motes.area = 0.5;
			motes.pull = Vector2(0, -1.1f);
			again(0.6);
			LookParticles2D &plus = thrown(L::PICTURE_PLUS, 1, 0.8, 0.22, 0.26, { { 0, Color(0.8f, 1, 0.75f, 0) }, { 0.2f, Color(0.8f, 1, 0.7f) }, { 1, Color(0.4f, 1, 0.5f, 0) } }, 0.0, 0.0, 1.3, 0.6);
			plus.area = 0.42;
			plus.facing = L::FACING_UPRIGHT;
			plus.pull = Vector2(0, -1.5f);
			break;
		}
		case S::PRESET_BLEEDING: {
			again(0.22);
			LookParticles2D &drops = thrown(L::PICTURE_TEAR, 2, 0.6, 0.18, 0.12, { { 0, Color(0.95f, 0.1f, 0.1f) }, { 0.7f, Color(0.6f, 0.02f, 0.03f) }, { 1, Color(0.3f, 0, 0, 0) } }, 0.5, 0.5, 1.0, 0.0);
			drops.area = 0.35;
			drops.facing = L::FACING_FLIGHT;
			drops.pull = Vector2(0, 6.0f);
			break;
		}
		case S::PRESET_ENRAGED: {
			again(0.25);
			LookParticles2D &steam = thrown(L::PICTURE_GUST, 1, 0.5, 0.35, 0.6, { { 0, Color(1, 0.5f, 0.35f, 0.0f) }, { 0.2f, Color(1, 0.35f, 0.2f, 0.7f) }, { 1, Color(0.8f, 0.05f, 0.02f, 0) } }, 1.2, 1.5, 1.3, 0.8);
			steam.area = 0.35;
			steam.facing = L::FACING_FLIGHT;
			steam.pull = Vector2(0, -2.0f);
			break;
		}
		case S::PRESET_GHOSTLY: {
			again(0.3);
			LookParticles2D &haze = thrown(L::PICTURE_SOFT, 2, 0.9, 0.5, 0.2, { { 0, Color(0.7f, 0.92f, 1, 0) }, { 0.3f, Color(0.7f, 0.92f, 1, 0.22f) }, { 1, Color(0.4f, 0.6f, 1, 0) } }, 0.3, 0.4, 1.2, 1.0);
			haze.area = 0.45;
			haze.pull = Vector2(0, -0.8f);
			break;
		}
		case S::PRESET_GLITCHED: {
			again(0.09);
			LookParticles2D &blocks = thrown(L::PICTURE_PAPER, 2, 0.14, 0.22, 0.22, { { 0, Color(0.1f, 1, 0.95f, 0.9f) }, { 0.5f, Color(1, 0.1f, 0.7f, 0.9f) }, { 1, Color(1, 1, 1, 0.8f) } }, 0.0, 0.0, 1.4, 0.8);
			blocks.area = 0.55;
			blocks.facing = L::FACING_UPRIGHT;
			blocks.hue_random_degrees = 60;
			break;
		}
		case S::PRESET_SLIMED: {
			again(0.35);
			LookParticles2D &drips = thrown(L::PICTURE_DROP, 1, 0.8, 0.22, 0.14, { { 0, Color(0.7f, 1, 0.45f) }, { 1, Color(0.2f, 0.6f, 0.2f, 0) } }, 0.05, 0.1, 1.0, 0.1);
			drips.area = 0.4;
			drips.pull = Vector2(0, 3.0f);
			break;
		}
		case S::PRESET_SANDED: {
			again(0.16);
			LookParticles2D &grains = thrown(L::PICTURE_GRAINS, 2, 0.7, 0.35, 0.45, { { 0, Color(0.95f, 0.8f, 0.5f, 0.0f) }, { 0.2f, Color(0.95f, 0.8f, 0.5f, 0.8f) }, { 1, Color(0.7f, 0.5f, 0.25f, 0) } }, 0.4, 0.5, 1.0, 0.0);
			grains.area = 0.45;
			grains.pull = Vector2(0, 2.2f);
			grains.spin_degrees = 90;
			break;
		}
		default: { // Shielded
			burst(0, 0.3, 1.6, 1.0);
			body(L::PICTURE_RING, 1.6, { { 0, Color(0.85f, 0.97f, 1, 0.9f) }, { 1, Color(0.3f, 0.7f, 1, 0.5f) } }, 1.4, 1.0);
			again(0.5);
			LookParticles2D &glints = thrown(L::PICTURE_TWINKLE, 2, 0.5, 0.2, 0.05, { { 0, white }, { 1, Color(0.3f, 0.75f, 1, 0) } }, 0.0, 0.0, 1.8, 1.0);
			glints.area = 0.6;
			break;
		}
	}
}

} // namespace BlastBullets2D
