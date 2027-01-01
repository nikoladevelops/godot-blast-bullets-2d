// LaserVolley2D drawing: one canvas item per laser, redrawn after every tick
// (and every rendered frame while physics interpolation is active, lerping
// last tick's geometry to this tick's: a sweeping beam stays on its muzzle
// mid-frame). Every body of a laser is ONE triangle array (a strip along each
// beam: stretched or tiled body frame, the color ramp along the length; no
// per-segment polygon, no triangulation); the charge, muzzle, tip, pierce and
// wall-impact animations play on their own clocks, drawn over the bodies.
// debug_get_draw_state reports exactly what _draw uses.

#include "laser/laser_volley2d.hpp"

#include "core/instance_color2d.hpp"
#include "core/color_math2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "laser/laser_body_strip2d.hpp"
#include "laser/laser_geometry2d.hpp"
#include "laser/laser_mesh2d.hpp"
#include "laser/lightning_arc2d.hpp"
#include "ysort/y_sort_stage2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace BlastBullets2D {

double LaserVolley2D::draw_fraction() const {
	if (factory != nullptr && factory_life != nullptr && *factory_life && factory->is_physics_interpolation_active()) {
		return Engine::get_singleton()->get_physics_interpolation_fraction();
	}
	return 1.0;
}

namespace {

real_t polyline_length2d(const std::vector<Vector2> &pts) {
	real_t total = 0.0;
	for (size_t k = 1; k < pts.size(); ++k) {
		total += segment_length2d(pts[k - 1], pts[k]);
	}
	return total;
}

// The piece of `pts` between arc lengths `from` and `to` (clamped).
void sub_polyline2d(const std::vector<Vector2> &pts, real_t from, real_t to, std::vector<Vector2> &r_out) {
	r_out.clear();
	if (pts.empty()) {
		return;
	}
	real_t walked = 0.0;
	bool started = false;
	for (size_t k = 1; k < pts.size(); ++k) {
		const real_t seg = segment_length2d(pts[k - 1], pts[k]);
		const real_t seg_end = walked + seg;
		if (!started && from <= seg_end) {
			const real_t t = seg > (real_t)0.0 ? Math::clamp((from - walked) / seg, (real_t)0.0, (real_t)1.0) : (real_t)0.0;
			r_out.push_back(pts[k - 1].lerp(pts[k], t));
			started = true;
		}
		if (started) {
			if (to <= seg_end) {
				const real_t t = seg > (real_t)0.0 ? Math::clamp((to - walked) / seg, (real_t)0.0, (real_t)1.0) : (real_t)1.0;
				r_out.push_back(pts[k - 1].lerp(pts[k], t));
				return;
			}
			r_out.push_back(pts[k]);
		}
		walked = seg_end;
	}
	if (!started) {
		r_out.push_back(pts.back());
	}
	if (r_out.size() < 2) {
		r_out.push_back(r_out.back());
	}
}

} // namespace

