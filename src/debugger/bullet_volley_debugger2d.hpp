#pragma once

#include "core/owned_node2d.hpp"
#include "debugger/bullet_inspector2d.hpp"
#include "debugger/bullet_marks2d.hpp"
#include "debugger/debugger_settings2d.hpp"
#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;
class BulletVolley2D;

// Shows what the bullets of a factory do: every hitbox where the physics has
// it (flying ones and those that are out in a color of their own), marks where
// something happened to a bullet, lines to where bullets fly and what they
// home on, the card of one bullet and the numbers of the whole. It only looks,
// and it knows volleys by their ids alone: whatever is freed while it draws is
// simply not drawn any more. It goes on while the game is paused, so a
// stopped game can be looked at.
class BulletVolleyDebugger2D : public Node {
	GDCLASS(BulletVolleyDebugger2D, Node)

public:
	~BulletVolleyDebugger2D();

	virtual void _process(double delta) override; // the card and the numbers, every frame
	virtual void _physics_process(double delta) override; // the rest, once the bullets moved

	// Call first: whose volleys it shows (the factory's volley container).
	void configure(Node *new_container_to_debug, const String &new_debugger_name);

	bool get_is_debugger_enabled() const { return is_debugger_enabled; }
	void set_is_debugger_enabled(bool value);
	void apply(const DebuggerSettings2D &new_settings);

	// Something happened to a bullet at `box`; volley 0: not to a bullet (a laser's hit).
	void mark(uint64_t volley, int bullet, const Hitbox2D &box, BulletMarkKind2D kind, const String &text);
	void follow(const BulletVolley2D &volley, int bullet) { inspector.follow(volley, bullet); }
	void stop_following() { inspector.stop(); }

#ifdef DEBUG_ENABLED
	// Whether nothing was drawn with this shader in this way since it opened;
	// from now on something is.
	bool is_first_draw(uint64_t shader, int way) { return ways_drawn.emplace(shader, way).second; }
	// `what` is drawn for the first time in this frame, nothing made it ready.
	void warm_up_missing(const String &what);
#endif
	const PackedStringArray &get_warm_up_hints() const { return hints; }

	// Tests: {provider, visible, z_index, multimesh} per volley, and
	// {marks, motion, targets, card, stats}: what the other layers draw.
	Array debug_get_meshes() const;
	Dictionary debug_get_layers() const;

protected:
	static void _bind_methods() {}

private:
	// The hitboxes of one volley: a MultiMesh on a canvas item of its own on
	// the factory's canvas, never a node (no script frees it, no signal fires).
	struct ShownVolley {
		uint64_t id = 0;
		RID item;
		Ref<MultiMesh> hitboxes;
		Hitbox2D shape; // what its mesh shows (a volley from the pool may bring another)
		std::vector<String> last_words; // per bullet: what happened to it last (empty until something did)
		bool shown = false;
		bool settled = false; // everything is out and drawn: it stays like that
	};
	// Everything else, bottom to top.
	enum Layer {
		LAYER_LINES,
		LAYER_MARKS,
		LAYER_CARD,
		LAYER_COUNT,
	};

	bool is_debugger_enabled = false;
	DebuggerSettings2D settings;
	OwnedNode2D<Node> container_to_debug;
	std::vector<ShownVolley> volleys;
	RID layers[LAYER_COUNT];
	RID canvas; // what everything is drawn on
	bool layer_filled[LAYER_COUNT] = {};
	BulletMarks2D marks;
	BulletInspector2D inspector;
	PackedStringArray stats;
	PackedStringArray hints; // one per frame that drew something unprepared
#ifdef DEBUG_ENABLED
	struct Unprepared {
		uint64_t frame;
		String what;
	};
	std::vector<Unprepared> unprepared; // their frame is not over yet
	std::set<std::pair<uint64_t, int>> ways_drawn;
	uint64_t frame_began_usec = 0;
	double hint_age = 0.0;
	void time_unprepared(double delta);
#endif
	double stats_age = 0.0;
	PackedFloat32Array buffer; // one volley's instances, uploaded in one call
	bool linear_colors = false; // of the hitboxes: the viewport has HDR 2D
	PackedVector2Array motion_lines;
	PackedVector2Array target_lines;

	BulletFactory2D *factory() const;
	RID factory_canvas() const;
	void follow_canvas();
	void enable(Node &container);
	void disable();

	void watch(Node *entered);
	void forget(Node *exiting);

	void show_volley(ShownVolley &shown, bool visible);
	void draw_volleys();
	void draw_hitboxes(ShownVolley &shown, const BulletVolley2D &volley);
	void draw_lines();
	void draw_marks();
	// The empty canvas item of a layer, for one more drawing; an invalid RID
	// when `wanted` is false (what was drawn is wiped).
	RID redraw_layer(Layer layer, bool wanted);
	void read_stats();
};

} // namespace BlastBullets2D
