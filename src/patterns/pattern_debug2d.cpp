// Outline debug inspectors: mathematical conformance checks (dot positions, gaps,
// corner ownership, facing) used by the pattern test suites.

#include "patterns/pattern_inputs2d.hpp"
#include "patterns/patterns_internal.hpp"

#include <cstdint>
#include <memory>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

// ---- Outline debug inspectors (mathematical conformance framework) ----

namespace {
// Exact corner and nearest-edge lookups over a closed corner loop: the same
// answers as the linear scans they replace (the first corner within
// `corner_eps`, the lowest edge index at the minimal distance), in about
// O(1) per dot instead of O(corners). A Star of 20000 points at 20000 dots
// took 2-26 s with the scans (debug_describe_outline / debug_outline_quotas).
struct OutlineLookup2D {
	const PackedVector2Array &corners;
	int cn = 0;
	Vector2 origin;
	real_t cell_w = 1.0;
	real_t cell_h = 1.0;
	int grid = 1;
	real_t slack = 0.0; // float rounding margin of the ring stop test
	std::vector<std::vector<int>> cells; // edge e touches cells[y * grid + x]

	OutlineLookup2D(const PackedVector2Array &p_corners, real_t corner_eps) :
			corners(p_corners), cn(p_corners.size()) {
		Vector2 lo = corners[0];
		Vector2 hi = corners[0];
		real_t largest = 0.0;
		for (int c = 1; c < cn; ++c) {
			lo = lo.min(corners[c]);
			hi = hi.max(corners[c]);
		}
		largest = MAX(MAX(Math::abs(lo.x), Math::abs(lo.y)), MAX(Math::abs(hi.x), Math::abs(hi.y)));
		const real_t pad = corner_eps * (real_t)4.0 + largest * (real_t)1e-5;
		lo -= Vector2(pad, pad);
		hi += Vector2(pad, pad);
		grid = (int)Math::clamp(Math::ceil(Math::sqrt((double)cn)), 1.0, 512.0);
		origin = lo;
		cell_w = MAX((hi.x - lo.x) / (real_t)grid, (real_t)1e-6);
		cell_h = MAX((hi.y - lo.y) / (real_t)grid, (real_t)1e-6);
		slack = (real_t)1e-3 * MIN(cell_w, cell_h) + largest * (real_t)1e-5 + corner_eps;
		cells.resize((size_t)grid * (size_t)grid);
		for (int e = 0; e < cn; ++e) {
			const Vector2 a = corners[e];
			const Vector2 b = corners[(e + 1) % cn];
			const int x0 = cell_x(MIN(a.x, b.x) - pad);
			const int x1 = cell_x(MAX(a.x, b.x) + pad);
			const int y0 = cell_y(MIN(a.y, b.y) - pad);
			const int y1 = cell_y(MAX(a.y, b.y) + pad);
			for (int y = y0; y <= y1; ++y) {
				for (int x = x0; x <= x1; ++x) {
					cells[(size_t)y * (size_t)grid + (size_t)x].push_back(e);
				}
			}
		}
	}
	int cell_x(real_t x) const { return (int)Math::clamp(Math::floor((double)((x - origin.x) / cell_w)), 0.0, (double)(grid - 1)); }
	int cell_y(real_t y) const { return (int)Math::clamp(Math::floor((double)((y - origin.y) / cell_h)), 0.0, (double)(grid - 1)); }

	// The first corner (lowest index) within eps of p, or -1. A corner c lies
	// on edges c - 1 and c, whose padded boxes hold every point near it.
	int corner_at(const Vector2 &p, real_t eps) const {
		int found = -1;
		for (const int e : cells[(size_t)cell_y(p.y) * (size_t)grid + (size_t)cell_x(p.x)]) {
			for (const int c : { e, (e + 1) % cn }) {
				if ((found < 0 || c < found) && p.distance_to(corners[c]) <= eps) {
					found = c;
				}
			}
		}
		return found;
	}

