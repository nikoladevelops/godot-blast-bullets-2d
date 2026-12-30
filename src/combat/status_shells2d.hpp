#pragma once

#include "core/fx_shard2d.hpp"

#include <array>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletVolley2D;
class YSortStage2D;

// One canvas item per shared surface and draw order. Only instance ids
// survive the frame, never a status, a script or the user's ShaderInclude.
class StatusShells2D {
public:
	void begin();
	void collect(const BulletVolley2D &volley, double back, bool sorted);
	void draw(CanvasItem *parent, YSortStage2D *rows = nullptr);
	Array describe() const;

private:
	// Stack depth first: A over B and B over A can coexist on two bullets.
	using Key = std::tuple<int, uint64_t, uint32_t, int, bool, int, int>;
	struct Batch {
		FXShard2D shard;
		RID parent_item;
		int order = 0;
		int depth = 0;
		uint64_t id = 0;
		std::vector<std::array<float, 12>> instances;
		PackedFloat32Array upload;
		std::vector<float> offsets;
		int hint = -1;
		void pack();
		uint32_t code_hash = 0;
	};
	struct Anchor {
		int index = -1;
		RID item;
		Transform2D inverse;
	};
	std::map<int, Anchor> anchors;
	std::map<Key, Batch> batches;
	std::vector<Batch *> ordered;
	std::vector<int> indices;
};
} // namespace BlastBullets2D
