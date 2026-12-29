// LookBurst2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_OWN(PropertyInfo(Variant::INT, "triggers", PROPERTY_HINT_FLAGS, LOOK_TRIGGER_HINT), triggers)
ROW_OWN(PropertyInfo(Variant::ARRAY, "layers", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:LookLayer2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), layers)
ROW_OWN(PropertyInfo(Variant::OBJECT, "sound", PROPERTY_HINT_RESOURCE_TYPE, "BulletSoundData2D"), sound)
ROW_ENUM(direction, Direction, DIRECTION_BACK, "Flight:0,Back:1", false)
ROW_REAL(scale, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(every_sec, "0,10,0.01,or_greater,suffix:s", v == 0.0 || v >= 0.01, "must be 0 (never on the way) or a finite number >= 0.01")
ROW_REAL(chance, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(delay_sec, "0,5,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
ROW_OWN(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:x"), offset)
ROW_REAL(scatter, "0,4,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(y_sort_offset, "-256,256,1,or_less,or_greater,suffix:px", true, "must be a finite number")

ROW_GROUP("Flash")
ROW_REAL(flash_sec, "0.02,2,0.01,or_greater,suffix:s", v >= 0.02, "must be a finite number >= 0.02")
ROW_REAL(flash_from, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(flash_to, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