	// The lowest edge index at the minimal outline_point_seg_dist (0 when
	// nothing is finite, like the scan).
	int nearest_edge(const Vector2 &p) const {
		double best = 1e30;
		int best_e = 0;
		const int px = cell_x(p.x);
		const int py = cell_y(p.y);
		// Distances are measured from p; a cell r rings away is at least
		// (r - 1) cells from p's clamped cell (a projection never grows them).
		for (int r = 0; r <= grid; ++r) {
			if (r > 1 && (double)((real_t)(r - 1) * MIN(cell_w, cell_h) - slack) > best) {
				break;
			}
			for (int y = py - r; y <= py + r; ++y) {
				if (y < 0 || y >= grid) {
					continue;
				}
				const bool edge_row = (y == py - r || y == py + r);
				for (int x = px - r; x <= px + r; x += (edge_row || r == 0) ? 1 : 2 * r) {
					if (x < 0 || x >= grid) {
						continue;
					}
					for (const int e : cells[(size_t)y * (size_t)grid + (size_t)x]) {
						const double dd = outline_point_seg_dist(p, corners[e], corners[(e + 1) % cn]);
						if (dd < best || (dd == best && e < best_e)) {
							best = dd;
							best_e = e;
						}
					}
				}
			}
		}
		return best_e;
	}
};
} // namespace

static real_t debug_param_real(const Dictionary &p, const StringName &k, real_t fallback) {
	if (!p.has(k)) {
		return fallback;
	}
	const Variant v = p[k];
	if (v.get_type() == Variant::FLOAT || v.get_type() == Variant::INT) {
		const double d = (double)v;
		return Math::is_finite(d) ? (real_t)d : fallback;
	}
	return fallback;
}

static int debug_param_int(const Dictionary &p, const StringName &k, int fallback) {
	if (!p.has(k)) {
		return fallback;
	}
	const Variant v = p[k];
	if (v.get_type() == Variant::FLOAT) {
		// A FLOAT is script input: (int) of 1e30/INF/NaN is undefined behavior
		// (x86 yields INT_MIN, which reached the generators as a bogus knob).
		// Only a finite value inside the int range converts; anything else
		// reads as a missing key, like debug_param_real.
		const double d = (double)v;
		if (!Math::is_finite(d) || d < (double)INT32_MIN || d > (double)INT32_MAX) {
			return fallback;
		}
		return (int)d;
	}
	if (v.get_type() == Variant::INT) {
		const int64_t i = (int64_t)v;
		if (i < (int64_t)INT32_MIN || i > (int64_t)INT32_MAX) {
			return fallback;
		}
		return (int)i;
	}
	if (v.get_type() == Variant::BOOL) {
		return (bool)v ? 1 : 0;
	}
	return fallback;
}

static bool debug_param_bool(const Dictionary &p, const StringName &k, bool fallback) {
	if (!p.has(k)) {
		return fallback;
	}
	const Variant v = p[k];
	if (v.get_type() == Variant::BOOL) {
		return (bool)v;
	}
	if (v.get_type() == Variant::FLOAT || v.get_type() == Variant::INT) {
		const double d = (double)v;
		if (!Math::is_finite(d)) {
			return fallback; // a NaN/INF cast is UB: read it as missing
		}
		return d != 0.0;
	}
	return fallback;
}

static Vector2 debug_param_v2(const Dictionary &p, const StringName &k, const Vector2 &fallback) {
	if (!p.has(k)) {
		return fallback;
	}
	const Variant v = p[k];
	if (v.get_type() == Variant::VECTOR2) {
		const Vector2 w = v;
		return w.is_finite() ? w : fallback;
	}
	return fallback;
}

static real_t debug_wrap_angle(real_t a) {
	return (real_t)wrap_angle_pi2d((double)a);
}

