#include "core/structural_gate2d.hpp"

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstring>

namespace BlastBullets2D {

namespace {

struct StructuralMethod2D {
	const char *cls;
	const char *method;
	bool has_twin;
};

#define BLAST_STRUCTURAL_ROW(c, m, t) { c, m, t },
const StructuralMethod2D STRUCTURAL_METHODS2D[] = { BLAST_STRUCTURAL_METHODS(BLAST_STRUCTURAL_ROW) };
#undef BLAST_STRUCTURAL_ROW

const StructuralMethod2D *find_structural2d(const char *cls, const char *method) {
	for (const StructuralMethod2D &row : STRUCTURAL_METHODS2D) {
		if (std::strcmp(row.cls, cls) == 0 && std::strcmp(row.method, method) == 0) {
			return &row;
		}
	}
	return nullptr;
}

} // namespace

bool structural_call_refused2d(const char *cls, const char *method, bool busy) {
	if (!structural_unsafe2d(busy)) {
		return false;
	}
	const StructuralMethod2D *row = find_structural2d(cls, method);
	if (row == nullptr) {
		// A gate outside the table (a plugin bug): every test fails on it.
		godot::UtilityFunctions::push_error(godot::String("BlastBullets2D internal error: ") + cls + "." + method + " is gated but missing from BLAST_STRUCTURAL_METHODS.");
	}
	godot::String text = godot::String(cls) + "." + method + ": can't run inside a BlastBullets2D callback (a signal handler, an attachment or timer callback, a resource being released) or the physics query flush. Use call_deferred(\"" + method + "\", ...)";
	if (row != nullptr && row->has_twin) {
		text += godot::String(" or ") + method + "_deferred()";
	}
	godot::UtilityFunctions::push_error(text + ".");
	return true;
}

} // namespace BlastBullets2D