void LaserVolley2D::interpolated_points(const Beam &b, double fraction, std::vector<Vector2> &r_points, bool *r_aligned) const {
	if (r_aligned != nullptr) {
		*r_aligned = true;
	}
	const real_t f = (real_t)Math::clamp(fraction, 0.0, 1.0);
	if (f >= (real_t)1.0 || b.prev_points.empty() || b.points.empty()) {
		r_points = b.points;
		return;
	}
	const LaserData2D *d = data.ptr();
	if (d != nullptr && d->type != LaserData2D::LASER_BEAM) {
		// A bolt or curvy body is the newest stretch of the path its head
		// flew: last tick's body plus what the head flew since. Its tail and
		// its head each glide along that path, so a growing trail, a
		// reflection or a turn never snaps (they used to while the point
		// count changed: half a second for a homing curvy laser).
		size_t joint = b.points.size();
		for (size_t k = b.points.size(); k-- > 0;) {
			if (b.points[k] == b.prev_points.back()) {
				joint = k;
				break;
			}
		}
		// A slow head moved its newest point instead of adding one (under a
		// pixel, Beam::head_extendable): last tick's head then sits on (within
		// a pixel of) the newest segment, and the path continues from there.
		if (joint == b.points.size() && b.points.size() >= 2) {
			const Vector2 a = b.points[b.points.size() - 2];
			const Vector2 ac = b.points.back() - a;
			const Vector2 ap = b.prev_points.back() - a;
			const real_t ac_sq = ac.x * ac.x + ac.y * ac.y;
			const real_t t = ac_sq > (real_t)0.0 ? Math::clamp((ap.x * ac.x + ap.y * ac.y) / ac_sq, (real_t)0.0, (real_t)1.0) : (real_t)0.0;
			const Vector2 off = ap - ac * t;
			if (off.x * off.x + off.y * off.y <= (real_t)1.0) {
				joint = b.points.size() - 2;
			}
		}
		if (joint < b.points.size()) {
			std::vector<Vector2> &path = interp_path_scratch;
			path = b.prev_points;
			path.insert(path.end(), b.points.begin() + (std::ptrdiff_t)joint + 1, b.points.end());
			const real_t prev_len = polyline_length2d(b.prev_points);
			const real_t total = polyline_length2d(path);
			const real_t now_len = polyline_length2d(b.points);
			const real_t from = Math::lerp((real_t)0.0, Math::max((real_t)0.0, total - now_len), f);
			const real_t to = Math::lerp(prev_len, total, f);
			sub_polyline2d(path, from, to, r_points);
			if (r_aligned != nullptr) {
				*r_aligned = false;
			}
			return;
		}
		// No shared path: the head flew farther in one tick than the body is
		// long (a fast bolt). That is flight, not a jump (a scripted jump
		// restarts the history): every point glides from where it was drawn.
		if (r_aligned != nullptr) {
			*r_aligned = false;
		}
		if (b.prev_points.size() == b.points.size()) {
			r_points.resize(b.points.size());
			for (size_t k = 0; k < b.points.size(); ++k) {
				r_points[k] = b.prev_points[k].lerp(b.points[k], f);
			}
			return;
		}
		// Another point count: the body keeps this tick's shape and glides
		// with its head.
		const Vector2 back = (b.prev_points.back() - b.points.back()) * ((real_t)1.0 - f);
		r_points.resize(b.points.size());
		for (size_t k = 0; k < b.points.size(); ++k) {
			r_points[k] = b.points[k] + back;
		}
		return;
	}
	const bool straight = b.points.size() == 2 && b.prev_points.size() == 2;
	if (straight) {
		// Muzzle, angle and length: a beam turning on its muzzle stays on it.
		const Vector2 muzzle = b.prev_points[0].lerp(b.points[0], f);
		const real_t angle = (real_t)Math::lerp_angle((double)b.prev_angle, (double)b.angle, (double)f);
		const real_t length = Math::lerp(b.prev_length, b.length_now, f);
		r_points.assign({ muzzle, muzzle + Vector2(Math::cos(angle), Math::sin(angle)) * length });
		return;
	}
	// Point by point. A reflection that appeared or vanished this tick grows
	// from (or shrinks into) the end of the shorter polyline instead of
	// snapping.
	const size_t n = b.points.size();
	r_points.resize(n);
	for (size_t k = 0; k < n; ++k) {
		const Vector2 from = b.prev_points[Math::min(k, b.prev_points.size() - 1)];
		r_points[k] = from.lerp(b.points[k], f);
	}
}

real_t LaserVolley2D::draw_width(double fraction) const {
	const real_t now = get_current_width();
	const real_t f = (real_t)Math::clamp(fraction, 0.0, 1.0);
	return f >= (real_t)1.0 ? now : Math::lerp(prev_width, now, f);
}

void LaserVolley2D::snap_beam_history(Beam &b) {
	b.prev_muzzle = b.points.empty() ? b.muzzle : b.points.front();
	b.prev_angle = b.angle;
	b.prev_length = b.length_now;
	b.prev_points = b.points;
	b.prev_impacts = b.impacts;
	for (Contact &c : b.contacts) {
		c.prev_position = c.position;
		c.has_prev = true;
	}
}

void LaserVolley2D::build_draw_frame(const Beam &b, double fraction, BeamDrawFrame2D &r_frame) const {
	bool aligned = true;
	interpolated_points(b, fraction, r_frame.points, &aligned);
	r_frame.pierces.clear();
	r_frame.impacts.clear();
	const std::vector<Vector2> &pts = r_frame.points;
	const real_t f = (real_t)Math::clamp(fraction, 0.0, 1.0);
	for (const Contact &c : b.contacts) {
		DrawMark2D m;
		m.position = c.has_prev && f < (real_t)1.0 ? c.prev_position.lerp(c.position, f) : c.position;
		m.angle = polyline_angle_at2d(pts, m.position);
		m.since = c.started;
		r_frame.pierces.push_back(m);
	}
	for (size_t k = 0; k < b.impacts.size(); ++k) {
		const Vector2 &impact = b.impacts[k];
		DrawMark2D m;
		m.position = impact;
		m.since = k < b.impact_since.size() ? b.impact_since[k] : clock;
		// An impact is a vertex of the beam (a reflection or the stop): it
		// rides the interpolated vertex and faces along the beam arriving.
		size_t vertex = b.points.size();
		if (aligned) {
			for (size_t v = 1; v < b.points.size() && v < pts.size(); ++v) {
				if (b.points[v] == impact) {
					vertex = v;
					break;
				}
			}
		} else if (!b.points.empty() && b.points.back() == impact && pts.size() >= 2) {
			vertex = pts.size() - 1;
		}
		if (vertex < pts.size()) {
			m.position = pts[vertex];
			m.angle = (pts[vertex] - pts[vertex - 1]).angle();
		} else {
			if (k < b.prev_impacts.size() && f < (real_t)1.0) {
				m.position = b.prev_impacts[k].lerp(impact, f);
			}
			m.angle = polyline_angle_at2d(pts, m.position);
		}
		r_frame.impacts.push_back(m);
	}
}

