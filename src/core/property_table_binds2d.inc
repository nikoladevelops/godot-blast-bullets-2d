// The binds of a property table (property_table_declarations2d.inc), inside
// _bind_methods().

#define ROW_GROUP(title) ADD_GROUP(title, "");
#define ROW_ENUM(name, Enum, last_id, hint, gates) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, PropertyInfo(Variant::INT, #name, PROPERTY_HINT_ENUM, hint));
#define ROW_BOOL(name, gates) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, PropertyInfo(Variant::BOOL, #name));
#define ROW_REAL(name, hint, ok, text) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, PropertyInfo(Variant::FLOAT, #name, PROPERTY_HINT_RANGE, hint));
#define ROW_INT(name, hint, ok, text) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, PropertyInfo(Variant::INT, #name, PROPERTY_HINT_RANGE, hint));
#define ROW_COLOR(name) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, PropertyInfo(Variant::COLOR, #name));
#define ROW_OWN(info, name) \
	BIND_PROPERTY2D(PROPERTY_CLASS, name, info);

#include PROPERTY_TABLE

#include "core/property_table_undef2d.inc"
