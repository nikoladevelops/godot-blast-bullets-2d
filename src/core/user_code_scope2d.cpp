#include "core/user_code_scope2d.hpp"

namespace BlastBullets2D {

int &user_code_depth_of_thread2d() {
	static thread_local int depth = 0;
	return depth;
}

} // namespace BlastBullets2D