namespace {

struct BodyStyle2D {
	Color color;
	Gradient *ramp; // null: one color
	real_t half; // half the width
	bool tile;
	real_t tex_w;
	real_t scroll;
	real_t feather; // the width of each soft edge (one screen pixel in local units), 0 = hard edges
	real_t end_fade; // px over which the body fades out toward each end (0 = square ends)
};

// One beam's strip: a vertex pair per point (first the side that
// is below a beam flying right: v = 1, the bottom of the picture; then v = 0), joined at a miter where the beam turns by at most 90 degrees and
// split where it turns sharper (a reflection). A segment is cut into pieces
// for the color ramp (8 over the whole length, at least one per segment).
// Antialiased (feather > 0): four vertices per point instead, an outer one
// faded to alpha 0 half a feather beyond each edge and an inner one half a
// feather inside, so the drawn width stays the beam's and its edges blend
// over a screen pixel (hard edges crawl in whole pixels and stair-step).
void append_body_strip(LaserMesh2D &m, const std::vector<Vector2> &pts, const BodyStyle2D &s) {
	real_t total = 0.0;
	for (size_t k = 1; k < pts.size(); ++k) {
		total += segment_length2d(pts[k - 1], pts[k]);
	}
	if (!(total > (real_t)0.0) || !Math::is_finite(total)) {
		return;
	}
	const bool ramp = s.ramp != nullptr;
	const bool soft = s.feather > (real_t)0.0;
	// End fade: alpha 0 at both ends, full past `fade` from each (at most half
	// the body: a short beam fades in and straight back out).
	const real_t fade = Math::min(s.end_fade, total * (real_t)0.5);
	const bool fading = fade > (real_t)0.0;
	// Along the (possibly mitered) offset: the outer and inner edge scales.
	const real_t k_out = soft ? (s.half + s.feather * (real_t)0.5) / s.half : (real_t)1.0;
	const real_t k_in = soft ? Math::max((real_t)0.0, s.half - s.feather * (real_t)0.5) / s.half : (real_t)1.0;
	const real_t v_in = soft ? (k_out - k_in) / ((real_t)2.0 * k_out) : (real_t)0.0;
	auto pair = [&](const Vector2 &at, const Vector2 &offset, real_t dist, bool connect) {
		const real_t t = dist / total;
		Color col = s.color;
		if (ramp) {
			const Color sampled = s.ramp->sample(t);
			// A NaN/Inf ramp point would land in the vertex colors handed to
			// draw_polygon: the modulate stands instead.
			if (color_is_finite2d(sampled)) {
				col = col * sampled;
			}
		}
		if (fading) {
			col.a *= Math::clamp(Math::min(dist, total - dist) / fade, (real_t)0.0, (real_t)1.0);
		}
		const real_t u = s.tile ? (dist + s.scroll) / s.tex_w : t;
		if (m.cuts != nullptr) {
			m.grounds.add_same(soft ? 4 : 2, at);
		}
		if (!soft) {
			m.points.add_all({ at + offset, at - offset });
			m.colors.add_same(2, col);
			m.uvs.add_all({ Vector2(u, 1.0), Vector2(u, 0.0) });
			if (connect) {
				m.join<2>();
			}
			return;
		}
		Color clear = col;
		clear.a = 0.0;
		const Vector2 out = offset * k_out;
		const Vector2 in = offset * k_in;
		m.points.add_all({ at + out, at + in, at - in, at - out });
		m.colors.add_all({ clear, col, col, clear });
		m.uvs.add_all({ Vector2(u, 1.0), Vector2(u, (real_t)1.0 - v_in), Vector2(u, v_in), Vector2(u, 0.0) });
		if (connect) { // three quads: fade, body, fade
			m.join<4>();
		}
	};
	bool started = false;
	Vector2 prev_axis;
	Vector2 prev_normal;
	Vector2 last_end;
	real_t walked = 0.0;
	for (size_t k = 1; k < pts.size(); ++k) {
		const Vector2 a = pts[k - 1];
		const Vector2 c = pts[k];
		const real_t seg = segment_length2d(a, c);
		if (!(seg > (real_t)0.0)) {
			continue;
		}
		const Vector2 axis = (c - a) / seg;
		const Vector2 normal(-axis.y, axis.x);
		if (!started) {
			pair(a, normal * s.half, walked, false);
			started = true;
		} else {
			const real_t cos_turn = prev_axis.x * axis.x + prev_axis.y * axis.y;
			if (cos_turn >= (real_t)0.0) {
				// |n0 + n1|^2 = 2 + 2 cos: the miter reaches half / cos(turn / 2).
				pair(a, (prev_normal + normal) * (s.half / ((real_t)1.0 + cos_turn)), walked, true);
			} else {
				pair(a, prev_normal * s.half, walked, true);
				pair(a, normal * s.half, walked, false);
			}
		}
		const int pieces = ramp ? (int)Math::clamp(std::ceil((double)((real_t)8.0 * seg / total)), 1.0, 8.0) : 1;
		// Inner pairs along the segment: the color ramp pieces and, while the
		// ends fade, the two distances where the fade ends (alpha is linear
		// between pairs, so a pair there keeps the fade exact), in order.
		real_t cuts[10];
		int n = 0;
		for (int p = 1; p < pieces; ++p) {
			cuts[n++] = seg * (real_t)p / (real_t)pieces;
		}
		if (fading) {
			for (const real_t at : { fade - walked, total - fade - walked }) {
				if (at > (real_t)0.0 && at < seg) {
					cuts[n++] = at;
				}
			}
			std::sort(cuts, cuts + n);
			n = (int)(std::unique(cuts, cuts + n) - cuts);
		}
		for (int q = 0; q < n; ++q) {
			pair(a + axis * cuts[q], normal * s.half, walked + cuts[q], true);
		}
		walked += seg;
		prev_axis = axis;
		prev_normal = normal;
		last_end = c;
	}
	if (started) {
		pair(last_end, prev_normal * s.half, walked, true);
	}
}

// Main thread only; plain C++ storage (no Godot type outlives the engine).
LaserMesh2D &body_mesh_scratch() {
	static LaserMesh2D mesh;
	return mesh;
}

LaserBodyStrip2D &body_strip_scratch() {
	static LaserBodyStrip2D strip;
	return strip;
}

LightningArc2D &arc_scratch() {
	static LightningArc2D arc;
	return arc;
}

std::vector<LaserVolley2D::BeamDrawFrame2D> &draw_frames_scratch() {
	static std::vector<LaserVolley2D::BeamDrawFrame2D> frames;
	return frames;
}

std::vector<LaserVolley2D::LookMark2D> &look_marks_scratch() {
	static std::vector<LaserVolley2D::LookMark2D> marks;
	return marks;
}

} // namespace

