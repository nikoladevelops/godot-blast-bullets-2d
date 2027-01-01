#pragma once

#include "look/bullet_look2d.hpp"
#include "look/look_library2d.hpp"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <functional>
#include <optional>
#include <vector>

namespace BlastBullets2D {

// The mesh and the material that draw a list of layers. Both objects stay the
// same through every edit (their contents change), so whatever draws with them
// follows a live edit by itself.
struct LookPaint2D {
	static constexpr int MAX_LAYERS = 64; // the smallest uniform block a phone has
	Ref<ArrayMesh> mesh;
	Ref<ShaderMaterial> material;
	double lasts_sec = 0.0; // a ghost's: until nothing of it is left
	int quads = 0; // 0: nothing to draw
	double streams_sec = 0.0; // how long what it leaves behind stays in the air (LookPaths2D)

	// `bake` hands out what a shader may sample for a texture (an
	// AtlasTexture's own region).
	using TextureBake = std::function<Ref<Texture2D>(const Ref<Texture2D> &)>;
	void paint(const std::vector<LookLayerPlan2D> &plans, const LookColoring2D &coloring, int mode, LookLibrary2D &library, const TextureBake &bake);
	void set_detail(double value);
	double get_detail() const { return detail; }
	void set_flash(double sec, double from, double to);
	// The uniforms of the user's own shader code; one that is no longer named
	// goes back to its default.
	void set_parameters(const Dictionary &parameters);

private:
	uint64_t shape = 0; // what the mesh was built for
	std::vector<StringName> parameters_set;
	// Enough to rebuild the same mesh at another detail without touching
	// the resources, shader, clocks or paths.
	struct MeshLayer {
		int quads;
		bool decorative;
		std::optional<Array> custom;
		int drawn(double detail) const;
	};
	std::vector<MeshLayer> layout;
	double detail = 1.0;
	void build_mesh();
};

} // namespace BlastBullets2D
