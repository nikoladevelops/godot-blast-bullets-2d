#include "core/user_code_scope2d.hpp"

#ifdef MACOS_ENABLED
#include <pthread.h>
#include <cstdint>
#endif

namespace BlastBullets2D {

#ifdef MACOS_ENABLED

// macOS never unloads a library that has a thread_local: its statics outlive
// Godot's StringName table (every one a leak at exit). A key of pthread is none.
// The depth itself is the value, so a thread that ends has nothing to free.
namespace {

struct DepthKey {
	pthread_key_t key;
	DepthKey() { pthread_key_create(&key, nullptr); }
	~DepthKey() { pthread_key_delete(key); }
};

const DepthKey depth_key;

} // namespace

int user_code_depth2d() {
	return (int)(intptr_t)pthread_getspecific(depth_key.key);
}

void change_user_code_depth2d(int by) {
	pthread_setspecific(depth_key.key, (const void *)(intptr_t)(user_code_depth2d() + by));
}

#else

namespace {

thread_local int depth = 0;

} // namespace

int user_code_depth2d() {
	return depth;
}

void change_user_code_depth2d(int by) {
	depth += by;
}

#endif

} // namespace BlastBullets2D