real_t LaserVolley2D::feather() const {
	const Transform2D to_screen = get_global_transform_with_canvas(); // zoom, scaled parents
	const real_t scale = Math::max(to_screen.columns[0].length(), to_screen.columns[1].length());
	return Math::is_finite(scale) && scale > (real_t)1e-6 ? (real_t)1.0 / scale : (real_t)0.0;
}

// The line that tells where a charging laser will hit, soft like Godot's own
// antialiased lines: faded out over 1.25 px beyond its width.
void LaserVolley2D::build_warning_mesh(double fraction, LaserMesh2D &r_mesh) const {
	r_mesh.clear();
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active || phase != PHASE_CHARGING || !(tuning.charge_sec(*d) > 0.0) || !(d->warning_width > 0.0)) {
		return;
	}
	const double width = Math::min(d->warning_width, 1.0e7); // the math of a strip must stay finite
	const double soft = d->antialiased ? 1.25 * Math::min(width, 1.0) : 0.0;
	const BodyStyle2D style = { d->warning_color, nullptr, (real_t)((width + soft) * 0.5), false, 1.0, 0.0, (real_t)soft, 0.0 };
	std::vector<Vector2> line;
	for (const Beam &b : beams) {
		if (!b.spent) {
			interpolated_points(b, fraction, line);
			append_body_strip(r_mesh, line, style);
		}
	}
}

void LaserVolley2D::build_body_mesh(double fraction, LaserMesh2D &r_mesh, std::vector<BeamDrawFrame2D> *r_frames) const {
	r_mesh.clear();
	if (r_frames != nullptr) {
		r_frames->clear();
	}
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active || phase == PHASE_FINISHED || phase == PHASE_CHARGING) {
		return;
	}
	const real_t width = draw_width(fraction);
	Texture2D *body = anim_body.texture_at(clock - grow_started);
	// The scroll runs on the interpolated clock: a tiled body flows between
	// ticks instead of stepping each tick.
	BodyStyle2D style;
	// In double, then into a range the strip math keeps finite: width and
	// body_width_scale are each finite, but their product may overflow real_t,
	// and a subnormal half would overflow the antialias ratio (k_out). The
	// renderer must never receive a non-finite vertex (a GPU driver may hang).
	const double half_d = (double)width * d->body_width_scale * 0.5;
	style.half = (Math::is_finite(half_d) && half_d >= 1.0e-6) ? (real_t)Math::min(half_d, 1.0e15) : (real_t)0.0;
	style.tile = d->body_mode == LaserData2D::BODY_TILE && body != nullptr;
	style.tex_w = body != nullptr ? Math::max((real_t)1.0, body->get_size().x) : (real_t)1.0;
	// The scroll walks on the interpolated clock, wrapped into one texture
	// width. In double: body_scroll_speed accepts every value that fits a
	// real_t (~3.4e38) and its product with the clock overflows float after a
	// second, so an unchecked `u` reached the GPU as INF. A UV one texture
	// width off samples the same texel (the body repeats), so the wrap is the
	// same picture; a non-finite product scrolls nothing.
	const double scroll_d = -d->body_scroll_speed * (draw_clock(fraction) - grow_started);
	style.scroll = Math::is_finite(scroll_d) ? (real_t)Math::fposmod(scroll_d, (double)style.tex_w) : (real_t)0.0;
	style.feather = 0.0;
	style.end_fade = (real_t)d->body_end_fade;
	style.color = d->modulate;
	style.ramp = d->color_ramp.ptr();
	if (d->antialiased) {
		style.feather = feather();
	}
	const bool bodies = style.half > (real_t)0.0 && body_layer.look.is_null() && (lightning_layer.look.is_null() || lightning_layer.look->get_settings().keep_body);
	BeamDrawFrame2D local;
	for (const Beam &b : beams) {
		if (b.spent && (r_frames == nullptr || b.impacts.empty())) {
			continue;
		}
		BeamDrawFrame2D &frame = r_frames != nullptr ? r_frames->emplace_back() : local;
		build_draw_frame(b, fraction, frame);
		if (b.spent) {
			continue; // only its wall impact still plays (see _draw)
		}
		if (bodies && frame.points.size() >= 2) {
			append_body_strip(r_mesh, frame.points, style);
		}
	}
}