Dictionary BulletPatterns2D::debug_describe_outline(int shape, int count, const Dictionary &params) {
	Dictionary out;
	out["ok"] = false;
	out["error"] = String("unknown shape");
	out["points"] = PackedVector2Array();
	out["facings"] = PackedFloat32Array();
	out["edge_ids"] = PackedInt32Array();
	out["corner_flags"] = PackedInt32Array();
	out["corner_index"] = PackedInt32Array();
	out["gaps"] = PackedFloat32Array();
	out["settings"] = Dictionary();
	if (count <= 0) {
		out["error"] = String("count must be > 0");
		return out;
	}
	// Common knobs (helper-matching defaults).
	const bool face_outward = debug_param_bool(params, "face_outward", true);
	const real_t facing_offset_deg = debug_param_real(params, "facing_offset_degrees", 0.0);
	const int outline_facing = debug_param_int(params, "outline_facing", 0);
	const bool outline_reverse = debug_param_bool(params, "outline_reverse", false);
	const int outline_slot_offset = debug_param_int(params, "outline_slot_offset", 0);
	const int distribution = debug_param_int(params, "outline_distribution", 1);
	const int corner_priority = debug_param_int(params, "outline_corner_priority", 0);
	const int corner_mode = debug_param_int(params, "outline_corner_mode", 0);
	const int corner_facing = debug_param_int(params, "outline_corner_facing", 0);
	const double edge_margin = (double)debug_param_real(params, "outline_edge_margin", 0.0);
	const Transform2D identity;
	TypedArray<Transform2D> volley;
	PackedVector2Array corners; // marker-local corners for polygonal shapes
	bool has_corners = false;
	switch (shape) {
		case DEBUG_SHAPE_CIRCLE: {
			const real_t radius = debug_param_real(params, "radius", 150.0);
			volley = helper_generate_transforms_circle(count, identity, radius, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0);
			break;
		}
		case DEBUG_SHAPE_RING: {
			const real_t radius = debug_param_real(params, "radius", 150.0);
			const real_t start_angle = debug_param_real(params, "start_angle", 0.0);
			const real_t arc = debug_param_real(params, "arc", Math::TAU);
			const real_t y_scale = debug_param_real(params, "y_scale", 1.0);
			volley = helper_generate_transforms_ring(count, identity, radius, start_angle, arc, true, false, face_outward, y_scale, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, (uint64_t)debug_param_int(params, "seed", 0));
			break;
		}
		case DEBUG_SHAPE_ELLIPSE: {
			const real_t rx = debug_param_real(params, "radius_x", 150.0);
			const real_t ry = debug_param_real(params, "radius_y", 100.0);
			volley = helper_generate_transforms_ellipse(count, identity, rx, ry, debug_param_real(params, "rotation", 0.0), debug_param_real(params, "start_angle", 0.0), debug_param_real(params, "arc", Math::TAU), (EllipseMode)debug_param_int(params, "mode", 0), debug_param_int(params, "gap_count", 0), debug_param_real(params, "gap_width", 0.0), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0);
			break;
		}
		case DEBUG_SHAPE_RECTANGLE: {
			const Vector2 size = debug_param_v2(params, "size", Vector2(300, 200));
			volley = helper_generate_transforms_rectangle(count, identity, size, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			const Vector2 hw(size.x * 0.5, size.y * 0.5);
			corners.push_back(Vector2(-hw.x, -hw.y));
			corners.push_back(Vector2(hw.x, -hw.y));
			corners.push_back(Vector2(hw.x, hw.y));
			corners.push_back(Vector2(-hw.x, hw.y));
			has_corners = true;
			break;
		}
		case DEBUG_SHAPE_SQUARE: {
			const real_t s = debug_param_real(params, "size", 150.0);
			volley = helper_generate_transforms_rectangle(count, identity, Vector2(s, s), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			const Vector2 hw(s * 0.5, s * 0.5);
			corners.push_back(Vector2(-hw.x, -hw.y));
			corners.push_back(Vector2(hw.x, -hw.y));
			corners.push_back(Vector2(hw.x, hw.y));
			corners.push_back(Vector2(-hw.x, hw.y));
			has_corners = true;
			break;
		}
		case DEBUG_SHAPE_POLYGON: {
			const int vertices = debug_param_int(params, "vertices", 6);
			const real_t radius = debug_param_real(params, "radius", 150.0);
			const real_t rotation = debug_param_real(params, "rotation", 0.0);
			volley = helper_generate_transforms_polygon(count, identity, vertices, radius, rotation, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			// Corners only for a count the generator accepts (it refused the rest).
			if (vertices >= 3 && vertices <= pattern_max_bullets()) {
				for (int k = 0; k < vertices; ++k) {
					const real_t a = rotation + Math::TAU * (real_t)k / (real_t)vertices;
					corners.push_back(Vector2(Math::cos(a), Math::sin(a)) * radius);
				}
				has_corners = true;
			}
			break;
		}
		case DEBUG_SHAPE_TRIANGLE: {
			const int ttype = debug_param_int(params, "triangle_type", 0);
			const real_t sa = debug_param_real(params, "size_a", 150.0);
			const real_t sb = debug_param_real(params, "size_b", 150.0);
			const real_t rotation = debug_param_real(params, "rotation", 0.0);
			volley = helper_generate_transforms_triangle(count, identity, (TriangleType)ttype, sa, sb, rotation, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			corners = build_triangle_corners(ttype, sa, sb, rotation);
			has_corners = corners.size() == 3;
			break;
		}
		case DEBUG_SHAPE_TRAPEZOID: {
			const real_t top = debug_param_real(params, "base_top", 200.0);
			const real_t bottom = debug_param_real(params, "base_bottom", 300.0);
			const real_t height = debug_param_real(params, "height", 200.0);
			const real_t rotation = debug_param_real(params, "rotation", 0.0);
			volley = helper_generate_transforms_trapezoid(count, identity, top, bottom, height, rotation, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			corners = build_trapezoid_corners(top, bottom, height, rotation);
			has_corners = corners.size() == 4;
			break;
		}
		case DEBUG_SHAPE_DIAMOND: {
			const real_t dx = debug_param_real(params, "diagonal_x", 200.0);
			const real_t dy = debug_param_real(params, "diagonal_y", 300.0);
			const real_t rotation = debug_param_real(params, "rotation", 0.0);
			volley = helper_generate_transforms_diamond(count, identity, dx, dy, rotation, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			corners = build_diamond_corners(dx, dy, rotation);
			has_corners = corners.size() == 4;
			break;
		}
		case DEBUG_SHAPE_STAR: {
			const int points = debug_param_int(params, "points", 5);
			const real_t outer = debug_param_real(params, "outer_radius", 150.0);
			const real_t inner = debug_param_real(params, "inner_radius", 65.0);
			const real_t rotation = debug_param_real(params, "rotation", 0.0);
			volley = helper_generate_transforms_star(count, identity, points, outer, inner, rotation, face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, distribution, 1, corner_priority, corner_mode, (double)edge_margin, corner_facing);
			// Corners only for a count the generator accepts: 2e9 points once
			// wrapped points * 2 and filled gigabytes of corners.
			if (points >= 2 && points <= pattern_max_bullets()) {
				const int cn = points * 2;
				for (int c = 0; c < cn; ++c) {
					const real_t a = rotation + Math::TAU * (real_t)c / (real_t)cn;
					corners.push_back(Vector2(Math::cos(a), Math::sin(a)) * ((c % 2 == 0) ? outer : inner));
				}
				has_corners = true;
			}
			break;
		}
		case DEBUG_SHAPE_HEART: {
			volley = helper_generate_transforms_heart(count, identity, debug_param_real(params, "size", 150.0), debug_param_real(params, "rotation", 0.0), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0);
			break;
		}
		case DEBUG_SHAPE_FLOWER: {
			volley = helper_generate_transforms_flower(count, identity, debug_param_int(params, "petals", 6), debug_param_real(params, "radius", 150.0), debug_param_real(params, "petal_spread", 0.5), debug_param_real(params, "petal_sharpness", 1.0), debug_param_real(params, "rotation", 0.0), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0, debug_param_int(params, "flower_type", 0), (double)debug_param_real(params, "inner_radius_scale", 0.0), (double)debug_param_real(params, "spiro_roller", 45.0), (double)debug_param_real(params, "spiro_pen", 80.0), (double)debug_param_real(params, "super_lobes", 6.0), (double)debug_param_real(params, "super_fullness", 1.0));
			break;
		}
		case DEBUG_SHAPE_ROSE: {
			volley = helper_generate_transforms_rose(count, identity, debug_param_int(params, "petals", 6), debug_param_real(params, "radius", 150.0), debug_param_real(params, "lobe_sharpness", 1.0), debug_param_real(params, "rotation", 0.0), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0);
			break;
		}
		case DEBUG_SHAPE_LISSAJOUS: {
			volley = helper_generate_transforms_lissajous(count, identity, debug_param_real(params, "size_x", 200.0), debug_param_real(params, "size_y", 120.0), debug_param_real(params, "freq_x", 3.0), debug_param_real(params, "freq_y", 2.0), debug_param_real(params, "phase", 0.0), face_outward, facing_offset_deg, 0, outline_facing, outline_reverse, outline_slot_offset, 32.0, false, 0.0, 1, 0.2, 0, 0, 0, 0, PackedFloat32Array(), 0, 0);
			break;
		}
		default: {
			return out;
		}
	}
	const int m = volley.size();
	if (m <= 0) {
		out["error"] = String("generator emitted no slots");
		return out;
	}
	// Edge outward normals for ownership matching (polygonal shapes), plus
	// the averaged corner normals reused by the facing-policy expectations.
	PackedVector2Array edge_normals;
	PackedVector2Array averaged_normals;
	if (has_corners) {
		PackedVector2Array averaged;
		if (!compute_edge_normals_quiet(corners, true, false, averaged) || averaged.size() != corners.size()) {
			has_corners = false;
		} else {
			averaged_normals = averaged;
			const int cn = corners.size();
			for (int e = 0; e < cn; ++e) {
				Vector2 en = oriented_edge_normal(corners[e], corners[(e + 1) % cn], averaged[e]);
				if (en.length_squared() <= 1e-12) {
					en = averaged[e];
				}
				edge_normals.push_back(en.length_squared() > 1e-12 ? en.normalized() : Vector2(0, -1));
			}
		}
	}
	auto averaged_corner = [&](int c) -> Vector2 {
		if (c < 0 || c >= averaged_normals.size()) {
			return Vector2(0, -1);
		}
		const Vector2 a = averaged_normals[c];
		return a.length_squared() > 1e-12 ? a.normalized() : Vector2(0, -1);
	};
	const real_t selector = outline_facing == 1 ? Math::PI * 0.5 : (outline_facing == 2 ? -Math::PI * 0.5 : 0.0);
	const real_t facing_offset = Math::deg_to_rad(facing_offset_deg);
	const real_t flip = face_outward ? 0.0f : Math::PI;
	PackedVector2Array pts;
	PackedFloat32Array facings;
	PackedInt32Array edge_ids;
	PackedInt32Array corner_flags;
	PackedInt32Array corner_index;
	PackedFloat32Array facing_dev;
	PackedFloat32Array gaps;
	double worst_dev = 0.0;
	int worst_at = -1;
	// Ellipse/ring-with-yscale facings follow the analytic gradient, not the
	// radial direction (they coincide only on circles/axes).
	const bool gradient_ref = (shape == DEBUG_SHAPE_ELLIPSE);
	const real_t grad_rx = debug_param_real(params, "radius_x", 150.0);
	const real_t grad_ry = debug_param_real(params, "radius_y", 100.0);
	const real_t grad_rot = debug_param_real(params, "rotation", 0.0);
	const real_t grad_cos = Math::cos(grad_rot);
	const real_t grad_sin = Math::sin(grad_rot);
	// Owning edge of corner c under the priority rule (position ownership,
	// independent of facing policy): the edge the corner dot counts toward.
	auto corner_owner_edge = [&](int c) -> int {
		const int cn = corners.size();
		const bool in_h = edge_is_horizontal(corners[(c - 1 + cn) % cn], corners[c]);
		const bool out_h = edge_is_horizontal(corners[c], corners[(c + 1) % cn]);
		if (corner_priority == BlastBullets2D::BulletPatterns2D::OUTLINE_CORNER_PRIORITY_HORIZONTAL) {
			return (in_h && !out_h) ? (c - 1 + cn) % cn : c;
		}
		if (corner_priority == BlastBullets2D::BulletPatterns2D::OUTLINE_CORNER_PRIORITY_VERTICAL) {
			return (!in_h && out_h) ? (c - 1 + cn) % cn : c;
		}
		return c;
	};
	std::unique_ptr<OutlineLookup2D> lookup;
	if (has_corners) {
		lookup.reset(new OutlineLookup2D(corners, (real_t)1e-4));
	}
	for (int i = 0; i < m; ++i) {
		const Transform2D t = volley[i];
		const Vector2 p = t.get_origin();
		const real_t f = t.get_rotation();
		pts.push_back(p);
		facings.push_back(f);
		const real_t base = f - flip - selector - facing_offset;
		if (has_corners) {
			const int cn = corners.size();
			const int ci = lookup->corner_at(p, (real_t)1e-4);
			corner_index.push_back(ci);
			corner_flags.push_back(ci >= 0 ? 1 : 0);
			double best_d = 1e30;
			int best_e = 0;
			if (ci >= 0) {
				// Corner dot: ownership from the priority rule, facing
				// expectation from the facing policy (side = owner edge,
				// miter = bisector, smooth = averaged corner normal).
				best_e = corner_owner_edge(ci);
				Vector2 expect = edge_normals[best_e];
				if (corner_facing == BlastBullets2D::BulletPatterns2D::OUTLINE_CORNER_FACING_MITER) {
					expect = miter_normal(corners, ci, averaged_corner(ci));
				} else if (corner_facing == BlastBullets2D::BulletPatterns2D::OUTLINE_CORNER_FACING_SMOOTH) {
					expect = averaged_corner(ci);
				}
				best_d = (expect.length_squared() > 1e-12) ? Math::abs((double)debug_wrap_angle(base - expect.angle())) : 0.0;
			} else {
				// Interior dot: nearest segment by distance; facing
				// expectation is that edge's normal (smooth lerps averaged).
				best_e = lookup->nearest_edge(p);
				Vector2 expect = edge_normals[best_e];
				if (corner_facing == BlastBullets2D::BulletPatterns2D::OUTLINE_CORNER_FACING_SMOOTH) {
					const double seg_len = (double)corners[best_e].distance_to(corners[(best_e + 1) % cn]);
					double tt = 0.0;
					if (seg_len > 1e-9) {
						tt = Math::clamp((double)(p - corners[best_e]).dot(corners[(best_e + 1) % cn] - corners[best_e]) / (seg_len * seg_len), 0.0, 1.0);
					}
					Vector2 sn = averaged_corner(best_e).lerp(averaged_corner((best_e + 1) % cn), (real_t)tt);
					if (sn.length_squared() > 1e-12) {
						expect = sn.normalized();
					}
				}
				best_d = (expect.length_squared() > 1e-12) ? Math::abs((double)debug_wrap_angle(base - expect.angle())) : 0.0;
			}
			edge_ids.push_back(best_e);
			facing_dev.push_back((real_t)best_d);
			if (best_d > worst_dev) {
				worst_dev = best_d;
				worst_at = i;
			}
		} else {
			edge_ids.push_back(-1);
			corner_index.push_back(-1);
			corner_flags.push_back(0);
			double dev = 0.0;
			if (gradient_ref) {
				// Expected facing = ellipse gradient at the dot's own
				// position (exact for on-ellipse points, independent of the
				// generator's sampling).
				const double ux = (double)p.x * (double)grad_cos + (double)p.y * (double)grad_sin;
				const double uy = -(double)p.x * (double)grad_sin + (double)p.y * (double)grad_cos;
				const double rx2 = Math::max((double)grad_rx * (double)grad_rx, 0.0001);
				const double ry2 = Math::max((double)grad_ry * (double)grad_ry, 0.0001);
				Vector2 g = Vector2((real_t)(ux / rx2), (real_t)(uy / ry2));
				if (g.length_squared() > 1e-12) {
					g = g.normalized().rotated(grad_rot);
					dev = Math::abs((double)debug_wrap_angle(base - g.angle()));
				}
			} else {
				const Vector2 radial = p;
				if (radial.length_squared() > 1e-12) {
					dev = Math::abs((double)debug_wrap_angle(base - radial.angle()));
				}
			}
			facing_dev.push_back((real_t)dev);
			if (dev > worst_dev) {
				worst_dev = dev;
				worst_at = i;
			}
		}
	}
	for (int i = 0; i < m; ++i) {
		gaps.push_back(pts[i].distance_to(pts[(i + 1) % m]));
	}
	Dictionary settings;
	settings["shape"] = shape;
	settings["count"] = count;
	settings["emitted"] = m;
	settings["face_outward"] = face_outward;
	settings["facing_offset_degrees"] = (double)facing_offset_deg;
	settings["outline_facing"] = outline_facing;
	settings["outline_reverse"] = outline_reverse;
	settings["outline_slot_offset"] = outline_slot_offset;
	settings["outline_distribution"] = distribution;
	settings["outline_corner_priority"] = corner_priority;
	settings["outline_corner_mode"] = corner_mode;
	settings["outline_edge_margin"] = edge_margin;
	settings["outline_corner_facing"] = corner_facing;
	PackedInt32Array edge_histogram;
	if (has_corners) {
		edge_histogram.resize(corners.size());
		for (int i = 0; i < edge_ids.size(); ++i) {
			const int e = edge_ids[i];
			if (e >= 0 && e < edge_histogram.size()) {
				edge_histogram[e] = edge_histogram[e] + 1;
			}
		}
	}
	out["ok"] = true;
	out["error"] = String("");
	out["points"] = pts;
	out["facings"] = facings;
	out["edge_ids"] = edge_ids;
	out["corner_flags"] = corner_flags;
	out["corner_index"] = corner_index;
	out["facing_deviations"] = facing_dev;
	out["worst_facing_deviation"] = worst_dev;
	out["worst_facing_index"] = worst_at;
	out["gaps"] = gaps;
	out["edge_histogram"] = edge_histogram;
	out["corners"] = corners;
	out["settings"] = settings;
	return out;
}

Dictionary BulletPatterns2D::debug_outline_quotas(int shape, int count, const Dictionary &params) {
	// Per-edge dot quotas plus an optimality verdict against the
	// length-proportional largest-remainder optimum: every edge must sit
	// within < 1 slot of its exact share (both LEGACY and SYMMETRIC satisfy
	// this; they differ only in tie-breaks). SYMMETRIC additionally keeps
	// opposite pairs within 1 on even corner counts. Verdict fields:
	// optimal (length-aware), symmetric_pairs (opposite equality, even n).
	Dictionary out;
	out["ok"] = false;
	const Dictionary rep = debug_describe_outline(shape, count, params);
	if (!(bool)rep.get("ok", false)) {
		out["error"] = String("describe failed: ") + String(rep.get("error", ""));
		return out;
	}
	const PackedInt32Array hist = rep["edge_histogram"];
	const int cn = hist.size();
	if (cn < 3) {
		out["error"] = String("shape has no corner-anchored edges");
		return out;
	}
	// Corners ride along from describe (single source of truth, no rebuild).
	const PackedVector2Array corners = rep["corners"];
	if (corners.size() != cn) {
		out["error"] = String("corner data mismatch");
		return out;
	}
	// Interiors carry the length signal: dots strictly inside each segment
	// (corner dots excluded geometrically, so ownership assignment can never
	// pollute the metric). Compared against exact proportional shares.
	PackedInt32Array interiors;
	interiors.resize(cn);
	for (int e = 0; e < cn; ++e) {
		interiors[e] = 0;
	}
	// describe already found each interior dot's nearest edge (the same
	// search): count those instead of searching every edge again.
	const PackedInt32Array rcidx = rep["corner_index"];
	const PackedInt32Array redges = rep["edge_ids"];
	for (int i = 0; i < rcidx.size() && i < redges.size(); ++i) {
		const int e = redges[i];
		if (rcidx[i] >= 0 || e < 0 || e >= cn) {
			continue;
		}
		interiors[e] = interiors[e] + 1;
	}
	double total = 0.0;
	for (int e = 0; e < cn; ++e) {
		total += (double)corners[e].distance_to(corners[(e + 1) % cn]);
	}
	const int corner_mode = debug_param_int(params, "outline_corner_mode", 0);
	bool optimal = true;
	PackedFloat64Array exact_shares;
	exact_shares.resize(cn);
	if (corner_mode == OUTLINE_CORNER_MODE_PIN_CORNERS && count > cn && total > 0.0) {
		const int rest = count - cn;
		for (int e = 0; e < cn; ++e) {
			const double exact = (double)rest * (double)corners[e].distance_to(corners[(e + 1) % cn]) / total;
			exact_shares[e] = exact;
			if (Math::abs((double)interiors[e] - exact) >= 1.0) {
				optimal = false;
			}
		}
	} else {
		for (int e = 0; e < cn; ++e) {
			exact_shares[e] = 0.0;
		}
		// Even-arc spreads ignore apportionment (no optimum applies);
		// small pin-mode counts trivially satisfy it.
		optimal = (corner_mode != OUTLINE_CORNER_MODE_EVEN_ARC);
	}
	// Opposite-pair equality (even corner counts only): the SYMMETRIC
	// promise, measured on interiors so shared corners can't skew it.
	// Reports worst pair spread instead of a pass/fail so tests can assert
	// the mathematically achievable bound (0 for even leftovers, 1 for a
	// single odd leftover). Unequal opposites (trapezoid top/bottom) can
	// never be pair-equal; their verdict is `optimal` above.
	double worst_pair_spread = 0.0;
	if (cn % 2 == 0) {
		for (int e = 0; e < cn / 2; ++e) {
			const double d = Math::abs((double)interiors[e] - (double)interiors[e + cn / 2]);
			worst_pair_spread = MAX(worst_pair_spread, d);
		}
	}
	out["ok"] = true;
	out["error"] = String("");
	out["edge_counts"] = hist;
	out["interiors"] = interiors;
	out["exact_shares"] = exact_shares;
	out["optimal"] = optimal;
	out["worst_pair_spread"] = worst_pair_spread;
	out["settings"] = rep["settings"];
	return out;
}

Dictionary BulletPatterns2D::debug_volley_gaps(const TypedArray<Transform2D> &volley) {
	Dictionary out;
	const int m = volley.size();
	PackedFloat32Array gaps;
	double mn = 1e30;
	double mx = 0.0;
	double sum = 0.0;
	for (int i = 0; i < m; ++i) {
		const Transform2D a = volley[i];
		const Transform2D b = volley[(i + 1) % MAX(m, 1)];
		const double g = (m > 0 && a.is_finite() && b.is_finite()) ? (double)a.get_origin().distance_to(b.get_origin()) : 0.0;
		gaps.push_back((real_t)g);
		mn = MIN(mn, g);
		mx = MAX(mx, g);
		sum += g;
	}
	out["count"] = m;
	out["gaps"] = gaps;
	out["min_gap"] = m > 0 ? mn : 0.0;
	out["max_gap"] = m > 0 ? mx : 0.0;
	out["mean_gap"] = m > 0 ? sum / (double)m : 0.0;
	out["gap_ratio"] = (m > 0 && mn > 1e-9) ? mx / mn : 0.0;
	return out;
}

Dictionary BulletPatterns2D::debug_verify_volley(const TypedArray<Transform2D> &volley, int shape, const Transform2D &marker, int count, const Dictionary &params, double tolerance_px, double tolerance_rad) {
	Dictionary out;
	out["ok"] = false;
	out["checked"] = 0;
	out["worst_pos_px"] = -1.0;
	out["worst_face_rad"] = -1.0;
	out["bad_index"] = -1;
	const Dictionary ref = debug_describe_outline(shape, count, params);
	if (!(bool)ref.get("ok", false)) {
		out["error"] = String("describe failed: ") + String(ref.get("error", ""));
		return out;
	}
	const PackedVector2Array exp_pts = ref["points"];
	const PackedFloat32Array exp_fac = ref["facings"];
	if (exp_pts.size() != volley.size() || exp_fac.size() != volley.size()) {
		out["error"] = String("size mismatch");
		return out;
	}
	if (!marker.is_finite()) {
		out["error"] = String("marker not finite");
		return out;
	}
	const real_t marker_rot = marker.get_rotation();
	double worst_p = 0.0;
	double worst_f = 0.0;
	int bad = -1;
	for (int i = 0; i < volley.size(); ++i) {
		const Transform2D t = volley[i];
		const Vector2 expect_p = marker.xform(exp_pts[i]);
		const double dp = (double)t.get_origin().distance_to(expect_p);
		const double df = Math::abs((double)debug_wrap_angle(t.get_rotation() - (exp_fac[i] + marker_rot)));
		if (dp > worst_p) {
			worst_p = dp;
		}
		if (df > worst_f) {
			worst_f = df;
		}
		if ((dp > tolerance_px || df > tolerance_rad) && bad < 0) {
			bad = i;
		}
	}
	out["checked"] = volley.size();
	out["worst_pos_px"] = worst_p;
	out["worst_face_rad"] = worst_f;
	out["bad_index"] = bad;
	out["ok"] = bad < 0;
	return out;
}

} // namespace BlastBullets2D
