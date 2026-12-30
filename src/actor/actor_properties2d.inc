ROW_GROUP("Actor")
ROW_REAL(speed, "0,1000,1,or_greater,suffix:px/s", v >= 0, "must be a finite number >= 0")
ROW_REAL(turn_speed_degrees, "0,1440,1,or_greater,suffix:deg/s", v >= 0, "must be a finite number >= 0 (0 = at once)")
ROW_ENUM(facing, Facing, FACING_NONE, "Movement,Target,None", false)
ROW_OWN(PropertyInfo(Variant::INT, "seed"), seed)
#include "targets/target_properties2d.inc"
ROW_GROUP("Reactions")
ROW_OWN(PropertyInfo(Variant::STRING_NAME,"hurt_animation"), hurt_animation)
ROW_OWN(PropertyInfo(Variant::STRING_NAME,"death_animation"), death_animation)