void LaserVolley2D::build_body_look(double fraction, const std::vector<BeamDrawFrame2D> &frames, LaserBodyStrip2D &r_strip) const {
	const LaserData2D &d = *data.ptr();
	const double scale = d.body_width_scale;
	r_strip.begin(body_layer.look->get_settings(), d.modulate, d.color_ramp, draw_width(fraction) * scale, get_full_width() * scale, d.body_end_fade);
	size_t at = 0;
	for (int i = 0; i < (int)beams.size(); ++i) {
		if (beams[i].spent && beams[i].impacts.empty()) {
			continue; // no frame of its own (build_body_mesh)
		}
		if (at >= frames.size()) {
			break;
		}
		const BeamDrawFrame2D &frame = frames[at++];
		if (!beams[i].spent && frame.points.size() >= 2) {
			r_strip.add_beam(frame.points, body_layer.place + (double)(i % 256) * 5.31);
		}
	}
	if (factory != nullptr && factory_life != nullptr && *factory_life) {
		body_layer.look->show_at(factory->laser_picture_sec(fraction));
	}
}

void LaserVolley2D::build_lightning(double fraction, const std::vector<BeamDrawFrame2D> &frames, LightningArc2D &r_arc) const {
	const LaserData2D &d = *data.ptr();
	const bool is_beam = d.type == LaserData2D::LASER_BEAM;
	r_arc.begin(lightning_layer.look->get_settings(), own_lightning_color, d.modulate, d.color_ramp, draw_width(fraction), get_full_width(), draw_clock(fraction) - grow_started, lightning_layer.seed);
	size_t at = 0;
	for (int i = 0; i < (int)beams.size(); ++i) {
		if (beams[i].spent && beams[i].impacts.empty()) {
			continue; // no frame of its own (build_body_mesh)
		}
		if (at >= frames.size()) {
			break;
		}
		const BeamDrawFrame2D &frame = frames[at++];
		if (beams[i].spent || frame.points.size() < 2) {
			continue;
		}
		r_arc.add_beam(frame.points, i, !is_beam);
		if (is_beam) {
			r_arc.add_flare(frame.points.front(), i);
		}
		r_arc.add_flare(frame.points.back(), i);
		for (const DrawMark2D &m : frame.pierces) {
			r_arc.add_flare(m.position, i);
		}
	}
	r_arc.finish();
}

Texture2D *LaserVolley2D::look_texture(int slot, double t) const {
	const LookLayer2D &layer = look_layers[slot];
	const LaserSpriteLook2D *look = layer.look.ptr();
	return look != nullptr ? layer.anim.texture_at(t * look->speed_scale) : nullptr;
}

bool LaserVolley2D::look_still_playing(int slot, double t) const {
	const LookLayer2D &layer = look_layers[slot];
	const double speed = layer.look.is_valid() ? layer.look->speed_scale : 1.0;
	return t * speed < layer.anim.total;
}

void LaserVolley2D::collect_look_marks(double fraction, const std::vector<BeamDrawFrame2D> &frames, std::vector<LookMark2D> &r_marks) const {
	r_marks.clear();
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active || phase == PHASE_FINISHED || !look_layers[0].item.is_valid()) {
		return;
	}
	auto mark = [&](int slot, double t, const Vector2 &pos, real_t angle) {
		const LaserSpriteLook2D *look = look_layers[slot].look.ptr();
		if (look == nullptr || !look->visible) {
			return;
		}
		Texture2D *tex = look_texture(slot, t);
		if (tex == nullptr) {
			return;
		}
		LookMark2D m;
		m.slot = slot;
		m.pose = look->pose_at(pos, angle);
		m.at = pos;
		m.texture = tex;
		m.color = d->modulate * look->modulate;
		r_marks.push_back(m);
	};
	if (phase == PHASE_CHARGING) {
		std::vector<Vector2> pts;
		for (const Beam &b : beams) {
			if (b.spent) {
				continue;
			}
			interpolated_points(b, fraction, pts);
			if (pts.size() >= 2) {
				mark(LaserData2D::LOOK_CHARGE, clock, pts[0], (pts[1] - pts[0]).angle());
			}
		}
		return;
	}
	size_t fi = 0;
	for (const Beam &b : beams) {
		if (b.spent && b.impacts.empty()) {
			continue;
		}
		if (fi >= frames.size()) {
			break;
		}
		const BeamDrawFrame2D &frame = frames[fi++];
		const std::vector<Vector2> &pts = frame.points;
		if (!b.spent && pts.size() >= 2) {
			if (d->type == LaserData2D::LASER_BEAM) {
				mark(LaserData2D::LOOK_MUZZLE, clock - grow_started, pts.front(), (pts[1] - pts[0]).angle());
			}
			const Ref<LaserSpriteLook2D> &tip = d->looks[LaserData2D::LOOK_TIP];
			if (tip.is_null() || tip->shows_at_end(tip_hitting(b))) {
				mark(LaserData2D::LOOK_TIP, clock - grow_started, pts.back(), (pts[pts.size() - 1] - pts[pts.size() - 2]).angle());
			}
			for (const DrawMark2D &m : frame.pierces) {
				mark(LaserData2D::LOOK_PIERCE, clock - m.since, m.position, m.angle);
			}
		}
		for (const DrawMark2D &m : frame.impacts) {
			// A head spent at a wall still plays its impact once.
			if (b.spent && !look_still_playing(LaserData2D::LOOK_WALL_IMPACT, clock - m.since)) {
				continue;
			}
			mark(LaserData2D::LOOK_WALL_IMPACT, clock - m.since, m.position, m.angle);
		}
	}
}

