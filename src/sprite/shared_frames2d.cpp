#include "sprite/shared_frames2d.hpp"

#include "sprite/frame_texture_cache2d.hpp"

#include <godot_cpp/classes/atlas_texture.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <unordered_map>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

struct Known {
	std::weak_ptr<const Ref<Texture2D>> picture;
	uint64_t signature = 0; // frame_signature2d when it was cut
	uint64_t epoch = 0; // FrameTextureCache2D::clear_epoch: a full reset() cuts repainted sheets again
};

struct Registry {
	static constexpr size_t PRUNE_MIN = 256;
	std::mutex lock;
	std::unordered_map<uint64_t, Known> known; // by the instance id of the AtlasTexture
	size_t prune_mark = PRUNE_MIN;
};

// Holds no object of Godot, so it may outlive the engine.
Registry &registry() {
	static Registry all;
	return all;
}

} // namespace

Ref<Texture2D> shared_drawable2d(const Ref<Texture2D> &source, FrameImageReader2D &reader, std::vector<SharedFrame2D> &r_holds) {
	const Ref<AtlasTexture> atlas = source;
	if (atlas.is_null()) {
		return source;
	}
	const uint64_t key = (uint64_t)source->get_instance_id();
	const uint64_t signature = frame_signature2d(source);
	const uint64_t epoch = FrameTextureCache2D::clear_epoch;
	Registry &all = registry();
	SharedFrame2D found;
	{
		const std::lock_guard<std::mutex> guard(all.lock);
		const auto it = all.known.find(key);
		if (it != all.known.end() && it->second.signature == signature && it->second.epoch == epoch) {
			found = it->second.picture.lock();
		}
	}
	if (found == nullptr) {
		const Ref<Texture2D> cut = FrameTextureCache2D::build_drawable(source, reader);
		if (cut.is_null()) {
			return cut; // unreadable: the caller warns and draws the original
		}
		// Not make_shared: its tag is a GNU unique symbol, with one the library is
		// never unloaded and every StringName of ours is an orphan at exit.
		// Reading a texture can start another bake. A worker can also have
		// finished this cut in the meantime. Keep whichever was published
		// first, and drop any extra texture only after unlocking.
		SharedFrame2D made(new const Ref<Texture2D>(cut));
		const std::lock_guard<std::mutex> guard(all.lock);
		if (all.known.size() >= all.prune_mark) {
			for (auto it = all.known.begin(); it != all.known.end();) {
				it = it->second.picture.expired() ? all.known.erase(it) : std::next(it);
			}
			all.prune_mark = std::max(all.known.size() * 2, Registry::PRUNE_MIN);
		}
		Known &slot = all.known[key];
		if (slot.signature == signature && slot.epoch == epoch) {
			found = slot.picture.lock();
		}
		if (found == nullptr) {
			found = std::move(made);
			if (slot.epoch <= epoch) {
				slot = { found, signature, epoch };
			}
		}
	}
	r_holds.push_back(found);
	return *found;
}

} // namespace BlastBullets2D
