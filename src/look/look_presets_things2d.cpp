#include "look/bullet_look2d.hpp"
#include "look/look_presets2d.hpp"

using namespace godot;

namespace BlastBullets2D {

using L = LookLayer2D;
using P = BulletLook2D;

// Steel, gold, arrows, shuriken.
void LookPresets2D::metal(int preset) {
	const Color white(1, 1, 1);
	const Color silver(0.78f, 0.84f, 0.92f);
	const Color iron(0.22f, 0.26f, 0.34f);

	if (preset == P::PRESET_GOLD) {
		const Color light(1.0f, 0.95f, 0.65f);
		const Color gold(1.0f, 0.74f, 0.18f);
		const Color bronze(0.5f, 0.24f, 0.03f);
		LookTail2D &shine = tail(2.2, 0.4, { { 0, Color(light, 0.75f) }, { 1, Color(gold, 0.0f) } }, 1.3, 0.95);
		shine.fraying = 0.3;
		LookParticles2D &coins = particles(L::PICTURE_COIN, 5, 0.7, 0.3, 0.22, { { 0, light }, { 0.5f, gold }, { 1, Color(bronze, 0.2f) } }, 1.05, 0.05);
		coins.area = 0.3;
		coins.speed = 1.2;
		coins.pull = Vector2(0, 7.0f);
		coins.spin_degrees = 300;
		LookParticles2D &glints = particles(L::PICTURE_TWINKLE, 9, 0.5, 0.32, 0.05, { { 0, white }, { 1, Color(gold, 0.0f) } }, 1.7, 1.0);
		glints.area = 0.5;
		glints.follow = 0.4;
		body(L::PICTURE_METAL, 1.25, { { 0, Color(1, 1, 0.9f) }, { 0.45f, gold }, { 1, bronze } }, 1.15, 0.05);
		satellites(L::PICTURE_COIN, 4, 0.36, 0.92, 200, { { 0, light }, { 0.5f, gold }, { 1, bronze } }, 1.1, 0.05).tilt_degrees = 40;
		burst(ON_HIT, 0.14, 0.6, 1.5);
		LookParticles2D &rain = thrown(L::PICTURE_COIN, 13, 0.75, 0.42, 0.3, { { 0, light }, { 0.5f, gold }, { 1, Color(bronze, 0.1f) } }, 7.0, 1.2, 1.1, 0.05);
		rain.pull = Vector2(0, 16.0f);
		rain.spin_degrees = 400;
		thrown(L::PICTURE_TWINKLE, 11, 0.6, 0.42, 0.05, { { 0, white }, { 1, Color(gold, 0.0f) } }, 5.0, 3.0, 1.8, 1.0);
		body(L::PICTURE_GLOW, 1.7, { { 0, white }, { 0.5f, Color(gold, 0.8f) }, { 1, Color(gold, 0.4f) } }, 1.4, 1.0);
		return;
	}

	const bool arrow = preset == P::PRESET_ARROW;
	const bool star = preset == P::PRESET_SHURIKEN;
	LookTail2D &air = tail(arrow ? 2.6 : (star ? 1.8 : 2.0), arrow ? 0.16 : (star ? 0.9 : 0.6), { { 0, Color(1, 1, 1, arrow ? 0.5f : 0.35f) }, { 1, Color(silver, 0.0f) } }, 1.0, 0.4);
	air.fraying = arrow ? 0.0 : 0.4;
	if (arrow) {
		LookBody2D &shaft = body(L::PICTURE_ARROW, 2.0, { { 0, Color(0.96f, 0.97f, 1) }, { 0.35f, Color(0.88f, 0.86f, 0.8f) }, { 0.6f, Color(0.62f, 0.4f, 0.2f) }, { 1, Color(0.2f, 0.11f, 0.06f) } }, 1.0, 0.0);
		shaft.offset = Vector2(-0.35f, 0);
		LookParticles2D &fluff = particles(L::PICTURE_FEATHER, 1, 1.1, 0.24, 0.18, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(1, 1, 1, 0) } }, 1.0, 0.0);
		fluff.pull = Vector2(0, 0.8f);
		fluff.spin_degrees = 120;
	} else if (star) {
		LookBody2D &blur = body(L::PICTURE_RING, 1.5, { { 0, Color(1, 1, 1, 0.3f) }, { 1, Color(silver, 0.2f) } }, 1.0, 0.5);
		blur.pulse = 0.04;
		body(L::PICTURE_SHURIKEN, 1.6, { { 0, white }, { 0.45f, silver }, { 1, iron } }, 1.05, 0.05).spin_degrees = 1080;
	} else {
		LookParticles2D &shine = particles(L::PICTURE_SPARK, 6, 0.3, 0.3, 0.08, { { 0, white }, { 1, Color(1, 0.7f, 0.3f, 0) } }, 1.6, 1.0);
		shine.facing = L::FACING_MOTION;
		shine.speed = 2.0;
		shine.pull = Vector2(0, 5.0f);
		body(L::PICTURE_METAL, 1.25, { { 0, white }, { 0.45f, silver }, { 1, iron } }, 1.05, 0.0).animation_speed = 0.5;
		LookSatellites2D &gears = satellites(L::PICTURE_GEAR, 3, 0.42, 0.95, 160, { { 0, white }, { 0.5f, silver }, { 1, iron } }, 1.0, 0.0);
		gears.spin_degrees = 240;
		gears.tilt_degrees = 30;
	}
	burst(ON_HIT | ON_BOUNCE, 0.1, 0.6, 1.3);
	LookParticles2D &sparks = thrown(L::PICTURE_SPARK, arrow ? 8 : 15, 0.38, 0.4, 0.08, { { 0, white }, { 0.4f, Color(1, 0.85f, 0.5f) }, { 1, Color(1, 0.35f, 0.05f, 0) } }, 12.0, 4.0, 1.8, 1.0);
	sparks.facing = L::FACING_MOTION;
	sparks.pull = Vector2(0, 14.0f);
	sparks.stretch = 1.5;
	const int piece = arrow ? L::PICTURE_FEATHER : (star ? L::PICTURE_SHARD : L::PICTURE_GEAR);
	LookParticles2D &pieces = thrown(piece, arrow ? 3 : 6, 0.7, 0.36, 0.2, { { 0, white }, { 0.5f, silver }, { 1, Color(iron, 0.0f) } }, arrow ? 3.0 : 6.0, 1.5, 1.0, 0.0);
	pieces.pull = Vector2(0, arrow ? 3.0f : 14.0f);
	pieces.spin_degrees = 360;
	body(L::PICTURE_STAR, 1.3, { { 0, white }, { 0.5f, Color(1, 0.9f, 0.6f, 0.9f) }, { 1, Color(1, 0.5f, 0.1f, 0.4f) } }, 1.6, 1.0);
}