void LaserVolley2D::request_redraw() {
	if (y_sorted && factory != nullptr && factory_life != nullptr && *factory_life) {
		factory->touch_y_sort();
	} else {
		queue_redraw();
	}
}

void LaserVolley2D::set_y_sorted(bool value) {
	if (y_sorted == value) {
		return;
	}
	y_sorted = value;
	y_sort_hide_item2d(this, value);
	request_redraw();
}

// Each part of a beam in the row it lies in: one that runs down the screen
// passes behind what stands in front of it and before what stands behind.
void LaserVolley2D::draw_y_sorted(YSortStage2D &stage, const Transform2D &from_canvas) const {
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active || phase == PHASE_FINISHED || !is_visible_in_tree()) {
		return;
	}
	const double fraction = draw_fraction();
	const Transform2D to_root = from_canvas * get_global_transform();
	const Color tint = get_modulate() * get_self_modulate();
	const double offset = d->y_sort_offset;
	YSortLook2D look;
	look.kind = YSortKind2D::LASER;
	look.settings = TextureSettings2D::of(this);
	look.z_index = get_z_index();
	look.z_as_relative = is_z_relative();
	look.light_mask = get_light_mask();
	look.visibility_layer = get_visibility_layer();
	YSortLook2D body = look;
	body.material = get_material();
	const YSortCuts2D cuts = stage.cuts(to_root, offset);
	static LaserMesh2D mesh; // plain storage, like the other scratches here
	mesh.cuts = &cuts;
	std::vector<BeamDrawFrame2D> &frames = draw_frames_scratch();
	std::vector<LookMark2D> &marks = look_marks_scratch();
	if (phase == PHASE_CHARGING) {
		frames.clear();
		build_warning_mesh(fraction, mesh);
	} else {
		build_body_mesh(fraction, mesh, &frames);
		body.texture = Ref<Texture2D>(anim_body.texture_at(clock - grow_started));
	}
	stage.add_mesh(body, mesh, to_root, tint, offset);
	if (body_layer.look.is_valid() && !frames.empty()) {
		LaserBodyStrip2D &strip = body_strip_scratch();
		strip.mesh.cuts = &cuts;
		build_body_look(fraction, frames, strip);
		strip.mesh.cuts = nullptr;
		YSortLook2D painted = look;
		painted.material = body_layer.material;
		stage.add_mesh(painted, strip.mesh, to_root, tint, offset);
	}
	if (lightning_layer.look.is_valid() && !frames.empty()) {
		LightningArc2D &arc = arc_scratch();
		arc.set_cuts(&cuts);
		build_lightning(fraction, frames, arc);
		arc.set_cuts(nullptr);
		YSortLook2D arcs = look;
		arcs.material = lightning_layer.material;
		arcs.settings = lightning_texture_settings();
		arcs.kind = YSortKind2D::LASER_GLOW;
		stage.add_mesh(arcs, arc.glow, to_root, tint, offset);
		arcs.kind = YSortKind2D::LASER_ARC;
		arcs.texture = lightning_layer.texture;
		stage.add_mesh(arcs, arc.arcs, to_root, tint, offset);
	}
	collect_look_marks(fraction, frames, marks);
	for (const LookMark2D &m : marks) {
		const LookLayer2D &layer = look_layers[m.slot];
		YSortLook2D sprite = look;
		sprite.kind = (YSortKind2D)((int)YSortKind2D::LASER_SPRITE + m.slot);
		sprite.texture = Ref<Texture2D>(m.texture);
		sprite.material = layer.material;
		sprite.settings = look_texture_settings();
		sprite.set_effect_z(layer.z_index, layer.z_as_relative, look.z_index, look.z_as_relative);
		const Vector2 half = m.texture->get_size() * (real_t)0.5;
		mesh.clear();
		for (const Vector2 &uv : { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) }) {
			mesh.points.push_back(m.pose.xform((uv * (real_t)2.0 - Vector2(1, 1)) * half));
			mesh.uvs.push_back(uv);
			mesh.colors.push_back(m.color);
			mesh.grounds.push_back(m.at);
		}
		mesh.indices.add_all({ 0, 1, 2, 0, 2, 3 });
		stage.add_mesh(sprite, mesh, to_root, tint, offset);
	}
	mesh.clear();
	mesh.cuts = nullptr;
	frames.clear();
	marks.clear();
}

