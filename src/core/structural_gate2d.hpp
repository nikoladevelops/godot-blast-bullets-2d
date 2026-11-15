#pragma once

#include "core/physics_flush2d.hpp"
#include "core/user_code_scope2d.hpp"

namespace BlastBullets2D {

// THE structural methods (the runtime model's third rule): they free or
// rebuild server RIDs, pools or whole volleys, so they never run inside user
// code the plugin called (a handler may be in the middle of a sweep that
// still walks what they would destroy) nor inside the physics server's query
// flush (Godot refuses area changes there). Everywhere else they run, a
// physics frame included: call_deferred() from a physics callback works.
// Every other bound method is legal inside handlers. A gate given a name
// missing from this table is a plugin bug (reported in debug builds).
// X(class, method, has a *_deferred twin)
#define BLAST_STRUCTURAL_METHODS(X)                               \
	X("BulletFactory2D", "reset", true)                           \
	X("BulletFactory2D", "free_active_bullets", true)             \
	X("BulletFactory2D", "free_disabled_bullets", true)           \
	X("BulletFactory2D", "free_bullets_pool", true)               \
	X("BulletFactory2D", "populate_bullets_pool", true)           \
	X("BulletFactory2D", "populate_attachments_pool", true)       \
	X("BulletFactory2D", "free_attachments_pool", true)           \
	X("BulletFactory2D", "free_attachments_pool_for_scene", true) \
	X("BulletFactory2D", "populate_lasers_pool", true)            \
	X("BulletFactory2D", "free_lasers_pool", true)                \
	X("BulletFactory2D", "populate_pickup_pool", true)            \
	X("BulletVolley2D", "set_collision_shape_runtime", true)      \
	X("BulletVolley2D", "enable_volley", false)

// Unsafe now: inside user code, inside the query flush, or `busy` (the
// factory's own sweep flag).
inline bool structural_unsafe2d(bool busy) {
	return busy || user_code_depth2d() > 0 || PhysicsFlush2D::flushing();
}

// Refuses `cls.method` with THE one error when unsafe; true = the caller
// returns. "<Class>.<method>: can't run inside a BlastBullets2D callback (a
// signal handler, an attachment or timer callback, a resource being
// released) or the physics query flush. Use call_deferred("<method>", ...)
// [or <method>_deferred()]."
bool structural_call_refused2d(const char *cls, const char *method, bool busy);

} // namespace BlastBullets2D
