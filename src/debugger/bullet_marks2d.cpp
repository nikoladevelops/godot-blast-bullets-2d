#include "debugger/bullet_marks2d.hpp"

#include "core/mesh_buffer2d.hpp"
#include "debugger/debug_pen2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

using namespace godot;

namespace BlastBullets2D {

namespace {

// One draw command holds this many marks at most: small enough for every
// renderer's index buffers.
constexpr size_t MARKS_PER_DRAWING = 1024;

const Color &color_of(BulletMarkKind2D kind, const DebuggerSettings2D &look) {
	return kind == BulletMarkKind2D::HIT ? look.debugger_hit_color : (kind == BulletMarkKind2D::BOUNCE ? look.debugger_bounce_color : look.debugger_gone_color);
}

// Fades with what is left, whatever the time is set to in between.
real_t strength_of(const BulletMark2D &mark, const DebuggerSettings2D &look) {
	return look.debugger_mark_sec > 0.0 ? (real_t)Math::clamp(mark.left_sec / look.debugger_mark_sec, 0.0, 1.0) : (real_t)0.0;
}

} // namespace

void BulletMarks2D::add(const Hitbox2D &box, BulletMarkKind2D kind, const String &text, double sec) {
	if (sec > 0.0 && box.pose.is_finite() && box.size.is_finite() && Math::is_finite(box.reach())) {
		marks.push_back(BulletMark2D{ box, kind, text, sec });
	}
}

void BulletMarks2D::age(double sec) {
	if (sec <= 0.0) {
		return;
	}
	for (BulletMark2D &mark : marks) {
		mark.left_sec -= sec;
	}
	marks.erase(std::remove_if(marks.begin(), marks.end(), [](const BulletMark2D &mark) { return !(mark.left_sec > 0.0); }), marks.end());
}

void BulletMarks2D::draw(const RID &item, const DebuggerSettings2D &look, const DebugPen2D *labels) {
	words = Array();
	RenderingServer *rs = RenderingServer::get_singleton();
	Hitbox2D known; // the shape `outline` belongs to: marks of one volley share it
	std::vector<Vector2> outline;
	for (size_t first = 0; first < marks.size(); first += MARKS_PER_DRAWING) {
		MeshBuffer2D<Vector2> corners;
		MeshBuffer2D<Color> colors;
		MeshBuffer2D<int32_t> triangles;
		MeshBuffer2D<Vector2> lines;
		MeshBuffer2D<Color> line_colors;
		const size_t end = std::min(marks.size(), first + MARKS_PER_DRAWING);
		for (size_t m = first; m < end; ++m) {
			const BulletMark2D &mark = marks[m];
			if (outline.empty() || !known.same_shape(mark.box)) {
				known = mark.box;
				outline = hitbox_outline2d(known);
			}
			Color color = color_of(mark.kind, look);
			color.a *= strength_of(mark, look);
			Color filling = color;
			filling.a *= 0.35f;
			const int32_t base = (int32_t)corners.size();
			Vector2 last = mark.box.pose.xform(outline.back());
			for (size_t k = 0; k < outline.size(); ++k) {
				const Vector2 at = mark.box.pose.xform(outline[k]);
				corners.push_back(at);
				colors.push_back(filling);
				if (k >= 2) {
					triangles.add_all({ base, base + (int32_t)k - 1, base + (int32_t)k });
				}
				lines.add_all({ last, at });
				line_colors.push_back(color);
				last = at;
			}
		}
		rs->canvas_item_add_triangle_array(item, packed_copy<PackedInt32Array>(triangles), packed_copy<PackedVector2Array>(corners), packed_copy<PackedColorArray>(colors));
		rs->canvas_item_add_multiline(item, packed_copy<PackedVector2Array>(lines), packed_copy<PackedColorArray>(line_colors), -1.0);
	}
	if (labels != nullptr && labels->ready()) {
		draw_labels(item, look, *labels);
	}
}

// What happened, written beside it. Marks with the same words close together
// (a wave that expires, a fan that hits a wall) share one: "expired x12"; words
// that would cover others move below them.
void BulletMarks2D::draw_labels(const RID &item, const DebuggerSettings2D &look, const DebugPen2D &pen) {
	struct Label {
		const BulletMark2D *mark;
		int times;
		Rect2 room;
	};
	const real_t height = pen.line_height();
	const real_t cell = height * 2;
	std::map<std::tuple<int, int, String>, Label> cells; // so that few are left to compare
	for (const BulletMark2D &mark : marks) {
		const Vector2 at = pen.to_screen(mark.box.pose.get_origin());
		if (!pen.screen().grow(cell).has_point(at)) {
			continue; // off the screen (a place no int holds is, too)
		}
		Label &label = cells.emplace(std::make_tuple((int)std::floor(at.x / cell), (int)std::floor(at.y / cell), mark.text), Label{ &mark, 0, Rect2() }).first->second;
		label.mark = &mark; // beside the newest
		++label.times;
	}
	std::vector<Label> labels;
	for (const auto &entry : cells) {
		Label label = entry.second;
		const BulletMark2D &mark = *label.mark;
		const Vector2 at = pen.to_screen(mark.box.pose.get_origin());
		const real_t aside = mark.box.reach() / pen.pixel() + 4;
		const real_t width = pen.width_of(mark.text + String(" x00"));
		const bool fits = at.x + aside + width <= pen.screen().get_end().x; // else on its left
		label.room = Rect2(at.x + (fits ? aside : -aside - width), at.y - height * (real_t)0.5, width, height);
		bool said = false;
		for (Label &other : labels) {
			if (other.mark->text == mark.text && other.room.grow(height).intersects(label.room)) {
				other.times += label.times;
				said = true;
				break;
			}
		}
		if (said) {
			continue;
		}
		for (const Label &other : labels) {
			if (other.room.intersects(label.room)) {
				label.room.position.y = other.room.get_end().y;
			}
		}
		labels.push_back(label);
	}
	for (const Label &label : labels) {
		const BulletMark2D &mark = *label.mark;
		const String text = label.times > 1 ? mark.text + String(" x") + String::num_int64(label.times) : mark.text;
		Color color = color_of(mark.kind, look);
		color.a = Math::min((real_t)1.0, strength_of(mark, look) * (real_t)2.0);
		Dictionary written;
		written["text"] = text;
		written["room"] = label.room;
		words.push_back(written);
		pen.begin(item, label.room.position);
		pen.write(item, Vector2(1, 1), text, Color(0, 0, 0, color.a * 0.8f));
		pen.write(item, Vector2(), text, color);
		pen.end(item);
	}
}

Array BulletMarks2D::readout() const {
	static const char *const KINDS[] = { "hit", "bounce", "gone" };
	Array out;
	for (const BulletMark2D &mark : marks) {
		Dictionary d;
		d["kind"] = KINDS[(size_t)mark.kind];
		d["text"] = mark.text;
		d["transform"] = mark.box.pose;
		d["shape"] = (int)mark.box.type;
		d["size"] = mark.box.size;
		d["left_sec"] = mark.left_sec;
		out.push_back(d);
	}
	return out;
}

} // namespace BlastBullets2D