// Sound waves, music.
void LookPresets2D::sound(int preset) {
	const Color white(1, 1, 1);
	const bool music = preset == P::PRESET_MUSIC;
	const Color tone = music ? Color(1.0f, 0.5f, 0.85f) : Color(0.45f, 0.85f, 1.0f);
	const Color deep = music ? Color(0.45f, 0.2f, 1.0f) : Color(0.15f, 0.35f, 1.0f);
	if (music) {
		for (int k = 0; k < 2; ++k) {
			LookTail2D &staff = tail(3.0, 0.1, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(k == 0 ? tone : deep, 0.0f) } }, 1.3, 0.8);
			staff.fraying = 0.0;
			staff.wave = 0.3;
			staff.wave_count = 1.0;
			staff.wave_speed = 1.0;
			staff.wave_phase_degrees = 60.0 * k;
			staff.pieces = 14;
		}
		LookParticles2D &notes = particles(L::PICTURE_NOTE, 7, 0.9, 0.42, 0.3, { { 0, Color(1, 1, 1, 0.0f) }, { 0.15f, white }, { 0.5f, tone }, { 1, Color(deep, 0.0f) } }, 1.3, 0.3);
		notes.facing = L::FACING_UPRIGHT;
		notes.area = 0.4;
		notes.speed = 0.8;
		notes.pull = Vector2(0, -1.5f);
		notes.hue_random_degrees = 140;
		body(L::PICTURE_GLOW, 1.6, { { 0, Color(tone, 0.5f) }, { 1, Color(deep, 0.35f) } }, 1.1, 1.0).pulse = 0.15;
		LookBody2D &lead = body(L::PICTURE_NOTE, 1.35, { { 0, white }, { 1, tone } }, 1.35, 0.15);
		lead.upright = true;
		lead.pulse = 0.1;
	} else {
		LookBody2D &waves = body(L::PICTURE_SOUND_WAVES, 2.3, { { 0, white }, { 0.5f, tone }, { 1, deep } }, 1.4, 0.7);
		waves.animation_speed = 1.5;
		LookParticles2D &rings = particles(L::PICTURE_RING, 4, 0.6, 0.4, 1.7, { { 0, Color(tone, 0.8f) }, { 1, Color(deep, 0.0f) } }, 1.2, 0.9);
		rings.area = 0.0;
		rings.speed = 0.0;
		LookTail2D &hum = tail(1.8, 0.7, { { 0, Color(tone, 0.4f) }, { 1, Color(deep, 0.0f) } }, 1.1, 1.0);
		hum.wave = 0.1;
		hum.wave_count = 3.0;
		hum.wave_speed = 4.0;
	}
	burst(ON_HIT, 0.25, 0.4, 2.2);
	body(L::PICTURE_RING, 2.0, { { 0, white }, { 1, Color(tone, 0.6f) } }, 1.4, 1.0);
	body(L::PICTURE_RING, 1.2, { { 0, white }, { 1, Color(deep, 0.6f) } }, 1.4, 1.0);
	LookParticles2D &out = thrown(music ? L::PICTURE_NOTE : L::PICTURE_TWINKLE, music ? 9 : 12, 0.7, 0.45, 0.2, { { 0, white }, { 0.5f, tone }, { 1, Color(deep, 0.0f) } }, 5.0, 3.0, 1.4, music ? 0.3 : 1.0);
	out.facing = L::FACING_UPRIGHT;
	out.hue_random_degrees = music ? 140 : 0;
}