// (HDR 2D wants the colors of a MultiMesh converted, those of a polygon not.)
// A few flares are cheaper as corners of the halos: one drawing less.
bool LaserVolley2D::instances_flares(const std::vector<BeamDrawFrame2D> &frames) const {
	constexpr size_t MANY = 12;
	size_t flares = 0;
	for (const BeamDrawFrame2D &frame : frames) {
		flares += 2 + frame.pierces.size();
	}
	return flares >= MANY && lightning_layer.look->instances_flares() && !takes_linear_colors2d(this);
}

void LaserVolley2D::draw_flares(const LightningArc2D &arc) {
	if (arc.discs.empty()) {
		return;
	}
	LightningLayer2D &layer = lightning_layer;
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!layer.flares.is_valid()) {
		layer.flares = rs->multimesh_create();
	}
	const Ref<ArrayMesh> mesh = layer.look->disc_mesh_in_use();
	if (layer.flare_mesh != mesh) {
		layer.flare_mesh = mesh;
		rs->multimesh_set_mesh(layer.flares, mesh->get_rid());
	}
	const int64_t floats = (int64_t)arc.discs.size();
	if (layer.flare_floats.size() < floats) {
		int64_t room = (int64_t)LightningArc2D::DISC_FLOATS * 16;
		while (room < floats) {
			room *= 2;
		}
		layer.flare_floats.resize(room);
		rs->multimesh_allocate_data(layer.flares, (int32_t)(room / (int64_t)LightningArc2D::DISC_FLOATS), RenderingServer::MULTIMESH_TRANSFORM_2D, true);
	}
	float *to = layer.flare_floats.ptrw();
	std::copy_n(arc.discs.data(), floats, to);
	std::fill(to + floats, to + layer.flare_floats.size(), 0.0f);
	rs->multimesh_set_buffer(layer.flares, layer.flare_floats);
	rs->multimesh_set_visible_instances(layer.flares, (int32_t)(floats / (int64_t)LightningArc2D::DISC_FLOATS));
	rs->canvas_item_add_multimesh(layer.item, layer.flares);
}

void LaserVolley2D::_draw() {
	clear_look_layers();
	const LaserData2D *d = data.ptr();
	if (y_sorted || d == nullptr || !active || phase == PHASE_FINISHED) {
		return;
	}
	const double fraction = draw_fraction();
	LaserMesh2D &mesh = body_mesh_scratch();
	std::vector<BeamDrawFrame2D> &frames = draw_frames_scratch();
	std::vector<LookMark2D> &marks = look_marks_scratch();
	if (phase == PHASE_CHARGING) {
		frames.clear();
		build_warning_mesh(fraction, mesh);
		mesh.draw_on(get_canvas_item(), RID());
	} else {
		build_body_mesh(fraction, mesh, &frames);
		const Texture2D *body = anim_body.texture_at(clock - grow_started);
		mesh.draw_on(get_canvas_item(), body != nullptr ? body->get_rid() : RID());
	}
	if (body_layer.look.is_valid() && !frames.empty()) {
		LaserBodyStrip2D &strip = body_strip_scratch();
		build_body_look(fraction, frames, strip);
		strip.mesh.draw_on(body_layer.item, RID());
	}
	if (lightning_layer.look.is_valid() && !frames.empty()) {
		LightningArc2D &arc = arc_scratch();
		arc.instances_discs = instances_flares(frames);
		build_lightning(fraction, frames, arc);
		arc.instances_discs = false;
		arc.glow.draw_on(lightning_layer.item, RID());
		draw_flares(arc);
		arc.arcs.draw_on(lightning_layer.item, lightning_layer.texture.is_valid() ? lightning_layer.texture->get_rid() : RID());
	}
	collect_look_marks(fraction, frames, marks);
	if (!marks.empty()) {
		RenderingServer *rs = RenderingServer::get_singleton();
		for (const LookMark2D &m : marks) {
			// Centered on its point; Texture2D::draw_rect draws an AtlasTexture's
			// region (the bake already made atlas frames plain textures).
			const RID item = look_layers[m.slot].item;
			const Vector2 size = m.texture->get_size();
			rs->canvas_item_add_set_transform(item, m.pose);
			m.texture->draw_rect(item, Rect2(-size * (real_t)0.5, size), false, m.color);
		}
	}
	mesh.clear();
	frames.clear();
	marks.clear();
}

Array LaserVolley2D::debug_get_look_draws(double fraction) const {
	Array out;
	const double f = fraction < 0.0 ? draw_fraction() : fraction;
	LaserMesh2D mesh;
	std::vector<BeamDrawFrame2D> frames;
	if (phase != PHASE_CHARGING) {
		build_body_mesh(f, mesh, &frames);
	}
	std::vector<LookMark2D> marks;
	collect_look_marks(f, frames, marks);
	static const char *const slot_names[LaserData2D::LOOK_SLOT_COUNT] = { "charge", "muzzle", "tip", "pierce", "wall_impact" };
	for (const LookMark2D &m : marks) {
		Dictionary e;
		e["slot"] = slot_names[m.slot];
		e["transform"] = m.pose;
		e["texture"] = Variant(m.texture);
		e["color"] = m.color;
		out.push_back(e);
	}
	return out;
}

