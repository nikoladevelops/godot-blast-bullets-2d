#pragma once

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/transform2d.hpp>

namespace BlastBullets2D {

// Writes the debugger's text into the world: readable at any zoom, because
// everything it draws is measured in pixels of the screen.
class DebugPen2D {
public:
	DebugPen2D(const godot::CanvasItem &owner, int p_text_size);

	// Nothing can be written without a font, a window or with a camera zoomed to nothing.
	bool ready() const { return usable; }
	real_t line_height() const { return height; }
	real_t width_of(const godot::String &text) const;
	const godot::Rect2 &screen() const { return screen_rect; }
	godot::Vector2 to_screen(const godot::Vector2 &world) const { return world_to_screen.xform(world); }
	// How many units of the world a pixel is.
	real_t pixel() const { return pixel_size; }

	// From here on `item` is drawn on in pixels, (0, 0) at `corner` of the screen.
	void begin(const godot::RID &item, const godot::Vector2 &corner) const;
	// ... and in the world again.
	void end(const godot::RID &item) const;
	// Text with its top left corner at `at`.
	void write(const godot::RID &item, const godot::Vector2 &at, const godot::String &text, const godot::Color &color) const;

	// A box of lines "name: value" (a line without ": " is a title), its corner at `corner`.
	godot::Vector2 size_of(const godot::PackedStringArray &lines) const;
	void write_box(const godot::RID &item, const godot::Vector2 &corner, const godot::PackedStringArray &lines, const godot::Color &accent) const;

private:
	godot::Ref<godot::Font> font;
	int text_size = 14;
	bool usable = false;
	real_t height = 0;
	real_t ascent = 0;
	real_t pixel_size = 1;
	godot::Transform2D world_to_screen;
	godot::Transform2D screen_to_world;
	godot::Rect2 screen_rect;
};

} // namespace BlastBullets2D
