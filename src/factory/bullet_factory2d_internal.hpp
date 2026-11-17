#pragma once

// Helpers shared by more than one BulletFactory2D implementation file. Only the
// factory/*.cpp files include this.

#include "attachments/bullet_attachment2d.hpp"
#include "bullet_volley/bullet_volley2d.hpp"
#include "core/warn_once2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "data/effect_layer_data2d.hpp"
#include "debugger/bullet_volley_debugger2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "factory/factory_operation_guard2d.hpp"
#include "godot_cpp/classes/global_constants.hpp"
#include "godot_cpp/classes/image.hpp"
#include "godot_cpp/classes/image_texture.hpp"
#include "godot_cpp/classes/random_number_generator.hpp"
#include "godot_cpp/core/class_db.hpp"
#include "godot_cpp/core/math.hpp"
#include "godot_cpp/core/math_defs.hpp"
#include "godot_cpp/core/object.hpp"
#include "godot_cpp/variant/dictionary.hpp"
#include "godot_cpp/variant/vector2.hpp"
#include "godot_cpp/variant/vector3.hpp"
#include "pooling/volley_pool2d.hpp"
#include "pooling/volley_pool_key2d.hpp"
#include <algorithm>
#include <cstdint>
#include <godot_cpp/classes/atlas_texture.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace BlastBullets2D {
using namespace godot;

// Converts nullable GDScript key to internal pointer. Null Ref = all buckets (nullptr).
// Returns pointer valid only for the caller's local PoolKey lifetime.
_ALWAYS_INLINE_ static const PoolKey *resolve_pool_key(const Ref<VolleyPoolKey2D> &key, PoolKey &storage) {
	if (key.is_null()) {
		return nullptr;
	}
	storage = key->to_internal();
	return &storage;
}

// One validation for every area query (circle or rect): reports and returns false on bad input.
bool area_args_valid(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, Rect2 &r_normalized);

} // namespace BlastBullets2D
