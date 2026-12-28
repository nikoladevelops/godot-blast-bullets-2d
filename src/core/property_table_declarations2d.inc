// Expands a node's property table (one row per inspector property) into the
// class body. Define PROPERTY_TABLE (the table's path) and
// PROPERTY_FIELD(name) (the member a row stores its value in) first.
//
// ROW_GROUP(title)
// ROW_ENUM(name, Enum, last_id, hint, gates)   ids 0..last_id; gates: other
// ROW_BOOL(name, gates)                        properties show or hide with it
// ROW_REAL(name, hint, ok, text)               `v` is the new value
// ROW_INT(name, hint, ok, text)
// ROW_COLOR(name)
// ROW_OWN(property_info, name)                 hand-written accessors

#define ROW_GROUP(title)
#define ROW_ENUM(name, Enum, last_id, hint, gates)                 \
	Enum get_##name() const { return (Enum)PROPERTY_FIELD(name); } \
	void set_##name(Enum value);
#define ROW_BOOL(name, gates)                                \
	bool get_##name() const { return PROPERTY_FIELD(name); } \
	void set_##name(bool value);
#define ROW_REAL(name, hint, ok, text)                         \
	double get_##name() const { return PROPERTY_FIELD(name); } \
	void set_##name(double value);
#define ROW_INT(name, hint, ok, text)                           \
	int64_t get_##name() const { return PROPERTY_FIELD(name); } \
	void set_##name(int64_t value);
#define ROW_COLOR(name)                                     \
	Color get_##name() const { return PROPERTY_FIELD(name); } \
	void set_##name(const Color &value);
#define ROW_OWN(info, name)

#include PROPERTY_TABLE

#include "core/property_table_undef2d.inc"