// Blossom, hearts, confetti, healing.
void LookPresets2D::joy(int preset) {
	const Color white(1, 1, 1);
	const bool blossom = preset == P::PRESET_BLOSSOM;
	const bool heart = preset == P::PRESET_HEART;
	const bool confetti = preset == P::PRESET_CONFETTI;
	const Color light = blossom ? Color(1.0f, 0.9f, 0.95f) : (heart ? Color(1.0f, 0.75f, 0.85f) : (confetti ? Color(1.0f, 0.45f, 0.45f) : Color(0.85f, 1.0f, 0.85f)));
	const Color tone = blossom ? Color(1.0f, 0.62f, 0.8f) : (heart ? Color(1.0f, 0.25f, 0.45f) : (confetti ? Color(1.0f, 0.25f, 0.25f) : Color(0.35f, 1.0f, 0.55f)));
	const Color deep = blossom ? Color(0.85f, 0.3f, 0.6f) : (heart ? Color(0.6f, 0.02f, 0.2f) : (confetti ? Color(0.7f, 0.12f, 0.12f) : Color(0.05f, 0.6f, 0.35f)));
	const int piece = blossom ? L::PICTURE_PETAL : (heart ? L::PICTURE_HEART : (confetti ? L::PICTURE_PAPER : L::PICTURE_PLUS));

	if (!confetti) {
		LookTail2D &light_trail = tail(2.3, 0.5, { { 0, Color(light, 0.6f) }, { 1, Color(tone, 0.0f) } }, 1.15, 0.85);
		light_trail.fraying = 0.4;
	}
	LookParticles2D &pieces = particles(piece, confetti ? 20 : 9, confetti ? 1.0 : 0.95, confetti ? 0.3 : 0.36, 0.2, { { 0, light }, { 0.7f, tone }, { 1, Color(deep, 0.0f) } }, 1.1, 0.05);
	pieces.area = 0.35;
	pieces.speed = confetti ? 1.8 : 0.8;
	pieces.pull = Vector2(0, heart || preset == P::PRESET_HEAL ? -1.4f : 1.6f);
	if (heart || preset == P::PRESET_HEAL) {
		pieces.facing = L::FACING_UPRIGHT;
	} else {
		pieces.spin_degrees = confetti ? 420 : 200;
	}
	pieces.hue_random_degrees = confetti ? 360 : 20;
	LookParticles2D &glitter = particles(L::PICTURE_TWINKLE, 7, 0.6, 0.22, 0.04, { { 0, white }, { 1, Color(tone, 0.0f) } }, 1.5, 1.0);
	glitter.area = 0.5;
	glitter.hue_random_degrees = confetti ? 360 : 0;
	if (confetti) {
		LookBody2D &ball = body(L::PICTURE_ORB, 0.95, { { 0, white }, { 0.5f, light }, { 1, deep } }, 1.1, 0.0);
		ball.hue_random_degrees = 360;
		LookSatellites2D &ribbons = satellites(L::PICTURE_PAPER, 7, 0.28, 0.75, 300, { { 0, light }, { 1, tone } }, 1.05, 0.0);
		ribbons.hue_random_degrees = 360;
		ribbons.spin_degrees = 300;
		ribbons.radius_random = 0.2;
	} else {
		body(L::PICTURE_GLOW, 1.8, { { 0, Color(tone, 0.4f) }, { 1, Color(tone, 0.25f) } }, 1.0, 1.0);
		LookBody2D &main = body(blossom ? L::PICTURE_FLOWER : piece, 1.35, { { 0, white }, { 0.3f, light.lerp(tone, heart ? 0.9f : 0.4f) }, { 1, deep } }, 1.1, 0.05);
		if (blossom) {
			main.spin_degrees = 120;
			LookSatellites2D &petals = satellites(L::PICTURE_PETAL, 6, 0.36, 0.95, 160, { { 0, light }, { 1, tone } }, 1.05, 0.0);
			petals.radius_random = 0.2;
			petals.tilt_degrees = 25;
		} else {
			main.upright = true;
			main.pulse = 0.12;
			main.pulse_speed = heart ? 2.5 : 1.5;
			satellites(heart ? L::PICTURE_HEART : L::PICTURE_TWINKLE, 4, 0.28, 0.9, 150, { { 0, white }, { 1, tone } }, 1.3, heart ? 0.05 : 1.0).facing = L::FACING_UPRIGHT;
		}
	}
	burst(confetti || preset == P::PRESET_HEAL ? ON_HIT | ON_END : ON_HIT, 0.2, 0.6, 1.7);
	LookParticles2D &out = thrown(piece, confetti ? 26 : 14, confetti ? 1.1 : 0.8, 0.42, 0.22, { { 0, light }, { 0.7f, tone }, { 1, Color(deep, 0.0f) } }, confetti ? 8.0 : 5.0, 3.0, 1.1, 0.05);
	out.pull = Vector2(0, pieces.pull.y * 2.0f);
	out.hue_random_degrees = pieces.hue_random_degrees;
	if (pieces.facing == L::FACING_UPRIGHT) {
		out.facing = L::FACING_UPRIGHT;
	} else {
		out.spin_degrees = 360;
	}
	thrown(L::PICTURE_TWINKLE, 9, 0.6, 0.36, 0.05, { { 0, white }, { 1, Color(tone, 0.0f) } }, 6.0, 4.0, 1.6, 1.0).hue_random_degrees = confetti ? 360 : 0;
	body(L::PICTURE_RING, 1.6, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(tone, 0.5f) } }, 1.2, 0.9);
}

