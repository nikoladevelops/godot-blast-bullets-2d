#include "debugger/debug_pen2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

const Color PAPER(0.05f, 0.06f, 0.09f, 0.9f);
const Color NAMES(0.62f, 0.67f, 0.76f);
const Color VALUES(1, 1, 1);
constexpr real_t MARGIN = 8;

} // namespace

DebugPen2D::DebugPen2D(const CanvasItem &owner, int p_text_size) :
		text_size(p_text_size) {
	const Viewport *viewport = owner.is_inside_tree() ? owner.get_viewport() : nullptr;
	ThemeDB *themes = ThemeDB::get_singleton();
	if (viewport == nullptr || themes == nullptr) {
		return;
	}
	font = themes->get_fallback_font();
	world_to_screen = owner.get_viewport_transform();
	const real_t area = world_to_screen.determinant();
	if (font.is_null() || !world_to_screen.is_finite() || !(Math::abs(area) > (real_t)1e-12)) {
		return;
	}
	screen_to_world = world_to_screen.affine_inverse();
	pixel_size = (real_t)1.0 / Math::sqrt(Math::abs(area));
	screen_rect = viewport->get_final_transform().xform(Rect2(Vector2(), viewport->get_visible_rect().size));
	height = font->get_height(text_size);
	ascent = font->get_ascent(text_size);
	usable = screen_to_world.is_finite() && Math::is_finite(pixel_size);
}

real_t DebugPen2D::width_of(const String &text) const {
	return font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, text_size).x;
}

void DebugPen2D::begin(const RID &item, const Vector2 &corner) const {
	RenderingServer::get_singleton()->canvas_item_add_set_transform(item, screen_to_world * Transform2D(0, corner));
}

void DebugPen2D::end(const RID &item) const {
	RenderingServer::get_singleton()->canvas_item_add_set_transform(item, Transform2D());
}

void DebugPen2D::write(const RID &item, const Vector2 &at, const String &text, const Color &color) const {
	font->draw_string(item, at + Vector2(0, ascent), text, HORIZONTAL_ALIGNMENT_LEFT, -1, text_size, color);
}

Vector2 DebugPen2D::size_of(const PackedStringArray &lines) const {
	real_t widest = 0;
	for (int64_t i = 0; i < lines.size(); ++i) {
		widest = Math::max(widest, width_of(lines[i]));
	}
	return Vector2(widest, height * (real_t)lines.size()) + Vector2(MARGIN, MARGIN) * 2;
}

void DebugPen2D::write_box(const RID &item, const Vector2 &corner, const PackedStringArray &lines, const Color &accent) const {
	RenderingServer *rs = RenderingServer::get_singleton();
	const Vector2 size = size_of(lines);
	begin(item, corner);
	rs->canvas_item_add_rect(item, Rect2(Vector2(), size), PAPER);
	rs->canvas_item_add_rect(item, Rect2(Vector2(), Vector2(3, size.y)), Color(accent.r, accent.g, accent.b));
	Vector2 at(MARGIN, MARGIN);
	for (int64_t i = 0; i < lines.size(); ++i) {
		const String line = lines[i];
		const int64_t split = line.find(": ");
		if (split < 0) {
			write(item, at, line, VALUES);
		} else {
			const String name = line.substr(0, split + 2);
			write(item, at, name, NAMES);
			write(item, at + Vector2(width_of(name), 0), line.substr(split + 2), VALUES);
		}
		at.y += height;
	}
	end(item);
}

} // namespace BlastBullets2D
