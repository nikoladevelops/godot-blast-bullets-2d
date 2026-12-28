// BulletFactory2D's part of the escorts (src/escort/, bullet_volley2d_escort.cpp):
// the order the volleys tick in, and who escorts whom.

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::put_escorts_after_leaders() {
	// Escorts of escorts after those: sorted by depth, else the order stays.
	escort_order_scratch.clear();
	for (const VolleyIterationEntry &entry : iteration_scratch) {
		escort_order_scratch.emplace_back(entry.volley->escort_depth(), entry);
	}
	std::stable_sort(escort_order_scratch.begin(), escort_order_scratch.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	for (size_t i = 0; i < escort_order_scratch.size(); ++i) {
		iteration_scratch[i] = escort_order_scratch[i].second;
	}
}

TypedArray<BulletVolley2D> BulletFactory2D::escorts_of(const BulletVolley2D &leaders) const {
	TypedArray<BulletVolley2D> found;
	for (BulletVolley2D *volley : all_volleys) {
		if (escort_armed_volleys > 0 && volley != nullptr && volley->escort_ride != nullptr && volley->escort_leaders() == &leaders) {
			found.push_back(volley);
		}
	}
	return found;
}

} // namespace BlastBullets2D