// Sun, moon, curse, radiation.
void LookPresets2D::omen(int preset) {
	const Color white(1, 1, 1);
	Color light;
	Color tone;
	Color deep;
	int piece = L::PICTURE_TWINKLE;
	switch (preset) {
		case P::PRESET_SUN: {
			light = Color(1.0f, 0.96f, 0.7f);
			tone = Color(1.0f, 0.7f, 0.15f);
			deep = Color(1.0f, 0.25f, 0.03f);
			tail(2.6, 1.0, { { 0, Color(tone, 0.7f) }, { 1, Color(deep, 0.0f) } }, 1.4, 1.0).fraying = 0.8;
			body(L::PICTURE_GLOW, 2.6, { { 0, Color(tone, 0.45f) }, { 1, Color(deep, 0.3f) } }, 1.1, 1.0).pulse = 0.08;
			body(L::PICTURE_STAR, 2.3, { { 0, light }, { 0.5f, Color(tone, 0.8f) }, { 1, Color(deep, 0.4f) } }, 1.3, 1.0).spin_degrees = 45;
			LookParticles2D &flares = particles(L::PICTURE_FLAME, 14, 0.5, 0.5, 0.12, { { 0, light }, { 0.5f, Color(tone, 0.7f) }, { 1, Color(deep, 0.0f) } }, 1.5, 0.9);
			flares.area = 0.5;
			flares.speed = 1.6;
			flares.follow = 0.8;
			body(L::PICTURE_FIRE, 1.4, { { 0, white }, { 0.5f, light }, { 1, tone } }, 1.6, 0.6).animation_speed = 0.375;
			satellites(L::PICTURE_TWINKLE, 6, 0.34, 1.15, 90, { { 0, white }, { 1, tone } }, 1.6, 1.0).tilt_degrees = 65;
			break;
		}
		case P::PRESET_MOON: {
			light = Color(0.96f, 0.97f, 1.0f);
			tone = Color(0.65f, 0.75f, 1.0f);
			deep = Color(0.2f, 0.22f, 0.6f);
			LookTail2D &night = tail(3.0, 0.8, { { 0, Color(tone, 0.55f) }, { 1, Color(deep, 0.0f) } }, 1.1, 0.8);
			night.fraying = 0.6;
			LookParticles2D &stars = particles(L::PICTURE_TWINKLE, 13, 0.9, 0.3, 0.05, { { 0, white }, { 0.5f, light }, { 1, Color(tone, 0.0f) } }, 1.6, 1.0);
			stars.area = 0.6;
			stars.speed = 0.3;
			body(L::PICTURE_GLOW, 2.0, { { 0, Color(tone, 0.45f) }, { 1, Color(deep, 0.35f) } }, 1.0, 1.0);
			body(L::PICTURE_CRESCENT, 1.5, { { 0, white }, { 0.5f, light }, { 1, tone } }, 1.25, 0.1);
			satellites(L::PICTURE_TWINKLE, 5, 0.34, 1.0, -110, { { 0, white }, { 1, tone } }, 1.6, 1.0).breathing = 0.15;
			break;
		}
		case P::PRESET_CURSE: {
			light = Color(0.9f, 1.0f, 0.8f);
			tone = Color(0.5f, 0.95f, 0.3f);
			deep = Color(0.28f, 0.04f, 0.42f);
			piece = L::PICTURE_SKULL;
			LookTail2D &hex = tail(2.8, 1.0, { { 0, Color(deep, 0.95f) }, { 1, Color(0.08f, 0, 0.14f, 0) } }, 1.0, 0.0);
			hex.fraying = 1.3;
			LookParticles2D &haze = particles(L::PICTURE_SMOKE, 9, 0.8, 0.5, 1.1, { { 0, Color(deep, 0.0f) }, { 0.2f, Color(deep, 0.65f) }, { 1, Color(0.08f, 0, 0.12f, 0) } }, 1.0, 0.0);
			haze.pull = Vector2(0, -1.0f);
			LookParticles2D &wisps = particles(L::PICTURE_FLAME, 9, 0.5, 0.42, 0.1, { { 0, Color(light, 0.9f) }, { 0.5f, Color(tone, 0.6f) }, { 1, Color(deep, 0.0f) } }, 1.3);
			wisps.pull = Vector2(0, -2.0f);
			body(L::PICTURE_DARK, 1.8, { { 0, tone }, { 0.5f, Color(0.3f, 0.45f, 0.15f) }, { 1, Color(0.06f, 0, 0.1f) } }, 1.2, 0.1);
			LookBody2D &skull = body(L::PICTURE_SKULL, 1.1, { { 0, white }, { 0.4f, light }, { 1, Color(0.05f, 0.1f, 0.03f) } }, 1.15, 0.0);
			skull.upright = true;
			LookSatellites2D &eyes = satellites(L::PICTURE_EYE, 3, 0.4, 1.05, 120, { { 0, light }, { 0.5f, tone }, { 1, Color(0.1f, 0, 0.15f) } }, 1.15, 0.05);
			eyes.facing = L::FACING_UPRIGHT;
			eyes.breathing = 0.12;
			break;
		}
		default: { // Radiation
			light = Color(0.95f, 1.0f, 0.6f);
			tone = Color(0.65f, 1.0f, 0.1f);
			deep = Color(0.15f, 0.5f, 0.02f);
			LookTail2D &haze = tail(2.2, 0.8, { { 0, Color(tone, 0.5f) }, { 1, Color(deep, 0.0f) } }, 1.3, 1.0);
			haze.fraying = 1.0;
			LookParticles2D &waves = particles(L::PICTURE_RING, 3, 0.8, 0.5, 2.2, { { 0, Color(tone, 0.7f) }, { 1, Color(deep, 0.0f) } }, 1.2, 1.0);
			waves.area = 0.0;
			waves.speed = 0.0;
			waves.follow = 1.0;
			LookParticles2D &motes = particles(L::PICTURE_SOFT, 11, 0.6, 0.2, 0.05, { { 0, light }, { 1, Color(tone, 0.0f) } }, 1.6, 1.0);
			motes.area = 0.6;
			motes.speed = 1.2;
			body(L::PICTURE_GLOW, 1.7, { { 0, Color(tone, 0.5f) }, { 1, Color(deep, 0.4f) } }, 1.2, 1.0).pulse = 0.12;
			body(L::PICTURE_ORB, 0.9, { { 0, white }, { 0.5f, light }, { 1, tone } }, 1.4, 0.4);
			for (int k = 0; k < 3; ++k) { // an atom's shells
				LookSatellites2D &shell = satellites(L::PICTURE_SOFT, 2, 0.26, 1.05, k == 1 ? -420 : 420, { { 0, white }, { 1, tone } }, 1.7, 1.0);
				shell.tilt_degrees = 28 + 26 * k;
			}
			break;
		}
	}
	burst(ON_HIT, 0.2, 0.5, 1.9);
	LookParticles2D &out = thrown(piece, 12, 0.7, 0.46, 0.1, { { 0, white }, { 0.4f, light }, { 1, Color(tone, 0.0f) } }, 6.0, 4.0, 1.4, piece == L::PICTURE_SKULL ? 0.2 : 1.0);
	if (piece == L::PICTURE_SKULL) {
		out.facing = L::FACING_UPRIGHT;
		out.pull = Vector2(0, -4.0f);
		thrown(L::PICTURE_SMOKE, 8, 0.9, 0.6, 1.5, { { 0, Color(deep, 0.8f) }, { 1, Color(0.06f, 0, 0.1f, 0) } }, 2.6, 3.0, 1.0, 0.0);
	}
	LookParticles2D &rays = thrown(L::PICTURE_SPARK, 11, 0.36, 0.5, 0.1, { { 0, white }, { 0.5f, tone }, { 1, Color(tone, 0.0f) } }, 11.0, 5.0, 1.7, 1.0);
	rays.facing = L::FACING_OUTWARD;
	rays.stretch = 1.6;
	body(L::PICTURE_GLOW, 1.9, { { 0, white }, { 0.5f, Color(tone, 0.8f) }, { 1, Color(deep, 0.4f) } }, 1.4, 1.0);
	body(L::PICTURE_RING, 1.9, { { 0, Color(1, 1, 1, 0.8f) }, { 1, Color(tone, 0.5f) } }, 1.3, 1.0);
}

} // namespace BlastBullets2D
