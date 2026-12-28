// The validated setters of a property table (property_table_declarations2d.inc):
// a refused value reports "<PROPERTY_CLASS>: <name> <text>, keeping the old
// value.", an accepted change calls on_setting_changed(gates). Needs
// core/property_table2d.hpp.

#define ROW_GROUP(title)
#define ROW_ENUM(name, Enum, last_id, hint, gates)                                      \
	void PROPERTY_CLASS::set_##name(Enum value) {                                       \
		if ((int)value < 0 || (int)value > (int)last_id) {                              \
			reject_property2d<PROPERTY_CLASS>(#name, String("must be one of its options (") + hint + ")"); \
			return;                                                                     \
		}                                                                               \
		if (assign_if_changed2d(PROPERTY_FIELD(name), (int)value)) {                    \
			on_setting_changed(gates);                                                  \
		}                                                                               \
	}
#define ROW_BOOL(name, gates)                                \
	void PROPERTY_CLASS::set_##name(bool value) {            \
		if (assign_if_changed2d(PROPERTY_FIELD(name), value)) { \
			on_setting_changed(gates);                       \
		}                                                    \
	}
#define ROW_REAL(name, hint, ok, text)                     \
	void PROPERTY_CLASS::set_##name(double v) {            \
		if (!is_finite_real2d(v) || !(ok)) {               \
			reject_property2d<PROPERTY_CLASS>(#name, text); \
			return;                                        \
		}                                                  \
		if (assign_if_changed2d(PROPERTY_FIELD(name), v)) { \
			on_setting_changed(false);                     \
		}                                                  \
	}
#define ROW_INT(name, hint, ok, text)                           \
	void PROPERTY_CLASS::set_##name(int64_t v) {                \
		if (v > INT32_MAX || !(ok)) {                           \
			reject_property2d<PROPERTY_CLASS>(#name, text);     \
			return;                                             \
		}                                                       \
		if (assign_if_changed2d(PROPERTY_FIELD(name), (int)v)) { \
			on_setting_changed(false);                          \
		}                                                       \
	}
#define ROW_COLOR(name)                                                              \
	void PROPERTY_CLASS::set_##name(const Color &value) {                            \
		if (!color_is_finite2d(value)) {                                             \
			reject_property2d<PROPERTY_CLASS>(#name, "must be a finite color");      \
			return;                                                                  \
		}                                                                            \
		if (assign_if_changed2d(PROPERTY_FIELD(name), value)) {                      \
			on_setting_changed(false);                                               \
		}                                                                            \
	}
#define ROW_OWN(info, name)

#include PROPERTY_TABLE

#include "core/property_table_undef2d.inc"
