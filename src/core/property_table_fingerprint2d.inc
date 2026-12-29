// Every plain row of a property table into `print` (a Fingerprint2D); the
// hand-written ones (ROW_OWN) are added by hand. PROPERTY_FIELD(name) says where
// a value is.

#define ROW_GROUP(title)
#define ROW_ENUM(name, Enum, last_id, hint, gates) print.add((int)PROPERTY_FIELD(name));
#define ROW_BOOL(name, gates) print.add((bool)PROPERTY_FIELD(name));
#define ROW_REAL(name, hint, ok, text) print.add((double)PROPERTY_FIELD(name));
#define ROW_INT(name, hint, ok, text) print.add((int)PROPERTY_FIELD(name));
#define ROW_COLOR(name) print.add(PROPERTY_FIELD(name));
#define ROW_OWN(info, name)

#include PROPERTY_TABLE

#include "core/property_table_undef2d.inc"
