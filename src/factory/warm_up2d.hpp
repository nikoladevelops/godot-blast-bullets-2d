#pragma once

#include "combat/bullet_status2d.hpp"
#include "data/laser_lightning2d.hpp"
#include "look/bullet_look2d.hpp"
#include "look/laser_body_look2d.hpp"
#include "look/look_burst2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace BlastBullets2D {

class EffectLayerData2D;
struct HitPayload2D;

// How something is drawn. A renderer compiles a shader once per way. What the
// instances of a MultiMesh carry counts: drivers build Godot's flags for it into
// the shader (radeonsi in Compatibility: 13 ms at the first shot).
enum class DrawnAs2D : uint8_t {
	BULLETS, // instances of a MultiMesh: a plain volley
	COLORED_BULLETS, // with a color each: bullet colors, effects
	LOOK_BULLETS, // with custom data: a look, the shells of a status
	COLORED_LOOK_BULLETS, // both: a look with bullet colors, its ghosts
	BEAM, // triangles
	SPRITE, // a textured rectangle
	CIRCLE, // a character without a picture
	POLYGON, // a Polygon2D: Godot makes a flat mesh of it
	TEXTURED_POLYGON, // that mesh has UVs
	MESH, // a MeshInstance2D
	KINDS,
};

// Everything the first bullets or beams of a resource would have to wait for,
// one entry per thing to make ready.
struct WarmUpList2D {
	struct Frames {
		Ref<SpriteFrames> frames;
		StringName animation;
		bool whiten = false;
	};
	struct Look {
		Ref<BulletLook2D> look;
		double art = 0.0; // radians the bullet's texture is turned
		bool colored = false; // its bullets have a color each
		bool tinted = false; // all of them together: a row of Y-Sorting gives each its color
	};
	std::vector<Frames> frames;
	std::vector<Look> looks;
	std::vector<Ref<LookBurst2D>> bursts;
	std::vector<Ref<LaserBodyLook2D>> beam_looks;
	std::vector<Ref<LaserLightning2D>> arcs;
	std::vector<std::pair<Ref<Material>, DrawnAs2D>> materials;
	std::vector<Ref<BulletStatus2D>> surfaces; // their shaders: on sprites and any bodies the factory knows
	std::vector<Ref<Material>> tinted; // of plain bullets, see Look::tinted

	// Takes in what `resource` draws with. False: it is nothing that draws.
	// `colored`: whoever shoots it gives every bullet a color.
	bool add(const Ref<Resource> &resource, bool colored = false);

private:
	void add_frames(const Ref<SpriteFrames> &of, const StringName &animation, bool whiten);
	void add_layer(const EffectLayerData2D &layer);
	void add_hits(const HitPayload2D &hits);
	std::set<uint64_t> known; // statuses and explosions may lead back to each other
};

// A renderer finishes a shader only once something is drawn with it, and the
// game stands still until it is done (35 to 50 ms per look in the Compatibility
// renderer of a desktop). So a new shader draws something nobody can see in the
// next frames: while a level begins, not in the middle of a fight. It draws with
// a material of its own, so nobody's material lives longer for it. Only letting
// go of a shader (step, clear) may run user code: its script's farewell.
class DrawWarmUp2D {
public:
	DrawWarmUp2D() = default;
	DrawWarmUp2D(const DrawWarmUp2D &) = delete;
	DrawWarmUp2D &operator=(const DrawWarmUp2D &) = delete;
	~DrawWarmUp2D() { clear(); }

	// `mesh`: what the bullets are instances of (null: a plain quad).
	// `at_once`: in the next frame (a level begins, a loading screen), else one
	// new shader per frame, first come, first served.
	void draw_once(CanvasItem *parent, const Ref<Material> &material, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh = Ref<Mesh>());
	// The same for a shader that paints nothing on a transparent picture (flash,
	// statuses): a few pixels in the middle of the screen. Some drivers finish a
	// shader only when it fills pixels, for the kind of texture it reads.
	void fill_once(CanvasItem *parent, const Ref<Shader> &shader, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh = Ref<Mesh>());
	// One sweep: what a frame has shown by now is put away.
	void step(const CanvasItem *parent);
	// A shader nobody will draw with any more: not for what no frame has shown yet.
	void forget(uint64_t shader);
	void clear();
	bool is_empty() const { return items.empty(); }
	int count() const { return (int)items.size(); }
#ifdef DEBUG_ENABLED
	// Ever, also before a clear: the renderer keeps what it compiled.
	bool has_prepared(uint64_t shader, DrawnAs2D as) const { return prepared.count({ shader, (uint8_t)as }) != 0; }
#endif

private:
	struct Item {
		RID item;
		Ref<Material> material; // our own; the renderer needs it until the item is gone
		Ref<Mesh> mesh;
		Ref<MultiMesh> bullets;
		Ref<Texture2D> picture;
		bool fills = false; // on the screen, see fill_once
		bool waits = false; // for its turn, unseen by the renderer
		uint64_t since = 0; // the frame in which it was handed over
	};
	static void place(const CanvasItem *parent, const Item &item);
	void draw(CanvasItem *parent, const Ref<Material> &material, DrawnAs2D as, bool at_once, const Ref<Mesh> &mesh, bool fills);
	uint64_t last_turn = 0; // the frame in which the last one that waited was handed over
	std::vector<Item> items;
	std::set<std::pair<uint64_t, uint8_t>> drawn; // which shader, which way
#ifdef DEBUG_ENABLED
	std::set<std::pair<uint64_t, uint8_t>> prepared; // for the debugger's hint
#endif
};

} // namespace BlastBullets2D