Array LaserVolley2D::debug_get_look_layers() const {
	Array out;
	for (const LookLayer2D &layer : look_layers) {
		const LaserSpriteLook2D *look = layer.look.ptr();
		Dictionary e;
		e["created"] = layer.item.is_valid();
		e["z_index"] = layer.z_index;
		e["z_as_relative"] = layer.z_as_relative;
		e["material"] = layer.material;
		e["visible"] = look != nullptr && look->visible;
		out.push_back(e);
	}
	return out;
}

Dictionary LaserVolley2D::debug_get_body_mesh(double fraction) const {
	LaserMesh2D mesh;
	build_body_mesh(fraction < 0.0 ? draw_fraction() : fraction, mesh, nullptr);
	return mesh.describe();
}

Dictionary LaserVolley2D::debug_get_body_look(double fraction) const {
	if (data.is_null() || body_layer.look.is_null()) {
		return Dictionary();
	}
	const double f = fraction < 0.0 ? draw_fraction() : fraction;
	LaserMesh2D plain;
	std::vector<BeamDrawFrame2D> frames;
	build_body_mesh(f, plain, &frames);
	LaserBodyStrip2D strip;
	build_body_look(f, frames, strip);
	Dictionary out = strip.mesh.describe();
	out["material"] = body_layer.material;
	return out;
}

Dictionary LaserVolley2D::debug_get_lightning(double fraction) const {
	Dictionary out;
	if (data.is_null() || lightning_layer.look.is_null()) {
		return out;
	}
	const double f = fraction < 0.0 ? draw_fraction() : fraction;
	LaserMesh2D mesh;
	std::vector<BeamDrawFrame2D> frames;
	build_body_mesh(f, mesh, &frames);
	LightningArc2D arc;
	build_lightning(f, frames, arc);
	out["glow"] = arc.glow.describe();
	out["arcs"] = arc.arcs.describe();
	out["texture"] = lightning_layer.texture;
	out["material"] = lightning_layer.material;
	return out;
}

Array LaserVolley2D::debug_get_draw_state(double fraction) const {
	Array out;
	const LaserData2D *d = data.ptr();
	if (d == nullptr || !active) {
		return out;
	}
	const double f = fraction < 0.0 ? draw_fraction() : fraction;
	const bool charging = phase == PHASE_CHARGING;
	BeamDrawFrame2D frame;
	for (const Beam &b : beams) {
		build_draw_frame(b, f, frame);
		Dictionary s;
		s["spent"] = b.spent;
		PackedVector2Array line;
		for (const Vector2 &p : frame.points) {
			line.push_back(p);
		}
		s["points"] = line;
		s["warning"] = charging && tuning.charge_sec(*d) > 0.0 && d->warning_width > 0.0;
		s["width"] = charging ? (real_t)0.0 : draw_width(f);
		s["body_width"] = charging ? (real_t)0.0 : draw_width(f) * (real_t)d->body_width_scale;
		s["color"] = d->modulate;
		s["charge"] = charging ? Variant(look_texture(LaserData2D::LOOK_CHARGE, clock)) : Variant();
		s["body"] = !charging ? Variant(anim_body.texture_at(clock - grow_started)) : Variant();
		s["muzzle"] = !charging ? Variant(look_texture(LaserData2D::LOOK_MUZZLE, clock - grow_started)) : Variant();
		const Ref<LaserSpriteLook2D> &tip = d->looks[LaserData2D::LOOK_TIP];
		const bool tip_shown = tip.is_null() || tip->shows_at_end(tip_hitting(b));
		s["tip"] = !charging && tip_shown ? Variant(look_texture(LaserData2D::LOOK_TIP, clock - grow_started)) : Variant();
		s["tip_hitting"] = tip_hitting(b);
		Array pierces;
		for (const DrawMark2D &m : frame.pierces) {
			Array entry;
			entry.push_back(m.position);
			entry.push_back(Variant(look_texture(LaserData2D::LOOK_PIERCE, clock - m.since)));
			entry.push_back(m.angle);
			pierces.push_back(entry);
		}
		s["pierces"] = pierces;
		Array impacts;
		for (const DrawMark2D &m : frame.impacts) {
			Array entry;
			entry.push_back(m.position);
			entry.push_back(Variant(look_texture(LaserData2D::LOOK_WALL_IMPACT, clock - m.since)));
			entry.push_back(m.angle);
			// Drawn: a spent head plays its impact once.
			entry.push_back(!b.spent || look_still_playing(LaserData2D::LOOK_WALL_IMPACT, clock - m.since));
			impacts.push_back(entry);
		}
		s["impacts"] = impacts;
		out.push_back(s);
	}
	return out;
}

} // namespace BlastBullets2D
